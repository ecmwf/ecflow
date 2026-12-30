// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <fstream>
#include <iostream>

#include "ServerTestHarness.hpp"
#include "TestFixture.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Test)

ECF_TEST_SUITE(T_InitAddVariable)

// In the test case we will dynamically create all the test data.
// The data is created dynamically so that we can stress test the server
// This test does not have any time dependencies in the def file.

///
/// @brief Verifies that variables added by --init are usable in the trigger of another task while the job is active,
///        and are removed by --complete.
///
ECF_TEST_CASE(test_init_add_variable) {
    // Added since in 5.2.0 (only 5.2.0 server supports this behaviour)
    if (ecf::environment::has("ECF_DISABLE_TEST_FOR_OLD_SERVERS")) {
        std::cout << "\n    Disable test_init_add_variable for old server , re-enable when 5.2.0 is minimum version\n";
        return;
    }

    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_server_job_submission
    //   edit SLEEPTIME 1
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   edit INIT_ADD_VARIABLES --add "NAME1=1" "NAME2=2"
    //   edit COMPLETE_DEL_VARIABLES --remove NAME1 NAME2
    //   family family
    //     task t1     # cannot place trigger on t1, otherwise we have dead lock. Variables added at ACTIVE, but trigger
    //     expression resolved at QUEUE time task t2
    //       trigger t1:NAME1 == 1 and t1:NAME2 == 2
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_init_add_variable");
        suite->add_variable("INIT_ADD_VARIABLES", "--add NAME1=1 NAME2=2");
        suite->add_variable("COMPLETE_DEL_VARIABLES", "--remove NAME1 NAME2");
        family_ptr fam = suite->add_family("family");
        fam->addVerify(VerifyAttr(NState::COMPLETE, 1));
        task_ptr t1 = fam->add_task("t1");
        t1->addVerify(VerifyAttr(NState::COMPLETE, 1));
        t1->add_variable("SLEEPTIME", ecf::convert_to<std::string>(TestFixture::job_submission_interval()));

        task_ptr t2 = fam->add_task("t2");
        t2->add_trigger("t1 == active and ./t1:NAME1 == 1 and ./t1:NAME2 == 2");
        t2->addVerify(VerifyAttr(NState::COMPLETE, 1));

        theDefs.auto_add_externs(); // since NAME1 and NAME2 not defined
    }
    // cout << theDefs;

    // The test harness will create corresponding directory structure and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_init_add_variable.def"));

    TestFixture::client().sync_local();
    ECF_CHECKM(TestFixture::client().defs(), "Expected defs");

    {
        node_ptr t1 = TestFixture::client().defs()->findAbsNode("/test_init_add_variable/family/t1");
        ECF_CHECKM(t1, "Expected task to be found");
        const Variable& v1 = t1->findVariable("NAME1");
        const Variable& v2 = t1->findVariable("NAME2");
        ECF_CHECKM(v1.empty() && v2.empty(), "Expected not to find variables NAME1 and NAME2");
    }
    {
        node_ptr t2 = TestFixture::client().defs()->findAbsNode("/test_init_add_variable/family/t2");
        ECF_CHECKM(t2, "Expected task to be found");
        const Variable& v1 = t2->findVariable("NAME1");
        const Variable& v2 = t2->findVariable("NAME2");
        ECF_CHECKM(v1.empty() && v2.empty(), "Expected not to find variables NAME1 and NAME2");
    }

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
