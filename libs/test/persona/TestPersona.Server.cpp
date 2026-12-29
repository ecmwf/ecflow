// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <chrono>
    #include <string>

    #include "ecflow/core/PasswordEncryption.hpp"
    #include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf::test::persona;

ECF_TEST_SUITE(S_Persona)

ECF_TEST_SUITE(T_Server)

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
ECF_TEST_CASE(test_server_runs_as_the_server_account_with_ambient_capabilities) {
    LaunchedServer server(Launch{});
    server.require_ready();

    ClientInvoker client;
    server.configure(client, alice);
    ECF_REQUIRE_MESSAGE(client.pingServer() == 0, client.errorMsg());

    const auto status = status_of(server);
    ECF_CHECK_EQUAL(status.uids[0], ids_of(server_account).first);
    ECF_CHECK_EQUAL(status.uids[1], ids_of(server_account).first);
    ECF_CHECK_EQUAL(status.gids[0], ids_of(server_account).second);
    ECF_CHECK_EQUAL(status.permitted, setid_capabilities);
    ECF_CHECK_EQUAL(status.effective, setid_capabilities);
    ECF_CHECK_EQUAL(status.ambient, setid_capabilities);

    const pid_t pid = server.pid();
    server.stop();
    ECF_CHECK(read_file("/proc/" + std::to_string(pid) + "/status").empty());
}

///
/// @brief The test users authenticate with the passwords provisioned by the harness: an authenticated request (unlike a
///        ping, which is not authenticated) succeeds with them, and is refused with a wrong password.
///
ECF_TEST_CASE(test_server_authenticates_the_provisioned_users) {
    LaunchedServer server(Launch{});
    server.require_ready();

    for (const auto& user : {alice, bob}) {
        ClientInvoker client;
        server.configure(client, user);
        ECF_CHECK_MESSAGE(client.getDefs() == 0, user << ": " << client.errorMsg());
    }

    ClientInvoker intruder;
    server.configure(intruder, alice);
    intruder.set_password(PasswordEncryption::encrypt("not the password", alice));
    ECF_CHECK(intruder.getDefs() != 0);
    ECF_CHECK_MESSAGE(intruder.errorMsg().find("uthentication") != std::string::npos, intruder.errorMsg());
}

///
/// @brief A launch that never becomes ready is reported as such within the bound, and its process is killed and
///        collected; so is a server still running at the end of a wait for its exit.
///
ECF_TEST_CASE(test_launch_that_never_becomes_ready_is_bounded_and_cleaned_up) {
    // A program of the server account that runs, but never listens
    AccountDirectory directory(server_account, 0755);
    const auto program = directory.path() / "silent";
    write_file_of(program, "#!/bin/sh\nexec sleep 600\n", server_account, 0700);

    Launch launch;
    launch.executable = program;
    {
        LaunchedServer server(launch);
        const auto start = std::chrono::steady_clock::now();
        ECF_CHECK(!server.wait_until_ready());
        ECF_CHECK(std::chrono::steady_clock::now() - start <
                  ecf::test::scaffold::server_startup_timeout + std::chrono::seconds(10));
        const pid_t pid = server.pid();
        ECF_REQUIRE(pid > 0);
        server.stop();
        ECF_CHECK_EQUAL(server.pid(), -1);
        ECF_CHECK(read_file("/proc/" + std::to_string(pid) + "/status").empty());
    }
    {
        LaunchedServer server(launch);
        const pid_t pid = server.pid();
        ECF_CHECK(!server.wait_for_exit().has_value()); // still running at the end of the wait: killed
        ECF_CHECK_EQUAL(server.pid(), -1);
        ECF_CHECK(read_file("/proc/" + std::to_string(pid) + "/status").empty());
    }
}

///
/// @brief A server launched from a private copy of its executable, with the two capabilities as file capabilities,
///        runs with them as permitted only; another account cannot execute the copy.
///
ECF_TEST_CASE(test_server_runs_from_a_private_copy_with_file_capabilities) {
    PrivateCopy copy(
        fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_server", server_account, "cap_setuid,cap_setgid=p");
    Launch launch;
    launch.setid      = false;
    launch.executable = copy.path();
    LaunchedServer server(launch);
    server.require_ready();

    const auto status = status_of(server);
    ECF_CHECK_EQUAL(status.uids[0], ids_of(server_account).first);
    ECF_CHECK_EQUAL(status.permitted, setid_capabilities);
    ECF_CHECK_EQUAL(status.effective, 0U);
    ECF_CHECK_EQUAL(status.ambient, 0U);

    const auto [other_status, other_output] = run_as(alice, false, copy.path(), {"--version"});
    ECF_CHECK_MESSAGE(other_status == 126, "status " << other_status << ": " << other_output);
}

///
/// @brief A server reads its configuration file, <host>.<port>.ecf.cfg, from its home.
///
ECF_TEST_CASE(test_server_reads_its_configuration_file) {
    Launch launch;
    launch.configuration = R"({"version": 1, "ecflow": {"server": {"variables": {"ECF_CHECKINTERVAL": 47}}}})";
    LaunchedServer server(launch);
    server.require_ready();

    const std::string log = server.log();
    ECF_CHECK_MESSAGE(log.find("ecf.cfg (" + server.configuration_file().string() + ") = loaded") != std::string::npos,
                      log);
    ECF_CHECK_MESSAGE(log.find("ECF_CHECKINTERVAL = 47 @") != std::string::npos, log);
}

///
/// @brief A server refusing its configuration exits by itself, with a non-zero status and its reason, without
/// listening.
///
ECF_TEST_CASE(test_server_refusing_its_configuration_exits) {
    Launch launch;
    launch.configuration = R"({"version": 1, "ecflow": {"server": {"variables": {"ECF_CHECKINTERVAL": 0}}}})";
    LaunchedServer server(launch);

    const auto status = server.wait_for_exit();
    ECF_REQUIRE_MESSAGE(status.has_value(), "The server did not exit:\n" << server.output());
    ECF_CHECK_NE(*status, 0);
    ECF_CHECK_MESSAGE(server.output().find("ECF_CHECKINTERVAL") != std::string::npos, server.output());

    ClientInvoker client;
    server.configure(client, alice);
    ECF_CHECK(client.pingServer() != 0);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()

#endif // defined(__linux__)
