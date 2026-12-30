// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_NodeState)

///
/// @brief Verifies that the computed state of a family is the most significant state of its tasks, with aborted above
///        active, and complete when a single task completes among unknown ones.
///
ECF_TEST_CASE(test_state_hierarchy) {
    // Create a defs file corresponding to:
    // suite s1
    // family f1
    //    task t1
    //    task t2
    //    task t3
    //    task t4
    //    task t5
    //  endfamily
    // endsuite
    Defs theDefs;
    suite_ptr s1  = theDefs.add_suite("suite1");
    family_ptr f1 = s1->add_family("family");
    task_ptr t1   = f1->add_task("t1");
    task_ptr t2   = f1->add_task("t2");
    task_ptr t3   = f1->add_task("t3");
    task_ptr t4   = f1->add_task("t4");

    NState::State result = s1->computedState(Node::IMMEDIATE_CHILDREN);
    ECF_REQUIREM(result == NState::UNKNOWN,
                 {"Expected NState::UNKNOWN for suite but found ", NState::toString(result)});

    result = f1->computedState(Node::IMMEDIATE_CHILDREN);
    ECF_REQUIREM(result == NState::UNKNOWN,
                 {"Expected NState::UNKNOWN for family but found ", NState::toString(result)});

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::QUEUED,
                     {"Expected NState::QUEUED for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t1->set_state(NState::ABORTED);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::ABORTED,
                     {"Expected NState::ABORTED for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t2->set_state(NState::SUBMITTED);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::SUBMITTED,
                     {"Expected NState::SUBMITTED for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t3->set_state(NState::ACTIVE);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::ACTIVE,
                     {"Expected NState::ACTIVE for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t3->set_state(NState::ACTIVE);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::ACTIVE,
                     {"Expected NState::ACTIVE for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t1->set_state(NState::COMPLETE);
        t2->set_state(NState::COMPLETE);
        t3->set_state(NState::COMPLETE);
        t4->set_state(NState::COMPLETE);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::COMPLETE,
                     {"Expected NState::COMPLETE for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t1->set_state(NState::COMPLETE);
        t2->set_state(NState::ACTIVE);
        t3->set_state(NState::ACTIVE);
        t4->set_state(NState::QUEUED);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::ACTIVE,
                     {"Expected NState::ACTIVE for family but found ", NState::toString(result)});
    }

    {
        f1->setStateOnlyHierarchically(NState::QUEUED);
        t1->set_state(NState::COMPLETE);
        t2->set_state(NState::ACTIVE);
        t3->set_state(NState::ABORTED);
        t4->set_state(NState::QUEUED);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::ABORTED,
                     {"Expected NState::ABORTED for family but found ", NState::toString(result)});
    }

    { // ECFLOW-347
        f1->setStateOnlyHierarchically(NState::UNKNOWN);
        t1->set_state(NState::COMPLETE);
        result = f1->computedState(Node::IMMEDIATE_CHILDREN);
        ECF_REQUIREM(result == NState::COMPLETE,
                     {"Expected NState::COMPLETE for family but found ", NState::toString(result)});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
