// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <chrono>
    #include <string>

    #include <boost/test/unit_test.hpp>

    #include "ecflow/core/PasswordEncryption.hpp"
    #include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::persona;

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Server)

namespace {

/// The identity and capabilities of a running server, read from /proc
ProcessStatus status_of(const LaunchedServer& server) {
    return ProcessStatus::parse(read_file("/proc/" + std::to_string(server.pid()) + "/status"));
}

} // namespace

///
/// @brief A server launched under the server account with the two capabilities as ambient answers a client, runs as
///        that account with exactly CAP_SETUID and CAP_SETGID, and is gone once stopped.
///
BOOST_AUTO_TEST_CASE(test_server_runs_as_the_server_account_with_ambient_capabilities) {
    ECF_NAME_THIS_TEST();

    LaunchedServer server(Launch{});
    server.require_ready();

    ClientInvoker client;
    server.configure(client, alice);
    BOOST_REQUIRE_MESSAGE(client.pingServer() == 0, client.errorMsg());

    const auto status = status_of(server);
    BOOST_CHECK_EQUAL(status.uids[0], ids_of(server_account).first);
    BOOST_CHECK_EQUAL(status.uids[1], ids_of(server_account).first);
    BOOST_CHECK_EQUAL(status.gids[0], ids_of(server_account).second);
    BOOST_CHECK_EQUAL(status.permitted, setid_capabilities);
    BOOST_CHECK_EQUAL(status.effective, setid_capabilities);
    BOOST_CHECK_EQUAL(status.ambient, setid_capabilities);

    const pid_t pid = server.pid();
    server.stop();
    BOOST_CHECK(read_file("/proc/" + std::to_string(pid) + "/status").empty());
}

///
/// @brief The test users authenticate with the passwords provisioned by the harness: an authenticated request (unlike a
///        ping, which is not authenticated) succeeds with them, and is refused with a wrong password.
///
BOOST_AUTO_TEST_CASE(test_server_authenticates_the_provisioned_users) {
    ECF_NAME_THIS_TEST();

    LaunchedServer server(Launch{});
    server.require_ready();

    for (const auto& user : {alice, bob}) {
        ClientInvoker client;
        server.configure(client, user);
        BOOST_CHECK_MESSAGE(client.getDefs() == 0, user << ": " << client.errorMsg());
    }

    ClientInvoker intruder;
    server.configure(intruder, alice);
    intruder.set_password(PasswordEncryption::encrypt("not the password", alice));
    BOOST_CHECK(intruder.getDefs() != 0);
    BOOST_CHECK_MESSAGE(intruder.errorMsg().find("uthentication") != std::string::npos, intruder.errorMsg());
}

///
/// @brief A launch that never becomes ready is reported as such within the bound, and its process is killed and
///        collected; so is a server still running at the end of a wait for its exit.
///
BOOST_AUTO_TEST_CASE(test_launch_that_never_becomes_ready_is_bounded_and_cleaned_up) {
    ECF_NAME_THIS_TEST();

    // A program of the server account that runs, but never listens
    AccountDirectory directory(server_account, 0755);
    const auto program = directory.path() / "silent";
    write_file_of(program, "#!/bin/sh\nexec sleep 600\n", server_account, 0700);

    Launch launch;
    launch.executable = program;
    {
        LaunchedServer server(launch);
        const auto start = std::chrono::steady_clock::now();
        BOOST_CHECK(!server.wait_until_ready());
        BOOST_CHECK(std::chrono::steady_clock::now() - start <
                    ecf::test::scaffold::server_startup_timeout + std::chrono::seconds(10));
        const pid_t pid = server.pid();
        BOOST_REQUIRE(pid > 0);
        server.stop();
        BOOST_CHECK_EQUAL(server.pid(), -1);
        BOOST_CHECK(read_file("/proc/" + std::to_string(pid) + "/status").empty());
    }
    {
        LaunchedServer server(launch);
        const pid_t pid = server.pid();
        BOOST_CHECK(!server.wait_for_exit().has_value()); // still running at the end of the wait: killed
        BOOST_CHECK_EQUAL(server.pid(), -1);
        BOOST_CHECK(read_file("/proc/" + std::to_string(pid) + "/status").empty());
    }
}

///
/// @brief A server launched from a private copy of its executable, with the two capabilities as file capabilities,
///        runs with them as permitted only; another account cannot execute the copy.
///
BOOST_AUTO_TEST_CASE(test_server_runs_from_a_private_copy_with_file_capabilities) {
    ECF_NAME_THIS_TEST();

    PrivateCopy copy(
        fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_server", server_account, "cap_setuid,cap_setgid=p");
    Launch launch;
    launch.setid      = false;
    launch.executable = copy.path();
    LaunchedServer server(launch);
    server.require_ready();

    const auto status = status_of(server);
    BOOST_CHECK_EQUAL(status.uids[0], ids_of(server_account).first);
    BOOST_CHECK_EQUAL(status.permitted, setid_capabilities);
    BOOST_CHECK_EQUAL(status.effective, 0U);
    BOOST_CHECK_EQUAL(status.ambient, 0U);

    const auto [other_status, other_output] = run_as(alice, false, copy.path(), {"--version"});
    BOOST_CHECK_MESSAGE(other_status == 126, "status " << other_status << ": " << other_output);
}

///
/// @brief A server reads its configuration file, <host>.<port>.ecf.cfg, from its home.
///
BOOST_AUTO_TEST_CASE(test_server_reads_its_configuration_file) {
    ECF_NAME_THIS_TEST();

    Launch launch;
    launch.configuration = R"({"version": 1, "ecflow": {"server": {"variables": {"ECF_CHECKINTERVAL": 47}}}})";
    LaunchedServer server(launch);
    server.require_ready();

    const std::string log = server.log();
    BOOST_CHECK_MESSAGE(
        log.find("ecf.cfg (" + server.configuration_file().string() + ") = loaded") != std::string::npos, log);
    BOOST_CHECK_MESSAGE(log.find("ECF_CHECKINTERVAL = 47 @") != std::string::npos, log);
}

///
/// @brief A server refusing its configuration exits by itself, with a non-zero status and its reason, without
/// listening.
///
BOOST_AUTO_TEST_CASE(test_server_refusing_its_configuration_exits) {
    ECF_NAME_THIS_TEST();

    Launch launch;
    launch.configuration = R"({"version": 1, "ecflow": {"server": {"variables": {"ECF_CHECKINTERVAL": 0}}}})";
    LaunchedServer server(launch);

    const auto status = server.wait_for_exit();
    BOOST_REQUIRE_MESSAGE(status.has_value(), "The server did not exit:\n" << server.output());
    BOOST_CHECK_NE(*status, 0);
    BOOST_CHECK_MESSAGE(server.output().find("ECF_CHECKINTERVAL") != std::string::npos, server.output());

    ClientInvoker client;
    server.configure(client, alice);
    BOOST_CHECK(client.pingServer() != 0);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
