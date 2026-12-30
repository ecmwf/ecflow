// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "TestHelper.hpp"
#include "ecflow/base/cts/task/AbortCmd.hpp"
#include "ecflow/base/cts/user/BeginCmd.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using ecf::test::scaffold::TestLog;

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_Cmd)

///
/// @brief Verifies that beginning a suite activates its tasks, and that an aborted task is resubmitted until ECF_TRIES
///        is reached, and then stays aborted.
///
ECF_TEST_CASE(test_simple_cmd) {
    TestLog test_log("test_simple_cmd.log"); // will create log file, and destroy log and remove file at end of scope

    // Create the defs file. Note that the default ECF_TRIES = 3
    //   suite suite
    //     family f
    //       task t1
    //       task t2
    //     endfamily
    //   endsuite
    Defs defs;
    std::string suite_f_t1 = "suite/f/t1";
    std::string suitename  = "suite";
    family_ptr f           = Family::create("f");
    task_ptr t1            = Task::create("t1");
    task_ptr t2            = Task::create("t2");
    suite_ptr s            = Suite::create(suitename);
    {
        f->addTask(t1);
        f->addTask(t2);
        s->addFamily(f);
        defs.addSuite(s);
    }

    // ***********************************************************************
    // Create a request to begin suite
    // make sure chosen suite can begin to resolve dependencies.
    // beginning the suite will:
    //     1/ set all children to the QUEUED state
    //     2/ Begin job submission, and hence changes state to ACTIVE for submitted jobs
    {
        TestHelper::invokeRequest(&defs, Cmd_ptr(new BeginCmd(suitename, false)));
        ECF_CHECKM(s->state() == NState::ACTIVE,
                   {"expected state NState::ACTIVE, but found to be ", NState::toString(s->state())});
        ECF_CHECKM(f->state() == NState::ACTIVE,
                   {"expected state NState::ACTIVE, but found to be ", NState::toString(f->state())});
        ECF_CHECKM(t1->state() == NState::ACTIVE,
                   {"expected state NState::ACTIVE, but found to be ", NState::toString(t1->state())});
        ECF_CHECKM(t2->state() == NState::ACTIVE,
                   {"expected state NState::ACTIVE, but found to be ", NState::toString(t2->state())});
    }

    // ***********************************************************************
    // Create a request to abort  Node: suite1/f/t1, Since the default ECF_TRIES is > 0, the aborted tasks
    // should be re-submitted, until the task try number > ECF_TRIES
    {
        std::string varValue;
        if (t1->findParentUserVariableValue(ecf::environment::ECF_TRIES, varValue)) {
            auto ecf_tries = ecf::convert_to<int>(varValue);
            while (true) {
                TestHelper::invokeRequest(
                    &defs,
                    Cmd_ptr(new AbortCmd(
                        suite_f_t1, Submittable::DUMMY_JOBS_PASSWORD(), Submittable::DUMMY_PROCESS_OR_REMOTE_ID(), 1)));
                TestHelper::invokeRequest(&defs, Cmd_ptr(new CtsCmd(CtsCmd::FORCE_DEP_EVAL)));
                ECF_CHECKM(t1->state() == NState::ACTIVE,
                           {"expected state NState::ACTIVE, but found to be ", NState::toString(t1->state())});
                ECF_CHECKM(f->state() == NState::ACTIVE,
                           {"expected state NState::ACTIVE, but found to be ", NState::toString(f->state())});
                ECF_CHECKM(s->state() == NState::ACTIVE,
                           {"expected state NState::ACTIVE, but found to be ", NState::toString(s->state())});
                // std::cout << "tryNo = " << t1->try_no() << " ECF_TRIES = " <<  ecf_tries << "\n";
                if (t1->try_no() == ecf_tries) {
                    break;
                }
            }

            /// Since we have exceeded the try number, abort should mean abort
            TestHelper::invokeRequest(
                &defs,
                Cmd_ptr(new AbortCmd(
                    suite_f_t1, Submittable::DUMMY_JOBS_PASSWORD(), Submittable::DUMMY_PROCESS_OR_REMOTE_ID(), 1)));
            TestHelper::invokeRequest(&defs, Cmd_ptr(new CtsCmd(CtsCmd::FORCE_DEP_EVAL)), false);
            ECF_CHECKM(t1->state() == NState::ABORTED,
                       {"expected state NState::ABORTED, but found to be ", NState::toString(t1->state())});
            ECF_CHECKM(f->state() == NState::ABORTED,
                       {"expected state NState::ABORTED, but found to be ", NState::toString(f->state())});
            ECF_CHECKM(s->state() == NState::ABORTED,
                       {"expected state NState::ABORTED, but found to be ", NState::toString(s->state())});
        }
    }

    {
        std::string errorMsg;
        ECF_CHECKM(defs.checkInvariants(errorMsg), errorMsg);
    }

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
