// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <unistd.h>

#include <sys/stat.h>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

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

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_ListenReport)

///
/// @brief Verifies that a listen report holds the process identifier and the port, and that no temporary file is left
///        beside it.
///
ECF_TEST_CASE(test_listen_report_names_the_process_and_the_port) {
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";

    ListenReport report(file, 13000);
    ECF_CHECK_EQUAL(read(file), own_report(13000));
    ECF_CHECK(ListenReport::reports(file, ::getpid(), 13000));
    // Written to a temporary file, then renamed: no other file is left
    ECF_CHECK_EQUAL(entries(directory.path()), 1U);
}

///
/// @brief Verifies that a listen report replaces the content of a file left by an earlier run.
///
ECF_TEST_CASE(test_listen_report_replaces_an_earlier_file) {
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";
    write(file, "left by an earlier run\n");

    ListenReport report(file, 13000);
    ECF_CHECK_EQUAL(read(file), own_report(13000));
}

///
/// @brief Verifies that a listen report replaces a symbolic link with a regular file, and leaves the target of the link
///        unchanged.
///
ECF_TEST_CASE(test_listen_report_replaces_a_symbolic_link_without_following_it) {
    const auto directory = MakeDirectory{}.create();
    const auto target    = directory.path() / "target";
    const auto file      = directory.path() / "listen";
    write(target, "untouched\n");
    fs::create_symlink(target, file);

    ListenReport report(file, 13000);
    ECF_CHECK(!fs::is_symlink(file));
    ECF_CHECK_EQUAL(read(file), own_report(13000));
    ECF_CHECK_EQUAL(read(target), "untouched\n");
}

///
/// @brief Verifies that a listen report in a missing directory throws, and that nothing is created.
///
ECF_TEST_CASE(test_listen_report_write_failure) {
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "missing" / "listen";

    ECF_CHECK_EXCEPTION(
        ListenReport(file, 13000), std::runtime_error, starts_with("Failed to write the listen report"));
    ECF_CHECK_EQUAL(entries(directory.path()), 0U);
}

///
/// @brief Verifies that a listen report is written even if a temporary file of the same process identifier exists, and
///        that this file is left unchanged.
///
ECF_TEST_CASE(test_listen_report_is_written_despite_a_temporary_file_left_behind) {
    // A temporary file left by an earlier process with the same id, killed before renaming it
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";
    const auto left      = directory.path() / ("listen." + std::to_string(::getpid()) + ".tmp");
    write(left, "left behind\n");

    ListenReport report(file, 13000);
    ECF_CHECK_EQUAL(read(file), own_report(13000));
    ECF_CHECK_EQUAL(read(left), "left behind\n");
    ECF_CHECK_EQUAL(entries(directory.path()), 2U);
}

///
/// @brief Verifies that a listen report with an empty path throws as a failure to write.
///
ECF_TEST_CASE(test_listen_report_without_a_file) {
    ECF_CHECK_EXCEPTION(
        ListenReport(fs::path{}, 13000), std::runtime_error, starts_with("Failed to write the listen report"));
}

///
/// @brief Verifies that a listen report throws when a directory has its name, and that its temporary file is removed.
///
ECF_TEST_CASE(test_listen_report_rename_failure) {
    // A directory takes the place of the report
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";
    fs::create_directory(file);

    ECF_CHECK_EXCEPTION(
        ListenReport(file, 13000), std::runtime_error, starts_with("Failed to create the listen report"));
    ECF_CHECK(fs::is_directory(file));
    // The temporary file is removed
    ECF_CHECK_EQUAL(entries(directory.path()), 1U);
}

///
/// @brief Verifies that the file of a listen report is removed when the report is destroyed.
///
ECF_TEST_CASE(test_listen_report_is_removed_with_the_report) {
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";

    {
        ListenReport report(file, 13000);
        ECF_REQUIRE(fs::exists(file));
    }
    ECF_CHECK(!fs::exists(file));
}

///
/// @brief Verifies that a listen report created with a relative path is removed even if the current directory has
///        changed since.
///
ECF_TEST_CASE(test_listen_report_given_by_a_relative_path_is_removed_after_a_change_of_directory) {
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
    ECF_CHECK(!fs::exists(directory.path() / "listen"));
}

///
/// @brief Verifies that destroying a listen report leaves the file in place when it now names another process or port.
///
ECF_TEST_CASE(test_listen_report_of_another_process_is_left_in_place) {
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
        ECF_CHECK_EQUAL(read(file), replacement);
        fs::remove(file);
    }
}

///
/// @brief Verifies that a file counts as a listen report only if it is a regular file whose whole content matches the
///        process and the port.
///
ECF_TEST_CASE(test_listen_report_is_recognised_only_in_full) {
    const auto directory = MakeDirectory{}.create();
    const auto file      = directory.path() / "listen";

    ECF_CHECK(!ListenReport::reports(file, 4321, 13000)); // no report
    write(file, "4321 13000\n");
    ECF_CHECK(ListenReport::reports(file, 4321, 13000));
    ECF_CHECK(!ListenReport::reports(file, 4322, 13000)); // another process
    ECF_CHECK(!ListenReport::reports(file, 4321, 13001)); // another port
    ECF_CHECK(!ListenReport::reports(file, 432, 13000));  // a prefix of the process id
    write(file, "4321 13000");
    ECF_CHECK(!ListenReport::reports(file, 4321, 13000)); // incomplete
    write(file, "4321 13000\n4321 13000\n");
    ECF_CHECK(!ListenReport::reports(file, 4321, 13000)); // more than the report

    // A symbolic link to a report is not a report
    const auto link = directory.path() / "link";
    write(file, "4321 13000\n");
    fs::create_symlink(file, link);
    ECF_CHECK(!ListenReport::reports(link, 4321, 13000));

    // Neither is a directory
    fs::remove(file);
    fs::create_directory(file);
    ECF_CHECK(!ListenReport::reports(file, 4321, 13000));

    // Nor a FIFO, which is not opened in a way that waits for a writer
    const auto fifo = directory.path() / "fifo";
    ECF_REQUIRE_EQUAL(::mkfifo(fifo.c_str(), 0600), 0);
    ECF_CHECK(!ListenReport::reports(fifo, 4321, 13000));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
