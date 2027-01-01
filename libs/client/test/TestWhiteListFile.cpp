// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/WhiteListFile.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_WhiteListFile)

// ************************************************************************************
// Note: If you make edits to node tree, they will have no effect until the server is rebuilt
//
// Note: To test HPUX->Linux, invoke serve on (Linux/HPUX) and the client cmds on other system
//       On the client side set ECF_HOST to machine name. To allow further testing if ECF_HOST
//       is specified then *do not* shutdown the server
// ************************************************************************************

///
/// @brief Verifies that reloading the white list fails while the file is missing, and that a user listed with write
///        access can then run both read and write commands.
///
ECF_TEST_CASE(test_loading_of_white_list_file) {
    Host the_host;
    std::string host = ClientEnvironment::hostSpecified();

    // make sure NO whitelist file is present before the server is started.
    // This allows any user to send requests to the server
    // Only done locally, as white list file on remote machine may not be accessible
    const AvailablePort available([&](const std::string& tried) { fs::remove(the_host.ecf_lists_file(tried)); });

    // This will remove check pt and backup file before server start, to avoid the server from loading previous test
    // data
    InvokeServer invokeServer("Client:: ...test_loading_of_white_list_file", available);
    const std::string port = invokeServer.port();
    ECF_REQUIREM(invokeServer.server_started(),
                 {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    ECF_REQUIREM(theClient.delete_all() == 0,
                 {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.shutdownServer() == 0,
                 {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
    ECF_REQUIREM(theClient.restartServer() == 0, {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});

    // OK now test white list file functionality, but only if server was invoked locally
    if (host.empty()) {

        // The white list file should not exist, hence reload white list SHOULD fail.
        // i.e because we deleted it earlier
        ECF_REQUIRE_THROW(theClient.reloadwsfile(), std::runtime_error);

        // Create a valid white list file; For the FIRST time:
        // **** IMPORTANT: if we had reloaded a white list file where the user has read access
        // **************: _FIRST_ it will not be possible reload white file with write access, afterwards
        // **************: since subsequent RELOAD command itself will require write access
        std::string errorMsg;
        ECF_REQUIREM(WhiteListFile::createWithWriteAccess(the_host.ecf_lists_file(port), errorMsg), errorMsg);

        //  Reload should pass, as its the _first_ time
        ECF_REQUIREM(theClient.reloadwsfile() == 0,
                     {CtsApi::reloadwsfile(), " should return 0\n", theClient.errorMsg()});

        // Invoking a client request that requires write access, should pass
        ECF_CHECKM(theClient.shutdownServer() == 0, {"should return 0\n", theClient.errorMsg()});

        // Invoking a client request that requires read access, should also pass
        ECF_CHECKM(theClient.getDefs() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.sync_local() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.news_local() == 0, {"should return 0\n", theClient.errorMsg()});

        // Remove the white list file. Comment out for debug
        fs::remove(the_host.ecf_lists_file(port));
    }
}

///
/// @brief Verifies that the user running the server keeps read and write access when the reloaded white list grants
///        none, and also when the white list is empty.
///
ECF_TEST_CASE(test_server_has_write_access_in_non_empty_whitelist) {
    Host the_host;
    std::string host = ClientEnvironment::hostSpecified();
    if (host.empty()) {
        // OK now test white list file functionality, but only if server was invoked locally

        // make sure NO whitelist file is present before the server is started.
        // This allows any user to send requests to the server
        // Only do this locally, as white list file on remote machine may not be accessible
        const AvailablePort available([&](const std::string& tried) { fs::remove(the_host.ecf_lists_file(tried)); });

        // This will remove check pt and backup file before server start, to avoid the server from loading previous test
        // data
        InvokeServer invokeServer("Client:: ...test_server_has_write_access_in_non_empty_whitelist", available);
        const std::string port = invokeServer.port();
        ECF_REQUIREM(invokeServer.server_started(),
                     {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});

        ClientInvoker theClient(invokeServer.host(), invokeServer.port());
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.shutdownServer() == 0,
                     {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});

        // The white list file should not exist, hence reload white list SHOULD fail.
        // i.e because we deleted it earlier
        ECF_REQUIRE_THROW(theClient.reloadwsfile(), std::runtime_error);

        // Create a valid white list file where the server HAS NO write access.
        std::string errorMsg;
        ECF_REQUIREM(WhiteListFile::createWithNoAccess(the_host.ecf_lists_file(port), errorMsg), errorMsg);

        // Reload whitelist. The server will adapt white list so the server user always has write access
        ECF_REQUIREM(theClient.reloadwsfile() == 0,
                     {CtsApi::reloadwsfile(), " should return 0\n", theClient.errorMsg()});

        // Invoking a client request that requires write access, should still pass
        ECF_CHECKM(theClient.shutdownServer() == 0, {"should return 0\n", theClient.errorMsg()});

        // Invoking a client request that requires read access, should also pass
        ECF_CHECKM(theClient.getDefs() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.sync_local() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.news_local() == 0, {"should return 0\n", theClient.errorMsg()});

        // ###############################################################################################################
        // Remove the white list file. Comment out for debug
        fs::remove(the_host.ecf_lists_file(port));

        // Reload with empty white list. All users should have read/write access
        ECF_REQUIREM(WhiteListFile::createEmpty(the_host.ecf_lists_file(port), errorMsg), errorMsg);
        ECF_REQUIREM(theClient.reloadwsfile() == 0,
                     {CtsApi::reloadwsfile(), " should return 0\n", theClient.errorMsg()});

        // Invoking a client request that requires write access, should still pass
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});

        // Invoking a client request that requires read access, should also pass
        ECF_CHECKM(theClient.getDefs() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.sync_local() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.news_local() == 0, {"should return 0\n", theClient.errorMsg()});

        // Remove the white list file. Comment out for debug
        fs::remove(the_host.ecf_lists_file(port));
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
