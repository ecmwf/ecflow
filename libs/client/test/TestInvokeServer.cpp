// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "PortTaker.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
#include "ecflow/test/scaffold/LockWitness.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_InvokeServer)

///
/// @brief Verifies that a server whose port is served by another server is reported as not started, as soon as it
///        exits, and that the other server is neither stopped nor disturbed.
///
ECF_TEST_CASE(test_invoke_server_rejects_a_port_served_by_another_server) {
    if (!ClientEnvironment::hostSpecified().empty()) {
        // The test starts the servers itself
        std::cout << "Ignoring test when ECF_HOST specified..." << std::endl;
        return;
    }

    const std::string message = "Client:: ...test_invoke_server_rejects_a_port_served_by_another_server";
    InvokeServer first(message, ecf::AvailablePort{});
    const std::string port = first.port();
    ECF_REQUIREM(first.server_started(), {"Server failed to start on ", first.host(), ":", port});

    const auto started = std::chrono::steady_clock::now();
    {
        // The second server cannot bind the port, which the first one serves
        InvokeServer second("", port);
        ECF_CHECKM(!second.server_started(), {"a second server was taken as started on port ", port});
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECKM(elapsed < std::chrono::seconds(10),
               {"failed after ", std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), " s"});

    // The first server keeps its port lock and its log file, and still answers
    ECF_CHECKM(fs::exists(ecf::test::scaffold::LockFile::port_lock_path(port)),
               {"the lock of port ", port, " was removed"});
    // The second server writes to the log file of the port as it starts, and would create it again: the log file is
    // that of the first server when it holds the message the first server logged
    std::string log;
    ECF_CHECKM(ecf::File::open(first.ecf_log_file(), log) && log.find(message) != std::string::npos,
               {"the log file ", first.ecf_log_file(), " of the first server was removed"});
    ClientInvoker client(first.host(), port);
    client.set_throw_on_error(false);
    ECF_CHECKM(client.pingServer() == 0, client.errorMsg());
}

///
/// @brief Verifies that a server whose port is taken before it starts is started on another port, prepared as the first
///        one, and that the port taken is released.
///
ECF_TEST_CASE(test_invoke_server_moves_to_another_port_when_its_port_is_taken) {
    using namespace ecf::test::scaffold;

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "Ignoring test when ECF_HOST specified..." << std::endl;
        return;
    }

    ecf::test::PortTaker taker;
    std::vector<std::string> tried;
    // The lock file is recognised by its identity, since another test can reserve the port as soon as it is released
    std::optional<LockWitness> lock;
    const ecf::AvailablePort available([&](const std::string& port) {
        tried.push_back(port);
        if (tried.size() == 1) {
            lock.emplace(LockFile::port_lock_path(port));
            taker.take(port);
        }
    });

    InvokeServer server("Client:: ...test_invoke_server_moves_to_another_port_when_its_port_is_taken", available);
    ECF_REQUIREM(server.server_started(), {"Server failed to start on ", server.host(), ":", server.port()});
    // Another process can take the second port too
    ECF_REQUIRE_GE(tried.size(), 2u);
    ECF_CHECK_NE(tried.front(), tried.back());
    ECF_CHECK_EQUAL(server.port(), tried.back());
    ECF_CHECK(lock->removed());
    ECF_CHECKM(!fs::exists(ecf::Host{}.ecf_log_file(tried[0])), {"the log of port ", tried[0], " was left behind"});

    ClientInvoker client(server.host(), server.port());
    client.set_throw_on_error(false);
    ECF_CHECKM(client.pingServer() == 0, client.errorMsg());
}

///
/// @brief Verifies that the harness gives up, and releases the last port, when every port it tries is taken.
///
ECF_TEST_CASE(test_invoke_server_gives_up_when_every_port_is_taken) {
    using namespace ecf::test::scaffold;

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "Ignoring test when ECF_HOST specified..." << std::endl;
        return;
    }

    ecf::test::PortTaker taker;
    int tried = 0;
    std::optional<LockWitness> lock;
    const ecf::AvailablePort available([&](const std::string& port) {
        ++tried;
        lock.emplace(LockFile::port_lock_path(port));
        taker.take(port);
    });

    InvokeServer server("", available);
    ECF_CHECK(!server.server_started());
    ECF_CHECK_EQUAL(tried, ecf::AvailablePort::max_attempts);
    ECF_CHECKM(!fs::exists(server.ecf_log_file()), {"the log file ", server.ecf_log_file(), " was left behind"});
    ECF_REQUIRE(lock);
    ECF_CHECK(lock->removed());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
