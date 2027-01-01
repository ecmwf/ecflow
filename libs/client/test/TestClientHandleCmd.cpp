// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientHandleCmd)

///
/// @brief Verifies that registering suites gives the client handle 1, and that deleting all nodes resets it to 0, with
///        and without automatic synchronisation.
///
ECF_TEST_CASE(test_client_handle_cmd) {
    /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
    InvokeServer invokeServer("Client:: ...test_client_handle_cmd ", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(),
                 {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});
    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    theClient.set_auto_sync(true);

    std::vector<std::string> suites = {"s1", "s2"};
    defs_ptr defs                   = Defs::create();
    for (auto s : suites) {
        defs->add_suite(s);
    }

    ECF_REQUIREM(theClient.load(defs) == 0, {"load defs failed \n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.defs()->suites().size() == suites.size(), "load failed");

    ECF_REQUIREM(theClient.ch1_register(true, suites) == 0, {"ch1_register failed\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.defs()->suites().size() == suites.size(), "register group sync failed");
    ECF_REQUIREM(theClient.server_reply().client_handle() == 1, " ch1_register failed expected handle 1");

    ECF_REQUIREM(theClient.delete_all() == 0, {"delete_all failed\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.defs()->suites().size() == 0, "delete all failed");
    ECF_REQUIREM(theClient.server_reply().client_handle() == 0,
                 {"delete all failed expected handle 0 but found ", theClient.server_reply().client_handle()});

    // repeat test without auto_sync
    theClient.set_auto_sync(false);
    ECF_REQUIREM(theClient.load(defs) == 0, {"load defs failed \n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.sync_local() == 0, {"sync_local failed \n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.defs()->suites().size() == suites.size(), "load failed");

    ECF_REQUIREM(theClient.ch1_register(true, suites) == 0, {"ch1_register failed\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.sync_local() == 0, {"sync_local failed \n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.defs()->suites().size() == suites.size(), "register group sync failed");
    ECF_REQUIREM(theClient.server_reply().client_handle() == 1, " ch1_register failed expected handle 1");

    ECF_REQUIREM(theClient.delete_all() == 0, {"delete_all failed\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.sync_local() == 0, {"sync_local failed \n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.defs()->suites().size() == 0, "delete all failed");
    ECF_REQUIREM(theClient.server_reply().client_handle() == 0,
                 {"delete all failed expected handle 0 but found ", theClient.server_reply().client_handle()});

    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
