// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "PermissionsServer.hpp"
#include "PortTaker.hpp"
#include "SCPort.hpp"
#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/test/scaffold/EcfPortLock.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
#include "ecflow/test/scaffold/LockWitness.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::test::Credentials;
using ecf::test::PermissionsServer;

namespace {

// The port named by a message of the harness about a failed start, as "on port <port>"; empty when none
std::string port_named_by(const std::string& message) {
    const std::string marker = "on port ";
    const auto start         = message.find(marker);
    if (start == std::string::npos) {
        return {};
    }
    const auto from = start + marker.size();
    const auto end  = message.find_first_not_of("0123456789", from);
    return message.substr(from, end == std::string::npos ? std::string::npos : end - from);
}

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_PermissionsHarness)

///
/// @brief Verifies that the harness configures the server attribute, and authenticates exactly the identities given,
///        the user running the test excluded.
///
ECF_TEST_CASE(test_permissions_harness_identities) {
    const Credentials admin{"admin", "admin-secret"};
    const Credentials alice{"alice", "alice-secret"};
    PermissionsServer server(
        admin, {alice}, R"([{"user": "admin", "permissions": "rwxlops"}, {"user": "alice", "permissions": "r"}])");

    auto client = server.client(alice);
    ECF_REQUIREM(client->getDefs() == 0, client->errorMsg());
    ECF_REQUIRE(client->defs()->server_state().permissions() != nullptr);
    ECF_CHECK_EQUAL(client->defs()->server_state().permissions()->to_cli(), "admin:rwxlops,alice:r");

    ECF_CHECK(server.client(Credentials{"alice", "wrong"})->getDefs() != 0);
    ECF_CHECK(server.client(Credentials{"mallory", "mallory-secret"})->getDefs() != 0);

    // The user running the test, without explicit credentials, is not authenticated; no password file is read
    ECF_REQUIRE(std::getenv("ECF_PASSWD") != nullptr);
    ECF_CHECK_EQUAL(std::string(std::getenv("ECF_PASSWD")), "");
    ECF_REQUIRE(std::getenv("ECF_CUSTOM_PASSWD") != nullptr);
    ECF_CHECK_EQUAL(std::string(std::getenv("ECF_CUSTOM_PASSWD")), "");
    ClientInvoker plain(std::string(ecf::string_constants::localhost), server.port());
    plain.set_throw_on_error(false);
    plain.set_connection_attempts(1);
    ECF_CHECK(plain.getDefs() != 0);

    // Tear-down uses the administrator's identity, and leaves no server behind
    ECF_CHECK(server.stop());
    ECF_CHECK(server.administrator()->pingServer() != 0);
    ECF_CHECK(!server.stop());
}

///
/// @brief Verifies that the harness also runs a server without a server attribute.
///
ECF_TEST_CASE(test_permissions_harness_without_server_attribute) {
    PermissionsServer server(Credentials{"admin", "admin-secret"}, {}, "");

    auto client = server.administrator();
    ECF_REQUIREM(client->getDefs() == 0, client->errorMsg());
    ECF_CHECK(client->defs()->server_state().permissions() == nullptr);
}

///
/// @brief Verifies that the harness runs an HTTP server, and its clients use HTTP, whatever the JSON spacing.
///
ECF_TEST_CASE(test_permissions_harness_http) {
    for (const auto* settings : {R"("http": true)", R"("http":true)", "\"http\"\n:\ttrue"}) {
        ECF_TEST_CONTEXT("settings: " << settings) {
            PermissionsServer server(Credentials{"admin", "admin-secret"},
                                     {},
                                     "",
                                     std::chrono::seconds(30),
                                     std::nullopt,
                                     std::nullopt,
                                     false,
                                     settings);
            auto client = server.administrator();
            ECF_CHECK_EQUAL(client->pingServer(), 0);
            ECF_CHECK(client->effective_protocol() == ecf::Protocol::Http);
        }
    }
}

