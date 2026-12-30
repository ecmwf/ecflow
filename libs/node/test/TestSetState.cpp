// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_SetState)

static void set_state(node_ptr n, NState::State set, NState::State expected) {
    n->set_state(set);
    ECF_REQUIREM(n->state() == expected,
                 {"Expected state ",
                  NState::toString(expected),
                  " but found ",
                  NState::toString(n->state()),
                  " for ",
                  n->debugNodePath()});
}

static void test_state(node_ptr n, NState::State expected) {
    ECF_REQUIREM(n->state() == expected,
                 {"Expected state ",
                  NState::toString(expected),
                  " but found ",
                  NState::toString(n->state()),
                  " for ",
                  n->debugNodePath()});
}

///
/// @brief Verifies that every state set on a definition, a childless suite, a childless family or a task is kept, and
///        that the state of a task propagates to its family and suite.
///
ECF_TEST_CASE(test_set_state) {
    std::vector<NState::State> stateVec = NState::states();

    // 	cout << "Defs setState\n";
    Defs theDefs;
    for (NState::State state : stateVec) {
        theDefs.set_state(state);
        ECF_REQUIREM(
            theDefs.state() == state,
            {"Expected defs state ", NState::toString(state), " but found ", NState::toString(theDefs.state())});
    }
    //  	theDefs.resume();                   // unset the suspended state. Start with default, for next set of
    //  test
    theDefs.set_state(NState::UNKNOWN); // Start with default, for next set of test

    // 	cout << "Suite setState\n";
    suite_ptr s = Suite::create("s");
    theDefs.addSuite(s);
    for (NState::State state : stateVec) {
        set_state(s, state, state); // suite with no children, state should be what was set
    }
    s->resume();                   // unset the suspended state. Start with default, for next set of test
    s->set_state(NState::UNKNOWN); // Start with default, for next set of test

    // 	cout << "family setState\n";
    family_ptr f = Family::create("f");
    s->addFamily(f);
    for (NState::State state : stateVec) {
        set_state(f, state, state); // family with no children, state should be what was set
    }
    f->resume();                   // unset the suspended state. Start with default, for next set of test
    f->set_state(NState::UNKNOWN); // Start with default, for next set of test

    // 	cout << "task setState\n";
    task_ptr t = Task::create("t");
    f->addTask(t);

    for (NState::State state : stateVec) {
        f->setStateOnly(NState::UNKNOWN); // reset family state
        s->setStateOnly(NState::UNKNOWN); // reset suite state
        set_state(t, state, state);       // task state should be what was set

        test_state(f, state); // family state should be computed state
        test_state(s, state); // suite state should be computed state
    }

    /// Everytime we set the state on a nodecontainer, we call handleStateChange
    /// This by default works out the most significant state of the children
    /// ie. the computed state. Hence setting the state on Suite/Family is really
    /// meaningless, since it will always be the computed state.
}

///
/// @brief Verifies that a complete task and a task aborted by force are not submitted, whereas a requeued task that
///        then aborts is submitted again.
///
ECF_TEST_CASE(test_set_aborted) {
    // see ECFLOW-344
    Defs defs;
    suite_ptr suite = defs.add_suite("s1");
    task_ptr t1     = suite->add_task("t1");
    t1->addDefStatus(DState::COMPLETE);
    defs.beginAll();

    {
        Jobs jobs(&defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);
        ECF_CHECKM(jobsParam.submitted().size() == 0,
                   {"No jobs should be submitted when task is complete but found ",
                    jobsParam.submitted().size(),
                    " submitted"});
    }

    t1->setStateOnly(NState::ABORTED, true /*force*/);
    {
        Jobs jobs(&defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);
        ECF_CHECKM(jobsParam.submitted().size() == 0,
                   {"No jobs should be submitted when task is forcibly aborted but found ",
                    jobsParam.submitted().size(),
                    " submitted"});
    }

    Node::Requeue_args args;
    t1->requeue(args);

    t1->set_state(NState::ABORTED); // mimic non forced, i.e like job aborted
    {
        Jobs jobs(&defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);
        ECF_CHECKM(jobsParam.submitted().size() == 1,
                   {"Expected 1 job, when job aborts and ECF_TRIES > 1 but found ",
                    jobsParam.submitted().size(),
                    " submitted"});
        ECF_CHECKM(t1->try_no() == 1, {" expected try_no to be 1 but found ", t1->try_no()});
    }

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
