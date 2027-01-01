// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "TestHelper.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/client/Rtt.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

/**
 * Make available program's arguments to all tests, recieving
 * this fixture.
 */
struct ArgsFixture
{
    ArgsFixture()
        : argc(ecf::test::program().argc),
          argv(ecf::test::program().argv.data()) {}
    int argc;
    char** argv;
};

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_Migration)

// ************************************************************************************
// Note: If you make edits to node tree, they will have no effect until the server is rebuilt
// ************************************************************************************

void do_test_migration(ClientInvoker& theClient,
                       const std::string& host,
                       const std::string& port,
                       const std::string& directory,
                       int& error_cnt) {
    auto full_path = fs::absolute(directory);

    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));

    // std::cout << "\nIn directory: " << full_path.directory_string() << "\n\n";
    fs::directory_iterator end_iter;
    for (fs::directory_iterator dir_itr(full_path); dir_itr != end_iter; ++dir_itr) {
        try {
            fs::path relPath(directory + "/" + dir_itr->path().filename().string());

            // recurse down directories
            if (is_directory(dir_itr->status())) {
                do_test_migration(theClient, host, port, relPath.string(), error_cnt);
                continue;
            }

            std::cout << relPath.string() << "  : file size " << fs::file_size(relPath) << "\n\n";
            if (fs::file_size(relPath) > 0) {
                try {
                    theClient.loadDefs(relPath.string());
                    theClient.delete_all(true);
                }
                catch (std::exception& e) {
                    error_cnt++;
                    ECF_CHECKM(false, {theClient.errorMsg(), " : ", e.what()});
                }
            }
        }
        catch (const std::exception& ex) {
            std::cout << dir_itr->path().filename() << " " << ex.what() << std::endl;
        }
    }
}

///
/// @brief Verifies that a server loads every non-empty definition file of the directory given as program argument; does
///        nothing without that directory.
///
ECF_TEST_CASE_WITH(test_migration, ArgsFixture) {
    if (argc != 2) {
        std::cout << "Ignoring test! Since test directory is not provided\n";
    }
    else if (!fs::exists(argv[1])) {
        std::cout << "Ignoring test! Since provided test directory does not exist\n";
    }
    else {
        /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
        InvokeServer invokeServer("Client:: ...test_migration:", AvailablePort{});
        ECF_REQUIREM(
            invokeServer.server_started(),
            {"Migration test failed server failed to start on: ", invokeServer.host(), ":", invokeServer.port()});

        ClientInvoker theClient(invokeServer.host(), invokeServer.port());
        int error_cnt = 0;
        do_test_migration(theClient, invokeServer.host(), invokeServer.port(), argv[1], error_cnt);
        ECF_REQUIREM(error_cnt == 0, {"Migration test failed ", error_cnt, " times "});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
