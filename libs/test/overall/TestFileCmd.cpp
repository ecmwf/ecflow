// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ServerTestHarness.hpp"
#include "TestFixture.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/base/cts/user/CFileCmd.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

///
/// \note This is used to INVOKE a SINGLE test. Easier for debugging
///

ECF_TEST_SUITE(S_Test)

ECF_TEST_SUITE(T_FileCmd)

///
/// @brief Verifies that the file command returns every file of a task except the kill and stat outputs never produced,
///        and only the manual of a suite or family.
///
ECF_TEST_CASE(test_file_cmd) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // Create the defs file corresponding to the text below
    // ECF_HOME variable is automatically added by the test harness.
    // ECF_INCLUDE variable is automatically added by the test harness.
    // SLEEPTIME variable is automatically added by the test harness.
    // ECF_CLIENT_EXE_PATH variable is automatically added by the test harness.
    //                     This is substituted in sms includes
    //                     Allows test to run without requiring installation

    // # Note: we have to use relative paths, since these tests are relocate-able
    // suite test_file_cmd
    //  edit SLEEPTIME 1
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  family family
    //     task t1
    //     task t2
    //   endfamily
    // endsuite

    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_file_cmd");
        suite->addVerify(VerifyAttr(NState::COMPLETE, 1));
        family_ptr fam = suite->add_family("family");
        int taskSize   = 2; // on linux 1024 tasks take ~4 seconds for job submission
        for (int i = 0; i < taskSize; i++) {
            task_ptr task = fam->add_task("t" + ecf::convert_to<std::string>(i));
            task->addVerify(VerifyAttr(NState::COMPLETE, 1));
        }
    }

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files AND will generate man files for node containers
    ServerTestHarness serverTestHarness;
    serverTestHarness.generateManFileForNodeContainers();
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_file_cmd.def"));

    // Now invoke the file command to extract <ecffile,job file,job output, manual >
    // If the requests succeeded the client needs to create a temporary file, and populate it with
    // the contents of the string returned from the server
    TestFixture::client().set_throw_on_error(false);

    auto nodes = ecf::get_all_nodes(theDefs);

    for (auto node : nodes) {

        std::string nodePath                       = node->absNodePath();
        std::vector<CFileCmd::File_t> fileTypesVec = CFileCmd::fileTypesVec();
        for (size_t i = 0; i < fileTypesVec.size(); i++) {

            std::string file_type            = CFileCmd::toString(fileTypesVec[i]);
            std::vector<std::string> theArgs = CtsApi::file(nodePath, file_type, "10000");
            std::string args;
            for (size_t x = 0; x < theArgs.size(); x++) {
                args += theArgs[x];
                args += " ";
            }

            int theResult = TestFixture::client().file(nodePath, file_type, "10000");
            //         cout << "nodePath = " << nodePath << " fileType = " << file_type << " args passed = " << args <<
            //         " pass = " << theResult << "\n";

            /// Expect KILL and STAT file types to fail, i.e since we have not called those commands
            if (fileTypesVec[i] == CFileCmd::KILL || fileTypesVec[i] == CFileCmd::STAT) {
                ECF_CHECKM(theResult == 1, {args, " Expected ", CFileCmd::toString(fileTypesVec[i]), " to fail"});
                continue;
            }

            if (node->isSubmittable() || fileTypesVec[i] == CFileCmd::MANUAL) {
                // For suite and families only manual is valid
                ECF_CHECKM(theResult == 0,
                           {args, " failed for Node should return 0.\n", TestFixture::client().errorMsg()});
                ECF_CHECKM(!TestFixture::client().get_string().empty(), {" file contents empty for  ", args});
            }
            else {
                // Should fail
                ECF_CHECKM(theResult != 0,
                           {args,
                            " Expected failure for node ",
                            node->debugNodePath(),
                            " with file= ",
                            CFileCmd::toString(fileTypesVec[i])});
                if (theResult == 0) {
                    std::cout << "Found file contents:''\n";
                    std::cout << TestFixture::client().get_string();
                    std::cout << "''\n";
                }
            }
        }
    }

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
