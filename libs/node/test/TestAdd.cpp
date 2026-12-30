// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Add)

///
/// @brief Verifies that a suite, family or task that already has a parent cannot be added to another one.
///
ECF_TEST_CASE(test_add) {
    defs_ptr defs = Defs::create();
    task_ptr t1   = Task::create("t1");
    family_ptr f1 = Family::create("f1");
    suite_ptr s1  = Suite::create("s1");

    defs->addSuite(s1);
    s1->addFamily(f1);
    f1->addTask(t1);

    defs_ptr defs2 = Defs::create();
    suite_ptr s2   = Suite::create("s2");
    family_ptr f2  = Family::create("f2");

    // This should all fail since, they are already owned.
    // Otherwise we end up with two different container owning the same object
    ECF_CHECK_THROW(s2->addFamily(f1), std::runtime_error);
    ECF_CHECK_THROW(f2->addTask(t1), std::runtime_error);
    ECF_CHECK_THROW(defs2->addSuite(s1), std::runtime_error);
}

///
/// @brief Verifies that a suite cannot be added twice, and that a task and a family cannot have the same name under one
///        parent.
///
ECF_TEST_CASE(test_add_error) {
    defs_ptr defs = Defs::create();
    suite_ptr s1  = defs->add_suite("s1");
    s1->add_task("t1");
    s1->add_family("f1");
    ECF_CHECK_THROW(defs->add_suite("s1"), std::runtime_error); // duplicate suite
    ECF_CHECK_THROW(s1->add_task("t1"), std::runtime_error);    // duplicate task
    ECF_CHECK_THROW(s1->add_family("t1"), std::runtime_error);  // duplicate name
    ECF_CHECK_THROW(s1->add_task("f1"), std::runtime_error);    // duplicate name
}

///
/// @brief Verifies that a task has time dependencies after a cron, date, day, time or today is added, and none after it
///        is deleted.
///
ECF_TEST_CASE(test_add_delete_time) {
    // ECFLOW-1260

    // Make sure that if we delete any time based attributes
    Defs defs;
    suite_ptr s1 = defs.add_suite("s1");
    task_ptr t1  = s1->add_task("t1");

    ECF_REQUIREM(!t1->hasTimeDependencies(), "Expected no time attributes");

    ecf::CronAttr cronAttr;
    ecf::TimeSlot start(0, 0);
    ecf::TimeSlot finish(10, 0);
    ecf::TimeSlot incr(0, 5);
    std::vector<int> weekdays;
    for (int i = 0; i < 7; ++i) {
        weekdays.push_back(i);
    }
    std::vector<int> daysOfMonth;
    for (int i = 1; i < 32; ++i) {
        daysOfMonth.push_back(i);
    }
    std::vector<int> months;
    for (int i = 1; i < 13; ++i) {
        months.push_back(i);
    }
    cronAttr.addTimeSeries(start, finish, incr);
    cronAttr.addWeekDays(weekdays);
    cronAttr.addDaysOfMonth(daysOfMonth);
    cronAttr.addMonths(months);
    t1->addCron(cronAttr);
    ECF_CHECKM(t1->hasTimeDependencies(), "Expected time attributes");
    t1->deleteCron("");
    ECF_CHECKM(!t1->hasTimeDependencies(), "Expected no time attributes");

    t1->addDate(DateAttr(1, 2, 2009));
    ECF_CHECKM(t1->hasTimeDependencies(), "Expected time attributes");
    t1->deleteDate("");
    ECF_CHECKM(!t1->hasTimeDependencies(), "Expected no time attributes");

    t1->addDay(DayAttr(DayAttr::MONDAY));
    ECF_CHECKM(t1->hasTimeDependencies(), "Expected time attributes");
    t1->deleteDay("");
    ECF_CHECKM(!t1->hasTimeDependencies(), "Expected no time attributes");

    t1->addTime(ecf::TimeAttr(ecf::TimeSlot(0, 0), ecf::TimeSlot(10, 1), ecf::TimeSlot(0, 1), true));
    ECF_CHECKM(t1->hasTimeDependencies(), "Expected time attributes");
    t1->deleteTime("");
    ECF_CHECKM(!t1->hasTimeDependencies(), "Expected no time attributes");

    t1->addToday(ecf::TodayAttr(ecf::TimeSlot(10, 12)));
    ECF_CHECKM(t1->hasTimeDependencies(), "Expected time attributes");
    t1->deleteToday("");
    ECF_CHECKM(!t1->hasTimeDependencies(), "Expected no time attributes");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
