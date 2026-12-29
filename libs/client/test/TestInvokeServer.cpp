// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <iostream>
#include <string>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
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

    const std::string port    = ecf::SCPort::next();
    const std::string message = "Client:: ...test_invoke_server_rejects_a_port_served_by_another_server";
    InvokeServer first(message, port);
    ECF_REQUIRE_MESSAGE(first.server_started(), "Server failed to start on " << first.host() << ":" << port);

    const auto started = std::chrono::steady_clock::now();
    {
        // The second server cannot bind the port, which the first one serves
        InvokeServer second("", port);
        ECF_CHECK_MESSAGE(!second.server_started(), "a second server was taken as started on port " << port);
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECK_MESSAGE(elapsed < std::chrono::seconds(10),
                      "failed after " << std::chrono::duration_cast<std::chrono::seconds>(elapsed).count() << " s");

    // The first server keeps its port lock and its log file, and still answers
    ECF_CHECK_MESSAGE(fs::exists(ecf::test::scaffold::LockFile::port_lock_path(port)),
                      "the lock of port " << port << " was removed");
    // The second server writes to the log file of the port as it starts, and would create it again: the log file is
    // that of the first server when it holds the message the first server logged
    std::string log;
    ECF_CHECK_MESSAGE(ecf::File::open(first.ecf_log_file(), log) && log.find(message) != std::string::npos,
                      "the log file " << first.ecf_log_file() << " of the first server was removed");
    ClientInvoker client(first.host(), port);
    client.set_throw_on_error(false);
    ECF_CHECK_MESSAGE(client.pingServer() == 0, client.errorMsg());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
