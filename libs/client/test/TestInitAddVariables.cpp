// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "TestHelper.hpp"
#include "ecflow/base/cts/task/CompleteCmd.hpp"
#include "ecflow/base/cts/task/InitCmd.hpp"
#include "ecflow/base/cts/user/BeginCmd.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using ecf::test::scaffold::TestLog;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_InitAddVariables)

///
/// @brief Verifies that --init adds the variables given to it to the task, making its trigger valid, and that
///        --complete removes those named.
///
ECF_TEST_CASE(test_init_add_variables) {
    TestLog test_log(
        "test_init_add_variables.log"); // will create log file, and destroy log and remove file at end of scope

    Defs defs;
    suite_ptr suite = defs.add_suite("test_init_add_variables");
    family_ptr f    = suite->add_family("f");
    task_ptr t1     = f->add_task("t1");
    t1->add_trigger(":name == 1 and :name2 == 2");
    {
        std::string errorMsg;
        ECF_CHECKM(defs.checkInvariants(errorMsg), errorMsg);
    }
    {
        std::string errorMsg, warningMsg;
        ECF_CHECKM(!defs.check(errorMsg, warningMsg), "Expected error since variable name and name2 are not defined");
    }

    ECF_CHECKM(suite->state() == NState::UNKNOWN, " Initial suite state should be NState::UNKNOWN");
    TestHelper::invokeRequest(&defs, Cmd_ptr(new BeginCmd("test_init_add_variables")));

    {
        // Test that init command with --add, will add variables
        std::vector<Variable> vec{Variable::new_variable("name", "1"), Variable::new_variable("name2", "2")};
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new InitCmd(t1->absNodePath(),
                                                      Submittable::DUMMY_JOBS_PASSWORD(),
                                                      Submittable::DUMMY_PROCESS_OR_REMOTE_ID(),
                                                      1,
                                                      vec)));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new CtsCmd(CtsCmd::FORCE_DEP_EVAL)), false);
        const Variable& v  = t1->findVariable("name");
        const Variable& v2 = t1->findVariable("name2");
        ECF_CHECKM(!v.empty(), "Expected --init to add variable");
        ECF_CHECKM(!v2.empty(), "Expected --init to add variable");

        std::string errorMsg, warningMsg;
        ECF_CHECKM(defs.check(errorMsg, warningMsg),
                   {"Expected check to pass since variable name and name2 are defined ", errorMsg});
    }

    {
        // Test that comeplete command with --remove, will delete variables
        std::vector<std::string> vec{"name", "name2"};
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new CompleteCmd(t1->absNodePath(),
                                                          Submittable::DUMMY_JOBS_PASSWORD(),
                                                          Submittable::DUMMY_PROCESS_OR_REMOTE_ID(),
                                                          1,
                                                          vec)));
        const Variable& v  = t1->findVariable("name");
        const Variable& v2 = t1->findVariable("name2");
        ECF_CHECKM(v.empty(), "Expected --complete to delete variable");
        ECF_CHECKM(v2.empty(), "Expected --complete to delete variable");
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
