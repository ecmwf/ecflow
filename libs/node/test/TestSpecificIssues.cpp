// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_SpecificIssues)

///
/// @brief Verifies that a requeue clears the changed labels of the suite and family but keeps those of the task, which
///        only an explicit requeue_labels clears.
///
ECF_TEST_CASE(test_ECFLOW_195) {
    defs_ptr defs = Defs::create();
    suite_ptr s1  = defs->add_suite("s1");
    family_ptr f1 = s1->add_family("f1");
    task_ptr t1   = f1->add_task("t1");

    s1->addLabel(Label("s1", "s1"));
    f1->addLabel(Label("f1", "f1"));
    t1->addLabel(Label("t1", "t1"));

    defs->beginAll();

    // Set the labels, with new values
    s1->changeLabel("s1", "xx");
    f1->changeLabel("f1", "xx");
    t1->changeLabel("t1", "xx");

    { // Check new values have not changed
        Label s1_label = s1->find_label("s1");
        ECF_CHECKM(!s1_label.empty(), "expected to find label 's1'");
        ECF_CHECKM(s1_label.new_value() == "xx", {"expected xx but found ", s1_label.new_value()});

        Label f1_label = f1->find_label("f1");
        ECF_CHECKM(!f1_label.empty(), "expected to find label 'f1'");
        ECF_CHECKM(f1_label.new_value() == "xx", {"expected xx but found ", f1_label.new_value()});

        Label t1_label = t1->find_label("t1");
        ECF_CHECKM(!t1_label.empty(), "expected to find label 't1'");
        ECF_CHECKM(t1_label.new_value() == "xx", {"expected xx but found ", t1_label.new_value()});
    }

    // Now requee. the suite and family should be cleared and task label should remain.
    defs->requeue();

    { // Suite and Family labels should be reset, and task labels should retain their values
        Label s1_label = s1->find_label("s1");
        ECF_CHECKM(!s1_label.empty(), "expected to find label 's1'");
        ECF_CHECKM(s1_label.new_value().empty(),
                   {"expected empty string for suite label value after re-queue, but found ", s1_label.new_value()});

        Label f1_label = f1->find_label("f1");
        ECF_CHECKM(!f1_label.empty(), "expected to find label 'f1'");
        ECF_CHECKM(f1_label.new_value().empty(),
                   {"expected empty string for family label value after re-queue, but found ", f1_label.new_value()});

        Label t1_label = t1->find_label("t1");
        ECF_CHECKM(!t1_label.empty(), "expected to find label 't1'");
        ECF_CHECKM(t1_label.new_value() == "xx",
                   {"Expected task label to remain unchanged after re-queue but found ", t1_label.new_value()});
    }

    // After explicit re-queue expect new labels to be empty
    s1->requeue_labels();
    f1->requeue_labels();
    t1->requeue_labels();
    {
        Label s1_label = s1->find_label("s1");
        ECF_CHECKM(!s1_label.empty(), "expected to find label 's1'");
        ECF_CHECKM(
            s1_label.new_value().empty(),
            {"expected empty string for suite label value after explicit re-queue, but found ", s1_label.new_value()});

        Label f1_label = f1->find_label("f1");
        ECF_CHECKM(!f1_label.empty(), "expected to find label 'f1'");
        ECF_CHECKM(
            f1_label.new_value().empty(),
            {"expected empty string for family label value after explicit re-queue, but found ", f1_label.new_value()});

        Label t1_label = t1->find_label("t1");
        ECF_CHECKM(!t1_label.empty(), "expected to find label 't1'");
        ECF_CHECKM(
            t1_label.new_value().empty(),
            {"expected empty string for task label value after explicit re-queue, but found ", t1_label.new_value()});
    }
}

///
/// @brief Verifies that the complete expression of a family takes effect while its other tasks are queued, and not
///        while one is aborted or active; a task submitted after the job generation makes the family submitted.
///
ECF_TEST_CASE(test_ECFLOW_247) {
    defs_ptr defs = Defs::create();
    suite_ptr s1  = defs->add_suite("s1");
    family_ptr f1 = s1->add_family("f1");
    f1->add_complete("f1/t1 == complete");
    task_ptr t1 = f1->add_task("t1");
    task_ptr t2 = f1->add_task("t2");
    task_ptr t3 = f1->add_task("t3");
    task_ptr t4 = f1->add_task("t4");

    {
        defs->beginAll();
        t1->set_state(NState::COMPLETE);
        // cout << defs;

        t4->set_state(NState::ABORTED);
        t4->get_flag().set(ecf::Flag::FORCE_ABORT); // stopped by user mimic, otherwise it be queued

        Jobs jobs(defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);
        // cout << defs;

        ECF_CHECKM(f1->state() == NState::ABORTED, "The complete for family should not evaluate if child is aborted");
    }
    {
        defs->requeue();
        t1->set_state(NState::COMPLETE);
        // cout << defs;

        t4->set_state(NState::ACTIVE);

        Jobs jobs(defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);

        // cout << defs;
        ECF_CHECKM(f1->state() == NState::ACTIVE, "The complete for family should not evaluate if child is active");
    }

    {
        defs->requeue();
        t1->set_state(NState::COMPLETE);

        Jobs jobs(defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);

        t4->set_state(NState::SUBMITTED);

        ECF_CHECKM(f1->state() == NState::SUBMITTED,
                   "The complete for family should not evaluate if child is submitted");
        // cout << defs;
    }

    {
        defs->requeue();
        t1->set_state(NState::COMPLETE);
        // cout << defs;

        Jobs jobs(defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);

        ECF_CHECKM(f1->state() == NState::COMPLETE,
                   "The complete for family should not evaluate if child is submitted");
        // cout << defs;
    }
}

