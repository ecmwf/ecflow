// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <csignal>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio.hpp>
#include <boost/test/unit_test.hpp>

#include "ServerStartup.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/ScopeExit.hpp"

namespace {

///
/// @brief Waits, with a bound, for the given file to report that the given server listens on the given port.
///
/// @param[in] file The report file
/// @param[in] process The launched server, expected in the report
/// @param[in] port The port expected in the report
/// @return True when the report names the server and the port within the time allowed for a server start-up; false
///         as soon as the server exits.
///
bool reported_within(const fs::path& file, const ecf::test::scaffold::Process& process, std::uint32_t port) {
    const auto deadline = std::chrono::steady_clock::now() + ecf::test::scaffold::server_startup_timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ecf::ListenReport::reports(file, process.pid(), static_cast<int>(port))) {
            return true;
        }
        if (process.has_exited()) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

///
/// @brief Waits, with a bound, for the given file to exist while the given server runs.
///
/// @param[in] file The file, typically one written by the server
/// @param[in] process The launched server
/// @return True when the file exists within the time allowed for a server start-up; false as soon as the server exits.
///
bool exists_within(const fs::path& file, const ecf::test::scaffold::Process& process) {
    const auto deadline = std::chrono::steady_clock::now() + ecf::test::scaffold::server_startup_timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (fs::exists(file)) {
            return true;
        }
        if (process.has_exited()) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

///
/// @brief Stops the given server through the client, and checks that it exits with status 0.
///
/// @param[in,out] process The launched server; reaped on return
/// @param[in] host The host of the server
/// @param[in] port The port of the server
/// @param[in] http True when the server serves HTTP (--http)
///
void terminate_cleanly(ecf::test::scaffold::Process& process,
                       const std::string& host,
                       std::uint32_t port,
                       bool http = false) {
    ClientInvoker client;
    ecf::test::foolproof::configure_client(client, host, port);
    if (http) {
        client.enable_http();
    }
    BOOST_REQUIRE_MESSAGE(client.terminateServer() == 0, client.errorMsg());

    const auto [exited, status, output] = ecf::test::foolproof::wait_for_exit(process);
    BOOST_REQUIRE_MESSAGE(exited, "the server did not exit after --terminate: " << output);
    BOOST_CHECK_EQUAL(status, 0);
}

///
/// @brief Checks that the server refuses to start with the given value of --listen_report_file.
///
/// @param[in] value The value of the option
/// @param[in] fragment The text expected in the output of the server
///
void check_refused(const std::string& value, const std::string& fragment) {
    using namespace ecf::test::scaffold;

    auto startup = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto port = ecf::test::foolproof::reserve_port();

    auto process = ecf::test::foolproof::launch_server(
        {"--port", std::to_string(port.value()), "--listen_report_file", value}, startup.path());
    const auto [exited, status, output] = ecf::test::foolproof::wait_for_exit(process);
    BOOST_REQUIRE_MESSAGE(exited, "the server did not exit: " << output);
    BOOST_CHECK_EQUAL(status, 1);
    BOOST_CHECK_MESSAGE(output.find(fragment) != std::string::npos, output);

    const auto error = ecf::test::foolproof::probe_no_listener(port.value());
    BOOST_CHECK_MESSAGE(error == boost::asio::error::connection_refused,
                        "expected no listener after the refusal, found: " << error.message());
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Foolproof)

BOOST_AUTO_TEST_SUITE(T_ServerListenReport)

///
/// @brief Verifies that the help of the server describes --listen_report_file.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_is_described_in_the_help) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto startup = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;

    auto process                        = ecf::test::foolproof::launch_server({"--help"}, startup.path());
    const auto [exited, status, output] = ecf::test::foolproof::wait_for_exit(process);
    BOOST_REQUIRE_MESSAGE(exited, "the server did not exit: " << output);
    BOOST_CHECK_EQUAL(status, 0);
    BOOST_CHECK_MESSAGE(output.find("--listen_report_file") != std::string::npos, output);
}

namespace {

///
/// @brief Checks that a server reports the process and the port on which it listens, and removes its report when it
///        terminates.
///
/// @param[in] http True to start the server with --http
///
void check_report_until_terminated(bool http) {
    using namespace ecf::test::scaffold;
    auto startup = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto host         = MakeHost{}.create();
    auto port         = ecf::test::foolproof::reserve_port();
    const auto report = startup.path() / "listen";

    std::vector<std::string> arguments{"--port", std::to_string(port.value()), "--listen_report_file", report.string()};
    if (http) {
        arguments.emplace_back("--http");
    }
    auto process = ecf::test::foolproof::launch_server(arguments, startup.path());
    const ScopeExit process_guard([&] { process.terminate(); });

    BOOST_REQUIRE_MESSAGE(reported_within(report, process, port.value()),
                          "no report of the server on port " << port.value());
    // The report is written once the server listens
    BOOST_CHECK(!ecf::test::foolproof::connect_once(port.value()));

    terminate_cleanly(process, host.value(), port.value(), http);
    BOOST_CHECK(!fs::exists(report));
}

} // namespace

///
/// @brief Verifies that a server reports the process and the port on which it listens, and removes its report when it
///        terminates.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_names_the_server_until_it_terminates) {
    ECF_NAME_THIS_TEST();

