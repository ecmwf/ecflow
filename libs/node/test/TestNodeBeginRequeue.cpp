// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_NodeBeginRequeue)

///
/// @brief Verifies that under a hybrid clock tasks with a non-matching day or date, or a cron that relies on day
///        changes, become complete both at begin and at requeue.
///
ECF_TEST_CASE(test_node_begin_requeue_hybrid) {
    // Create a suite with a *HYBRID* clock, and tasks with day,date and cron time attributes
    defs_ptr the_defs = Defs::create();
    suite_ptr s1      = the_defs->add_suite("s1");
    s1->addClock(ClockAttr(true));
    family_ptr f1 = s1->add_family("f1");

    CronAttr cron;
    std::vector<int> week_days;
    week_days.push_back(0);
    week_days.push_back(1);
    cron.addWeekDays(week_days);
    cron.add_time_series(10, 10, true);

    // For task t1 which has day attribute. For this test to succeed the day must not match today day.
    // So that under the hybrid clock, its is set to complete
    auto todays_date         = Calendar::second_clock_time().date();
    int todays_day_as_number = todays_date.day_of_week().as_number();
    int tommorrow            = todays_day_as_number + 1;
    if (tommorrow > 6) {
        tommorrow = 0;
    }

    task_ptr t1 = f1->add_task("t1");
    t1->addDay(DayAttr(DayAttr::Day_t(tommorrow)));
    task_ptr t2 = f1->add_task("t2");
    t2->addDate(DateAttr(0, 0, 2014));
    task_ptr t3 = f1->add_task("t3");
    t3->addCron(cron);

    // begin the suite, Under hybrid clock, nodes with day,date and cron attributes should be marked as complete
    the_defs->beginAll();
    ECF_CHECKM(t1->state() == NState::COMPLETE, "Expected node to be complete");
    ECF_CHECKM(t2->state() == NState::COMPLETE, "Expected node to be complete");
    ECF_CHECKM(t3->state() == NState::COMPLETE, "Expected node to be complete");

    // Change the node state, so that we can test re-queue
    t1->set_state(NState::QUEUED);
    t2->set_state(NState::QUEUED);
    t3->set_state(NState::QUEUED);
    ECF_CHECKM(t1->state() == NState::QUEUED, "Expected node to be QUEUED");
    ECF_CHECKM(t2->state() == NState::QUEUED, "Expected node to be QUEUED");
    ECF_CHECKM(t3->state() == NState::QUEUED, "Expected node to be QUEUED");

    // Now re-queue all and make sure re-queue also Under hybrid clock, nodes with day,date and cron
    // attributes should be marked as complete
    the_defs->requeue();
    ECF_CHECKM(t1->state() == NState::COMPLETE, "Expected node to be complete");
    ECF_CHECKM(t2->state() == NState::COMPLETE, "Expected node to be complete");
    ECF_CHECKM(t3->state() == NState::COMPLETE, "Expected node to be complete");
}

///
/// @brief Verifies that a task with a cron and a default status of complete stays complete after begin and after
///        requeue.
///
ECF_TEST_CASE(test_node_already_complete_is_not_requeued_by_its_cron) {
    defs_ptr the_defs = Defs::create();
    suite_ptr suite   = the_defs->add_suite("s");
    task_ptr t        = suite->add_task("t");
    t->addCron(ecf::CronAttr::create("00:00 23:59 00:01"));
    t->addDefStatus(DState::COMPLETE);

    // The cron requeues the node only when it becomes complete; a node complete from the start stays complete
    the_defs->beginAll();
    ECF_CHECK_EQUAL(t->state(), NState::COMPLETE);
    the_defs->requeue();
    ECF_CHECK_EQUAL(t->state(), NState::COMPLETE);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
