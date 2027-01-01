// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientTimeout)

// ************************************************************************************
// Note : If you make edits to node tree, they will have no effect until the server is rebuilt /
// ************************************************************************************

// This test will check the timeoout feature of the Client
//
// The timeout feature allows the client to fail gracefully in the case where the server has died/crashed.
// After timeout, the socket is closed allowing the server to be restarted without getting the `address in use` error.
//

///
/// @brief Verifies that loading a very large definition fails with a connect timeout of zero, and succeeds with one
///        below 30 seconds; disabled, as no overall timeout can be set.
///
ECF_TEST_CASE(test_client_timeout, *ecf::test::disabled()) {
    //
    // Important: This test is disabled because ClientInvoker does not actually allow to set an overall timeout
    //            Until this functionality is available, this test cannot be effectively implemented
    //

    // The following removes check pt and backup file before server start,
    // to avoid the server from loading previous test data
    InvokeServer invokeServer("Client:: ...test_client_timeout", AvailablePort{});

    // The timeout is configured to vary according to the client request
    // however we can override for testing.
    // Here we set a timeout for 1 second, then attempt to load a very large definition into the server.
    // Note: the timeout of 1 second means we have 1 second for each communication, hence:
    //    connect        : 1 second
    //    send request   : 1 second
    //    receive reply  : 1 second
    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    theClient.set_connect_timeout(std::chrono::seconds{0});

    std::string path = File::test_data("libs/node/test/parser/data/single_defs/mega.def", "parser");
    ECF_REQUIRE_THROW(theClient.loadDefs(path),
                      std::runtime_error); // Expect load defs to fail with a timeout of 1 second

    /// Now see what timeout value we succeed with
    bool loaded_defs = false;
    for (int i = 2; i < 30; ++i) {
        theClient.set_connect_timeout(std::chrono::seconds{i});
        try {
            std::cout << "Trying with timeout of " << i << " seconds\n";
            theClient.loadDefs(path);
            std::cout << "   loaded mega defs with a timeout of " << i << " seconds\n";
            loaded_defs = true;
            break;
        }
        catch (...) {
        }
    }
    ECF_REQUIREM(loaded_defs, "Expected load of defs to succeed\n");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
