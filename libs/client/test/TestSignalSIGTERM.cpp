// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_SignalSIGTERM)

///
/// @brief Waits until the server reports the sigterm flag, checking once per second, for up to nine seconds.
///
/// @param[in] theClient The client of the server to which the signal was sent
/// @throws ecf::test::Abort if the server cannot be queried, or does not report the flag in time.
///
static void wait_for_sigterm_in_server(ClientInvoker& theClient) {
    int count = 0;
    while (true) {
        count++;
        sleep(1);
        ECF_REQUIREM(theClient.sync_local() == 0, {"Sync local failed\n", theClient.errorMsg()});
        if (theClient.defs()->get_flag().is_set(ecf::Flag::ECF_SIGTERM)) {
            // cout << "break after " << count << "s\n";
            break;
        }
        ECF_REQUIREM(count < 9, "Server never received SIGTERM after 9 seconds");
    }
}

// ************************************************************************************
// Note: If you make edits to node tree, they will have no effect until the server is rebuilt
//
// This test will send a signal SIGTERM, i.e (via kill -15 pid) and check to ensure
// that a check point file is saved.
// ************************************************************************************

///
/// @brief Verifies that a server receiving SIGTERM sets the sigterm flag and saves a checkpoint file, and that a second
///        SIGTERM also creates the backup checkpoint file.
///
ECF_TEST_CASE(test_signal_SIGTERM) {
    // This will remove check pt and backup file before server start, to avoid the server from loading previous test
    // data
    InvokeServer invokeServer("Client:: ...test_signal_SIGTERM", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(),
                 {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    ECF_REQUIREM(theClient.restartServer() == 0,
                 {CtsApi::restartServer(),
                  " should return 0 server not started, or connection refused\n",
                  theClient.errorMsg()});

    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");
    ECF_REQUIREM(theClient.loadDefs(path) == 0, {"load defs failed \n", theClient.errorMsg()});

    // Get the definition
    ECF_REQUIREM(theClient.sync_local() == 0, {"Sync local failed\n", theClient.errorMsg()});

    // Get the process id of the server
    const std::string& ecf_pid = theClient.defs()->server_state().find_variable("ECF_PID");
    ECF_REQUIREM(!ecf_pid.empty(), "ECF_PID not set in the server");

    // Send a SIGTERM to the server and ensure that a check point file is created
    std::string sigterm = "kill -15 " + ecf_pid;
    system(sigterm.c_str());
    wait_for_sigterm_in_server(theClient);

    // Clear sigterm flag
    ECF_REQUIREM(theClient.alter("/", "clear_flag", "sigterm") == 0,
                 {"--alter should return 0\n", theClient.errorMsg()});

    // We expect a check point file to be save to disk, but *no* backup
    ECF_REQUIREM(fs::exists(invokeServer.ecf_checkpt_file()),
                 {CtsApi::checkPtDefs(), " failed file(", invokeServer.ecf_checkpt_file(), ") not saved"});
    ECF_REQUIREM(fs::file_size(invokeServer.ecf_checkpt_file()) != 0,
                 {"Expected check point file(", invokeServer.ecf_checkpt_file(), "), to have file size > 0"});
    if (ClientEnvironment::hostSpecified().empty()) {
        // This check only valid if server was invoked locally. Ignore for remote servers
        ECF_REQUIREM(!fs::exists(invokeServer.ecf_backup_checkpt_file()),
                     {"Backup check point file(",
                      invokeServer.ecf_backup_checkpt_file(),
                      ")should not exist,for very first time."});
    }

    // Send a SIGTERM again. This time we expect the backup check point file to be created.
    system(sigterm.c_str());
    wait_for_sigterm_in_server(theClient);

    ECF_REQUIREM(fs::exists(invokeServer.ecf_checkpt_file()),
                 {CtsApi::checkPtDefs(), " failed No check pt file(", invokeServer.ecf_checkpt_file(), ") saved"});
    ECF_REQUIREM(fs::file_size(invokeServer.ecf_checkpt_file()) != 0,
                 {"Expected check point file(", invokeServer.ecf_checkpt_file(), ") to have file size > 0  "});
    ECF_REQUIREM(fs::exists(invokeServer.ecf_backup_checkpt_file()),
                 {"Expected backup check point file(", invokeServer.ecf_backup_checkpt_file(), ") to be created"});
    ECF_REQUIREM(
        fs::file_size(invokeServer.ecf_backup_checkpt_file()) != 0,
        {"Expected backup check point file(", invokeServer.ecf_backup_checkpt_file(), "), to have file size > 0"});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