///
/// @brief Verifies that a server refused at start-up is stopped, and its port released.
///
ECF_TEST_CASE(test_permissions_harness_start_failure_cleans_up) {
    using ecf::test::scaffold::LockFile;
    using ecf::test::scaffold::LockWitness;

    // The lock file is recognised by its identity, since another test can reserve the port as soon as it is released
    std::optional<LockWitness> lock;
    int starts           = 0;
    const auto hold_lock = [&](const fs::path&, const std::string& port) {
        ++starts;
        lock.emplace(LockFile::port_lock_path(port));
    };
    std::string message;
    try {
        // An invalid server attribute stops the start-up of the server
        PermissionsServer server(Credentials{"admin", "admin-secret"},
                                 {},
                                 R"("not a list")",
                                 std::chrono::seconds(5),
                                 std::nullopt,
                                 std::nullopt,
                                 false,
                                 {},
                                 hold_lock);
        ECF_FAIL("the harness accepted a server that did not start");
    }
    catch (const std::runtime_error& e) {
        message = e.what();
    }
    ECF_CHECKM(!port_named_by(message).empty(), message);
    ECF_REQUIRE(lock);
    ECF_CHECK(lock->removed());
    // Another port would not change this failure
    ECF_CHECK_EQUAL(starts, 1);
}

///
/// @brief Verifies that a server whose port is taken before it starts is started on another port, with the files of
///        that port only, and that the port taken is released.
///
ECF_TEST_CASE(test_permissions_harness_moves_to_another_port_when_its_port_is_taken) {
    using ecf::test::scaffold::LockFile;
    using ecf::test::scaffold::LockWitness;

    ecf::test::PortTaker taker;
    std::vector<std::string> tried;
    // The lock file is recognised by its identity, since another test can reserve the port as soon as it is released
    std::optional<LockWitness> lock;
    PermissionsServer server(Credentials{"admin", "admin-secret"},
                             {},
                             "",
                             std::chrono::seconds(30),
                             std::nullopt,
                             std::nullopt,
                             false,
                             {},
                             [&](const fs::path&, const std::string& port) {
                                 tried.push_back(port);
                                 if (tried.size() == 1) {
                                     lock.emplace(LockFile::port_lock_path(port));
                                     taker.take(port);
                                 }
                             });
    // Another process can take the second port too
    ECF_REQUIRE_GE(tried.size(), 2u);
    ECF_CHECK_NE(tried.front(), tried.back());
    ECF_CHECK_EQUAL(server.port(), tried.back());
    ECF_CHECK(lock->removed());
    for (const auto& entry : fs::recursive_directory_iterator(server.directory())) {
        const auto name = entry.path().filename().string();
        ECF_CHECKM(name.find("." + tried[0] + ".") == std::string::npos, {"left from the first port: ", name});
    }
    ECF_CHECK_EQUAL(server.administrator()->pingServer(), 0);
}

///
/// @brief Verifies that a server refusing to terminate is killed, and its port released.
///
ECF_TEST_CASE(test_permissions_harness_stop_kills_when_refused) {
    PermissionsServer server(Credentials{"admin", "admin-secret"}, {}, "");
    // The lock file is recognised by its identity, since another test can reserve the port as soon as it is released
    const ecf::test::scaffold::LockWitness lock(ecf::test::scaffold::LockFile::port_lock_path(server.port()));
    ECF_CHECK(!lock.removed());

    ECF_CHECK(!server.stop(Credentials{"mallory", "mallory-secret"}));
    ECF_CHECK(!server.running());
    ECF_CHECK(lock.removed());
}

