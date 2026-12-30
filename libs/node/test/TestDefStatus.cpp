// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_DefsStatus)

///
/// @brief Verifies that begin and requeue complete the suite or families with a complete default status and all nodes
///        below them, while a suspended default status on the suite leaves all nodes queued.
///
ECF_TEST_CASE(test_defstatus) {
    // Create a defs file corresponding to:
    // suite suite1
    //	family f1
    //   	task t1
    //   	task t2
    //	family f2
    //   	task t1
    //   	task t2
    Defs theDefs;
    suite_ptr suite = theDefs.add_suite("suite1");
    family_ptr f1   = suite->add_family("f1");
    task_ptr t1     = f1->add_task("t1");
    task_ptr t2     = f1->add_task("t2");

    family_ptr f2  = suite->add_family("f2");
    task_ptr f2_t1 = f2->add_task("t1");
    task_ptr f2_t2 = f2->add_task("t2");

    // Get all nodes and tasks for ease of test
    auto nodes = ecf::get_all_nodes(theDefs);
    auto tasks = ecf::get_all_tasks(theDefs);

    ECF_CHECKM(!suite->begun(), "Expected suite not to be begun ");

    /// It should be noted that once a suite has begun, it stays begun, however for test purposes we had
    /// added ability to reset the begin state.

    /// Test 1: with no defstatus. All nodes should be set to NState::QUEUED
    theDefs.beginAll();
    ECF_CHECKM(suite->begun(), "Expected suite to be begun ");
    for (auto n : nodes) {
        ECF_CHECKM(n->state() == NState::QUEUED, {"Expected queued but found ", NState::toString(n->state())});
    }

    theDefs.requeue();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::QUEUED, {"Expected queued but found ", NState::toString(node->state())});
    }

    /// Test 2: with defstatus on suite. With complete the status should have been propagated down
    suite->addDefStatus(DState::COMPLETE);
    theDefs.reset_begin(); // for test purposes only
    ECF_CHECKM(!suite->begun(), "Expected suite not to be begun ");

    theDefs.beginAll();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::COMPLETE,
                   {"Expected complete but found ", NState::toString(node->state())});
    }

    theDefs.requeue();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::COMPLETE,
                   {"Expected complete but found ", NState::toString(node->state())});
    }

    /// Test 3: defstatus of family f1 and f2. The parent node(suite) should reflect status of children
    /// Also setting defstatus complete on a family should have propagated it downwards to tasks
    suite->addDefStatus(DState::default_state()); // reset defstatus
    f1->addDefStatus(DState::COMPLETE);
    f2->addDefStatus(DState::COMPLETE);
    theDefs.reset_begin(); // for test purposes only
    theDefs.beginAll();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::COMPLETE,
                   {"Expected complete but found ", NState::toString(node->state())});
    }

    theDefs.requeue();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::COMPLETE,
                   {"Expected complete but found ", NState::toString(node->state())});
    }

    // Suspend is really a user interaction the real state suould be queued
    f1->addDefStatus(DState::default_state()); // reset defstatus
    f2->addDefStatus(DState::default_state()); // reset defstatus
    suite->addDefStatus(DState::SUSPENDED);    // reset defstatus
    theDefs.reset_begin();                     // for test purposes only
    theDefs.beginAll();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::QUEUED, {"Expected queued but found ", NState::toString(node->state())});
    }

    theDefs.requeue();
    for (auto node : nodes) {
        ECF_CHECKM(node->state() == NState::QUEUED, {"Expected queued but found ", NState::toString(node->state())});
    }
}

///
/// @brief Verifies that tasks with a suspended default status are queued, and are shown as suspended, after both begin
///        and requeue.
///
ECF_TEST_CASE(test_ECFLOW_139) {
    // Create a defs file corresponding to:
    // suite suite1
    // family f1
    //    task t1; defstatus suspended
    //    task t2; defstatus suspended
    // family f2
    //    task t1; defstatus suspended
    //    task t2; defstatus suspended
    Defs theDefs;
    suite_ptr suite = theDefs.add_suite("suite1");
    family_ptr f1   = suite->add_family("f1");
    task_ptr t1     = f1->add_task("t1");
    task_ptr t2     = f1->add_task("t2");
    t1->addDefStatus(DState::SUSPENDED);
    t2->addDefStatus(DState::SUSPENDED);

    family_ptr f2  = suite->add_family("f2");
    task_ptr f2_t1 = f2->add_task("t1");
    task_ptr f2_t2 = f2->add_task("t2");
    f2_t1->addDefStatus(DState::SUSPENDED);
    f2_t2->addDefStatus(DState::SUSPENDED);

    // Get all nodes and tasks for ease of test
    auto tasks = ecf::get_all_tasks(theDefs);

    /// It should be noted that once a suite has begun, it stays begun, however for test purposes we had
    /// added ability to reset the begin state.

    /// Test 1: Check NODE state All nodes should be set to NState::QUEUED
    theDefs.beginAll();
    for (auto task : tasks) {
        ECF_CHECKM(task->state() == NState::QUEUED, {"Expected queued but found ", NState::toString(task->state())});
    }

    /// Check: DSTATE
    for (auto n : tasks) {
        ECF_CHECKM(n->dstate() == DState::SUSPENDED, {"Expected suspended but found ", DState::toString(n->dstate())});
    }

    theDefs.requeue();
    for (auto task : tasks) {
        ECF_CHECKM(task->state() == NState::QUEUED, {"Expected queued but found ", NState::toString(task->state())});
    }
    for (auto task : tasks) {
        ECF_CHECKM(task->dstate() == DState::SUSPENDED,
                   {"Expected suspended but found ", DState::toString(task->dstate())});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