    check_report_until_terminated(false);
}

///
/// @brief Verifies the same of a server started with --http.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_names_the_http_server_until_it_terminates) {
    ECF_NAME_THIS_TEST();

    check_report_until_terminated(true);
}

///
/// @brief Verifies that a relative --listen_report_file names a file of the directory in which the server starts, not
///        of ECF_HOME, into which the server changes.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_is_relative_to_the_start_directory) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto startup = MakeDirectory{}.create();
    auto home    = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    WithTestEnvironmentVariable ecf_home("ECF_HOME", home.path().string());
    auto host = MakeHost{}.create();
    auto port = ecf::test::foolproof::reserve_port();

    auto process = ecf::test::foolproof::launch_server(
        {"--port", std::to_string(port.value()), "--listen_report_file", "listen"}, startup.path());
    const ScopeExit process_guard([&] { process.terminate(); });

    BOOST_REQUIRE_MESSAGE(reported_within(startup.path() / "listen", process, port.value()),
                          "no report of the server in the start directory");
    BOOST_CHECK(!fs::exists(home.path() / "listen"));

    terminate_cleanly(process, host.value(), port.value());
    BOOST_CHECK(!fs::exists(startup.path() / "listen"));
}

///
/// @brief Verifies that a server keeps its report when it handles SIGTERM, saving a checkpoint and continuing.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_is_kept_on_sigterm) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto startup = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto host         = MakeHost{}.create();
    auto port         = ecf::test::foolproof::reserve_port();
    const auto report = startup.path() / "listen";
    // The checkpoint, saved on SIGTERM, is not saved otherwise during the test (the first is due after 120 s)
    const auto checkpoint = startup.path() / (host.value() + "." + std::to_string(port.value()) + ".ecf.check");

    auto process = ecf::test::foolproof::launch_server(
        {"--port", std::to_string(port.value()), "--listen_report_file", report.string()}, startup.path());
    const ScopeExit process_guard([&] { process.terminate(); });
    BOOST_REQUIRE_MESSAGE(reported_within(report, process, port.value()),
                          "no report of the server on port " << port.value());

    BOOST_REQUIRE_EQUAL(::kill(process.pid(), SIGTERM), 0);
    BOOST_REQUIRE_MESSAGE(exists_within(checkpoint, process), "the server did not save a checkpoint on SIGTERM");
    BOOST_CHECK(process.is_running());
    BOOST_CHECK(ecf::ListenReport::reports(report, process.pid(), static_cast<int>(port.value())));

    terminate_cleanly(process, host.value(), port.value());
    BOOST_CHECK(!fs::exists(report));
}

///
/// @brief Verifies that a server whose report cannot be written stops, with exit status 1.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_unwritable_stops_the_server) {
    ECF_NAME_THIS_TEST();

    auto directory = ecf::test::scaffold::MakeDirectory{}.create();
    check_refused((directory.path() / "missing" / "listen").string(), "Failed to");
}

///
/// @brief Verifies that a server refuses an empty --listen_report_file.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_requires_a_file_name) {
    ECF_NAME_THIS_TEST();

    check_refused("", "--listen_report_file requires a file name");
}

///
/// @brief Verifies that a server refuses a relative --listen_report_file when the directory in which it starts no
///        longer exists, so that the file cannot be named.
///
BOOST_AUTO_TEST_CASE(test_server_listen_report_requires_a_start_directory_for_a_relative_file) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto parent = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto port         = ecf::test::foolproof::reserve_port();
    const auto doomed = parent.path() / "removed";
    fs::create_directory(doomed);

    // The shell removes its own working directory, given as its first argument, before it runs the server in it,
    // without the password file variables emptied for the clients
    std::string unset;
    for (const auto& variable : ecf::test::scaffold::empty_password_file_variables()) {
        unset += "unset " + variable + "; ";
    }
    const std::string command =
        unset + "rmdir \"$1\" && exec \"$0\" --port " + std::to_string(port.value()) + " --listen_report_file listen";
    Process process(
        "/bin/sh", {"-c", command, ecf::test::foolproof::ecflow_server_executable().string(), doomed.string()}, doomed);
    const auto [exited, status, output] = ecf::test::foolproof::wait_for_exit(process);
    BOOST_REQUIRE_MESSAGE(exited, "the server did not exit: " << output);
    BOOST_CHECK_EQUAL(status, 1);
    BOOST_CHECK_MESSAGE(output.find("--listen_report_file listen") != std::string::npos, output);
    BOOST_CHECK(!fs::exists(doomed));
}

