// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <unistd.h>

#include <boost/test/unit_test.hpp>
#include <sys/stat.h>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using ecf::ListenReport;
using ecf::test::scaffold::MakeDirectory;

namespace {

std::string read(const fs::path& file) {
    std::ifstream in(file);
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& content) {
    std::ofstream(file, std::ios::trunc) << content;
}

std::string own_report(int port) {
    return std::to_string(::getpid()) + " " + std::to_string(port) + "\n";
}

// The number of entries in the directory
std::size_t entries(const fs::path& directory) {
    return static_cast<std::size_t>(std::distance(fs::directory_iterator(directory), fs::directory_iterator()));
}

// Whether the message of the exception starts with the given text
auto starts_with(const std::string& text) {
    return [text](const std::runtime_error& e) { return std::string(e.what()).rfind(text, 0) == 0; };
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_ListenReport)

BOOST_AUTO_TEST_CASE(test_listen_report_names_the_process_and_the_port) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";

    ListenReport report(file, 13000);
    BOOST_CHECK_EQUAL(read(file), own_report(13000));
    BOOST_CHECK(ListenReport::reports(file, ::getpid(), 13000));
    // Written to a temporary file, then renamed: no other file is left
    BOOST_CHECK_EQUAL(entries(directory.path()), 1U);
}

BOOST_AUTO_TEST_CASE(test_listen_report_replaces_an_earlier_file) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";
    write(file, "left by an earlier run\n");

    ListenReport report(file, 13000);
    BOOST_CHECK_EQUAL(read(file), own_report(13000));
}

BOOST_AUTO_TEST_CASE(test_listen_report_replaces_a_symbolic_link_without_following_it) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto target    = directory.path() / "target";
    const auto file      = directory.path() / "listen";
    write(target, "untouched\n");
    fs::create_symlink(target, file);

    ListenReport report(file, 13000);
    BOOST_CHECK(!fs::is_symlink(file));
    BOOST_CHECK_EQUAL(read(file), own_report(13000));
    BOOST_CHECK_EQUAL(read(target), "untouched\n");
}

BOOST_AUTO_TEST_CASE(test_listen_report_write_failure) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "missing" / "listen";

    BOOST_CHECK_EXCEPTION(
        ListenReport(file, 13000), std::runtime_error, starts_with("Failed to write the listen report"));
    BOOST_CHECK_EQUAL(entries(directory.path()), 0U);
}

BOOST_AUTO_TEST_CASE(test_listen_report_is_written_despite_a_temporary_file_left_behind) {
    ECF_NAME_THIS_TEST();

    // A temporary file left by an earlier process with the same id, killed before renaming it
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";
    const auto left      = directory.path() / ("listen." + std::to_string(::getpid()) + ".tmp");
    write(left, "left behind\n");

    ListenReport report(file, 13000);
    BOOST_CHECK_EQUAL(read(file), own_report(13000));
    BOOST_CHECK_EQUAL(read(left), "left behind\n");
    BOOST_CHECK_EQUAL(entries(directory.path()), 2U);
}

BOOST_AUTO_TEST_CASE(test_listen_report_without_a_file) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK_EXCEPTION(
        ListenReport(fs::path{}, 13000), std::runtime_error, starts_with("Failed to write the listen report"));
}

BOOST_AUTO_TEST_CASE(test_listen_report_rename_failure) {
    ECF_NAME_THIS_TEST();

    // A directory takes the place of the report
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";
    fs::create_directory(file);

    BOOST_CHECK_EXCEPTION(
        ListenReport(file, 13000), std::runtime_error, starts_with("Failed to create the listen report"));
    BOOST_CHECK(fs::is_directory(file));
    // The temporary file is removed
    BOOST_CHECK_EQUAL(entries(directory.path()), 1U);
}

BOOST_AUTO_TEST_CASE(test_listen_report_is_removed_with_the_report) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";

    {
        ListenReport report(file, 13000);
        BOOST_REQUIRE(fs::exists(file));
    }
    BOOST_CHECK(!fs::exists(file));
}

BOOST_AUTO_TEST_CASE(test_listen_report_given_by_a_relative_path_is_removed_after_a_change_of_directory) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto elsewhere = directory.path() / "elsewhere";
    fs::create_directory(elsewhere);
    const auto initial = fs::current_path();

    std::optional<ListenReport> report;
    fs::current_path(directory.path());
    try {
        report.emplace("listen", 13000);
        fs::current_path(elsewhere);
        report.reset();
    }
    catch (...) {
        fs::current_path(initial);
        throw;
    }
    fs::current_path(initial);
    BOOST_CHECK(!fs::exists(directory.path() / "listen"));
}

BOOST_AUTO_TEST_CASE(test_listen_report_of_another_process_is_left_in_place) {
    ECF_NAME_THIS_TEST();

    const auto directory            = MakeDirectory{}.create();
    const auto file                 = directory.path() / "listen";
    const std::string other_process = std::to_string(::getpid() + 1) + " 13000\n";
    const std::string other_port    = std::to_string(::getpid()) + " 13001\n";

    for (const auto& replacement : {other_process, other_port}) {
        {
            ListenReport report(file, 13000);
            // Another process replaces the report
            write(file, replacement);
        }
        BOOST_CHECK_EQUAL(read(file), replacement);
        fs::remove(file);
    }
}

BOOST_AUTO_TEST_CASE(test_listen_report_is_recognised_only_in_full) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";

    BOOST_CHECK(!ListenReport::reports(file, 4321, 13000)); // no report
    write(file, "4321 13000\n");
    BOOST_CHECK(ListenReport::reports(file, 4321, 13000));
    BOOST_CHECK(!ListenReport::reports(file, 4322, 13000)); // another process
    BOOST_CHECK(!ListenReport::reports(file, 4321, 13001)); // another port
    BOOST_CHECK(!ListenReport::reports(file, 432, 13000));  // a prefix of the process id
    write(file, "4321 13000");
    BOOST_CHECK(!ListenReport::reports(file, 4321, 13000)); // incomplete
    write(file, "4321 13000\n4321 13000\n");
    BOOST_CHECK(!ListenReport::reports(file, 4321, 13000)); // more than the report

    // A symbolic link to a report is not a report
    const auto link = directory.path() / "link";
    write(file, "4321 13000\n");
    fs::create_symlink(file, link);
    BOOST_CHECK(!ListenReport::reports(link, 4321, 13000));

    // Neither is a directory
    fs::remove(file);
    fs::create_directory(file);
    BOOST_CHECK(!ListenReport::reports(file, 4321, 13000));

    // Nor a FIFO, which is not opened in a way that waits for a writer
    const auto fifo = directory.path() / "fifo";
    BOOST_REQUIRE_EQUAL(::mkfifo(fifo.c_str(), 0600), 0);
    BOOST_CHECK(!ListenReport::reports(fifo, 4321, 13000));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