///
/// @brief Verifies that with a real clock and a repeat day, a requeue resets ECF_DATE to the date of the clock
///        attribute, including after that date is changed.
///
ECF_TEST_CASE(test_ECFLOW_417_real_clock) {
    // Make sure reque resets calendar according to the clock attribute *FOR* a real clock

    defs_ptr defs = Defs::create();
    suite_ptr s1  = defs->add_suite("s1");
    s1->addRepeat(RepeatDay(1));
    s1->addClock(ClockAttr(1, 10, 2015, false /*real clock*/));
    task_ptr t1 = s1->add_task("t1");
    t1->addTime(ecf::TimeAttr(ecf::TimeSlot(16, 0), false));

    defs->beginAll();

    // ECF_DATE = year/month/day of month
    {
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151001", {"expected 20151001 but found ", ecf_date.value()});
    }

    // now requeue and date should be reset
    {
        defs->requeue();
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151001", {"expected 20151001 but found ", ecf_date.value()});
    }

    // Now change the clock date to 10.10.2015.
    {
        s1->changeClockDate("10.10.2015");
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151010", {"expected 20151010 but found ", ecf_date.value()});
    }

    // now requeue
    {
        defs->requeue();
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151010", {"expected 20151010 but found ", ecf_date.value()});
    }
}

///
/// @brief Verifies that with a hybrid clock and a repeat day, each requeue advances ECF_DATE by one day, while calendar
///        updates over 60 hours do not change the date.
///
ECF_TEST_CASE(test_ECFLOW_417_hybrid_clock) {
    // ECFLOW-417
    // For a suite with a hybrid clock *AND* repeat day. requue should update calendar date, by the repeat day interval

    defs_ptr defs = Defs::create();
    suite_ptr s1  = defs->add_suite("s1");
    s1->addRepeat(RepeatDay(1));
    s1->addClock(ClockAttr(1, 10, 2015, true /*hybrid*/));
    task_ptr t1 = s1->add_task("t1");
    t1->addTime(ecf::TimeAttr(ecf::TimeSlot(16, 0), false));

    defs->beginAll();

    // ECF_DATE = year/month/day of month
    {
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151001", {"expected 20151001 but found ", ecf_date.value()});
    }

    // now requeue and date should be incremented
    {
        defs->requeue();
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151002", {"expected 20151002 but found ", ecf_date.value()});
    }

    // now requeue again and date should be incremented
    {
        defs->requeue();
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151003", {"expected 20151003 but found ", ecf_date.value()});
    }

    // Now change the clock date to 10.10.2015. We expect date to decremented to 09.10.2015,
    // Since user should always re-queue after changing suite clock attributes.
    // This will get us back to the original date set by the user.
    {
        s1->changeClockDate("10.10.2015");
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151009", {"expected 20151009 but found ", ecf_date.value()});
    }

    // now requeue and date should be incremented
    {
        defs->requeue();
        const Variable& ecf_date = s1->findGenVariable("ECF_DATE");
        ECF_CHECKM(!ecf_date.empty(), "Did not find ECF_DATE");
        ECF_CHECKM(ecf_date.value() == "20151010", {"expected 20151010 but found ", ecf_date.value()});
    }

    // Now update calendar for more than 24 hours, and calendar date should *NOT* change for hybrid
    {
        auto time_now            = s1->calendar().suiteTime();
        auto serverPollPeriod    = ecf::Duration(0, 1, 0);
        std::string expectedDate = "2015-Oct-10";

        for (int hour = 1; hour <= 60; hour++) {

            // Update calendar every hour, for 60 hours
            time_now += ecf::Duration::of_hours(1);
            CalendarUpdateParams param(time_now, serverPollPeriod, true, /* serverRunning */ false /* forTest */);

            defs->updateCalendar(param);

            // cout << "hour = " << hour << " timeAfterUpdate " << to_simple_string(s1->calendar().suiteTime()) << "\n";

            std::string actualDate = to_simple_string(s1->calendar().suiteTime().date());
            ECF_CHECKM(actualDate == expectedDate,
                       {"Expected '", expectedDate, "' but found ", actualDate, " at hour ", hour});
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