///
/// @brief Verifies that the start-up report accepts its own server, once the server listens on its port.
///
BOOST_AUTO_TEST_CASE(test_startup_report_accepts_its_own_server) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto startup = MakeDirectory{}.create();
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto port = ecf::test::foolproof::reserve_port();
    ecf::test::foolproof::StartupReport report;

    auto process =
        ecf::test::foolproof::launch_server(report.with({"--port=" + std::to_string(port.value())}), startup.path());
    const ScopeExit process_guard([&] { BOOST_CHECK_EQUAL(process.terminate(), 0); });

    const auto error = report.wait_for(process, port.value());
    BOOST_REQUIRE_MESSAGE(error.empty(), error);
    BOOST_CHECK(ecf::ListenReport::reports(report.file(), process.pid(), static_cast<int>(port.value())));
    // The report lives apart from the directory of the test
    BOOST_CHECK(!fs::equivalent(report.file().parent_path(), startup.path()));
}

///
/// @brief Verifies that the start-up report rejects a server whose port is served by another ecFlow server, as soon as
///        the server exits, although the port answers.
///
BOOST_AUTO_TEST_CASE(test_startup_report_rejects_a_port_served_by_another_server) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto port = ecf::test::foolproof::reserve_port();

    auto first_startup = MakeDirectory{}.create();
    ecf::test::foolproof::StartupReport first_report;
    auto first = ecf::test::foolproof::launch_server(first_report.with({"--port=" + std::to_string(port.value())}),
                                                     first_startup.path());
    const ScopeExit first_guard([&] { BOOST_CHECK_EQUAL(first.terminate(), 0); });
    const auto first_error = first_report.wait_for(first, port.value());
    BOOST_REQUIRE_MESSAGE(first_error.empty(), first_error);

    auto second_startup = MakeDirectory{}.create();
    ecf::test::foolproof::StartupReport second_report;
    auto second = ecf::test::foolproof::launch_server(second_report.with({"--port=" + std::to_string(port.value())}),
                                                      second_startup.path());
    const ScopeExit second_guard([&] { second.terminate(); });

    // The port answers, served by the first server
    BOOST_CHECK(!ecf::test::foolproof::connect_once(port.value()));

    const auto started = std::chrono::steady_clock::now();
    const auto error   = second_report.wait_for(second, port.value());
    const auto elapsed = std::chrono::steady_clock::now() - started;
    BOOST_CHECK_MESSAGE(error.find("exited") != std::string::npos, "unexpected outcome: [" << error << "]");
    BOOST_CHECK_MESSAGE(error.find("Could not bind port " + std::to_string(port.value())) != std::string::npos, error);
    BOOST_CHECK_MESSAGE(elapsed < std::chrono::seconds(10),
                        "reported after " << std::chrono::duration_cast<std::chrono::seconds>(elapsed).count() << " s");
}

///
/// @brief Verifies that the start-up report rejects a server that does not report within the timeout, without
///        reading its output, and leaves the server to the test.
///
BOOST_AUTO_TEST_CASE(test_startup_report_ends_at_the_deadline) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto startup = MakeDirectory{}.create();
    ecf::test::foolproof::StartupReport report;

    // A child that never reports
    Process process("/bin/sh", report.with({"-c", "exec sleep 30"}), startup.path());
    const ScopeExit process_guard([&] { process.terminate(); });

    const auto started = std::chrono::steady_clock::now();
    const auto error   = report.wait_for(process, 3141, std::chrono::seconds(1));
    const auto elapsed = std::chrono::steady_clock::now() - started;
    BOOST_CHECK_MESSAGE(error.find("did not report") != std::string::npos, "unexpected outcome: [" << error << "]");
    BOOST_CHECK(!process.has_exited());
    // The wait honours the timeout given, not the default bound of a start-up
    const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    BOOST_CHECK_MESSAGE(waited >= 1000 && waited < 10000, "waited " << waited << " ms");
}

BOOST_AUTO_TEST_SUITE_END() // T_ServerListenReport

BOOST_AUTO_TEST_SUITE_END() // S_Foolproof