///
/// @brief Verifies that a server process killed from outside the harness is reported as not running, and stopped.
///
ECF_TEST_CASE(test_permissions_harness_reports_killed_server) {
    using namespace ecf::test::scaffold;

    // The test holds the reservation of the port, used by both servers below, until its end: the port is never
    // released while a server listens on it
    const auto reserved = MakePort{}.with(AutomaticPortValue{Port::default_port}).create_owned();
    const auto port     = std::to_string(reserved->value());

    const Credentials admin{"admin", "admin-secret"};
    PermissionsServer server(admin, {}, "", std::chrono::seconds(30), port);
    ECF_REQUIRE(server.running());

    ECF_REQUIRE_EQUAL(::kill(server.pid(), SIGKILL), 0);

    // The process is not reaped by the harness until it is stopped
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (server.running() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ECF_CHECK(!server.running());

    // Another server now answers on the port, with the same credentials: stopping the killed server leaves it alone
    PermissionsServer other(admin, {}, "", std::chrono::seconds(30), port);
    ECF_REQUIRE(other.running());

    ECF_CHECK(!server.stop());
    ECF_CHECK(other.running());
    ECF_CHECK_EQUAL(other.administrator()->pingServer(), 0);
}

///
/// @brief Verifies that a port inherited through ECF_HOST and ECF_PORT is ignored: the harness reserves its own.
///
ECF_TEST_CASE(test_permissions_harness_ignores_inherited_port) {
    using namespace ecf::test::scaffold;

    // A port held by someone else, named by the environment
    const auto held = ecf::SCPort::next();
    WithTestEnvironmentVariable host("ECF_HOST", "localhost");
    WithTestEnvironmentVariable inherited("ECF_PORT", held);

    {
        PermissionsServer server(Credentials{"admin", "admin-secret"}, {}, "");
        ECF_CHECK_NE(server.port(), held);
        ECF_CHECK(server.running());
    }
    ECF_CHECK(!EcfPortLock::is_free(std::stoi(held))); // still held by its owner
    EcfPortLock::remove(held);
}

///
/// @brief Verifies that a process that cannot be launched leaves no port reserved.
///
ECF_TEST_CASE(test_permissions_harness_launch_failure_cleans_up) {
    // Reservations are made in a directory of the test's own
    auto locks = ecf::test::scaffold::MakeDirectory{}.create();
    ecf::test::scaffold::WithTestEnvironmentVariable lock_directory("ECF_PORT_LOCK_DIR", locks.path().string());

    ECF_CHECK_THROW(PermissionsServer(Credentials{"admin", "admin-secret"},
                                      {},
                                      "",
                                      std::chrono::seconds(5),
                                      std::nullopt,
                                      fs::current_path() / "no_such_executable"),
                    std::exception);
    ECF_CHECK(fs::is_empty(locks.path()));
}

///
/// @brief Verifies that, when another server answers on the port, the harness reports the failed start as soon as its
///        server exits, and neither stops the other server nor releases its port.
///
ECF_TEST_CASE(test_permissions_harness_ownership_mismatch_spares_foreign_server) {
    const Credentials admin{"admin", "admin-secret"};
    PermissionsServer foreign(admin, {}, "");

    // A second server on the same port cannot bind, and the foreign one answers, with the same credentials: the start
    // fails as soon as the second server exits, without waiting for an answer on the port
    const auto started = std::chrono::steady_clock::now();
    try {
        PermissionsServer second(admin, {}, "", std::chrono::seconds(30), foreign.port());
        ECF_FAIL("the harness accepted a server whose port is served by another server");
    }
    catch (const std::runtime_error& e) {
        const std::string message = e.what();
        ECF_CHECKM(message.find("exited before reporting that it listens") != std::string::npos, message);
        // The message carries the output of the server, which states why it exited
        ECF_CHECKM(message.find("Could not bind port " + foreign.port()) != std::string::npos, message);
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECKM(elapsed < std::chrono::seconds(10),
               {"reported after ", std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), " s"});

    ECF_CHECK(foreign.running());
    ECF_CHECK_EQUAL(foreign.administrator()->pingServer(), 0);
    ECF_CHECK(!ecf::test::scaffold::EcfPortLock::is_free(std::stoi(foreign.port())));
}

///
/// @brief Verifies that a server that stays alive without reporting that it listens is killed at the deadline, and its
///        port released.
///
ECF_TEST_CASE(test_permissions_harness_kills_a_server_that_does_not_report) {
    // An executable that accepts the options of the server, records its process id, and never reports; the deadline
    // leaves the shell time to record its process id on a loaded host
    auto bin          = ecf::test::scaffold::MakeDirectory{}.create();
    const auto silent = bin.path() / "silent_server";
    std::ofstream(silent) << "#!/bin/sh\necho $$ > \"$0.pid\"\nexec sleep 30\n";
    fs::permissions(silent, fs::perms::owner_all);

    std::string port;
    const auto started = std::chrono::steady_clock::now();
    try {
        PermissionsServer server(
            Credentials{"admin", "admin-secret"}, {}, "", std::chrono::seconds(5), std::nullopt, silent);
        ECF_FAIL("the harness accepted a server that did not report");
    }
    catch (const std::runtime_error& e) {
        const std::string message = e.what();
        ECF_CHECKM(message.find("did not report that it listens") != std::string::npos, message);
        port = port_named_by(message);
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECKM(elapsed < std::chrono::seconds(10),
               {"failed after ", std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), " s"});

    // The message names the port; the release of the port is not checked here, since another test can reserve
    // the port as soon as it is released
    ECF_REQUIRE(!port.empty());

    // The child was killed and reaped
    int pid = 0;
    std::ifstream(silent.string() + ".pid") >> pid;
    ECF_REQUIRE(pid > 0);
    ECF_CHECK(::kill(pid, 0) != 0);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
