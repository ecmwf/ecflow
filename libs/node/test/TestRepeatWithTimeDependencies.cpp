// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_RepeatWithTimeDependencies)

///
/// @brief Verifies that a task with times 10:00 and 11:00, under a repeated family with day Monday, runs at both times
///        on two consecutive Mondays.
///
ECF_TEST_CASE(test_repeat_day_time_combination_in_hierarchy) {
    // Create the suite, starting on a sunday
    // suite s1
    //  family f
    //    repeat integer rep 0 1
    //    family f1
    //       day monday
    //       task t1
    //         time 10:00  # should run, monday at 10:00 twice, due to repeat
    //         time 11:00  # should run, monday at 11:00 twice, due to repeat
    Defs defs;
    suite_ptr suite = defs.add_suite("s1");
    auto the_time   = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 4),
                                             boost::posix_time::time_duration(0, 0, 0)); // sunday
    suite->addClock(ClockAttr(the_time));
    family_ptr f  = suite->add_family("f");
    family_ptr f1 = f->add_family("f1");
    f1->addRepeat(RepeatInteger("rep", 0, 1, 1));
    f1->addDay(DayAttr(DayAttr::MONDAY));
    task_ptr t1 = f1->add_task("t1");
    t1->addTime(ecf::TimeAttr(ecf::TimeSlot(10, 0)));
    t1->addTime(ecf::TimeAttr(ecf::TimeSlot(11, 0)));
    defs.beginAll();

    CalendarUpdateParams calUpdateParams(boost::posix_time::hours(1));
    auto expected_time1 = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 5),
                                                   boost::posix_time::time_duration(10, 0, 0)); // Monday & 10
    auto expected_time2 = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 5),
                                                   boost::posix_time::time_duration(11, 0, 0)); // Monday & 11
    auto expected_time3 = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 12),
                                                   boost::posix_time::time_duration(10, 0, 0)); // Monday & 10
    auto expected_time4 = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 12),
                                                   boost::posix_time::time_duration(11, 0, 0)); // Monday & 11
    // cout << defs << "\n";

    int submitted = 0;
    for (int m = 1; m < 212; m++) { // run for 9 days

        // const std::vector<DayAttr>& days = f1->days();
        // const std::vector<ecf::TimeAttr>& times = t1->timeVec();
        // cout << "Suite time " << suite->calendar().suiteTime() << " dayChanged:" << suite->calendar().dayChanged() <<
        // " " << days[0].dump() << " " << times[0].dump() << " rep: " << f1->repeat().value() << "\n";

        Jobs jobs(&defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);

        if (jobsParam.submitted().size()) {
            submitted++;
            // cout << "   submitted at " << suite->calendar().suiteTime() << " " << days[0].dump() << " " <<
            // times[0].dump() << "\n";

            // 1st Run: Monday at 10:00 am
            if (submitted == 1) {
                ECF_CHECKM(suite->calendar().suiteTime() == expected_time1,
                           {"\nExpected to submit at ",
                            expected_time1,
                            " only, but also found ",
                            suite->calendar().suiteTime()});
            }

            // 2nd Run: Monday at 11:00 am
            if (submitted == 2) {
                ECF_CHECKM(suite->calendar().suiteTime() == expected_time2,
                           {"\nExpected to submit at ",
                            expected_time2,
                            " only, but also found ",
                            suite->calendar().suiteTime()});
            }

            // 3rd Run: Monday at 10:00 am
            if (submitted == 3) {
                ECF_CHECKM(suite->calendar().suiteTime() == expected_time3,
                           {"\nExpected to submit at ",
                            expected_time3,
                            " only, but also found ",
                            suite->calendar().suiteTime()});
            }

            // 4th Run: Monday at 11:00 am
            if (submitted == 4) {
                ECF_CHECKM(suite->calendar().suiteTime() == expected_time4,
                           {"\nExpected to submit at ",
                            expected_time4,
                            " only, but also found ",
                            suite->calendar().suiteTime()});
            }

            t1->set_state(NState::COMPLETE); // cause repeat to loop
            // cout << "   set_complete t1 at " << suite->calendar().suiteTime() << " " << days[0].dump() << " " <<
            // times[0].dump() << "\n";
        }

        defs.updateCalendar(calUpdateParams);
    }
    ECF_CHECKM(submitted == 4, {"Expected four submission but found ", submitted});
}

///
/// @brief Verifies that a task with day Monday, under a repeated family with time 10:00, runs at midnight on each
///        Monday, the time being already free.
///
ECF_TEST_CASE(test_repeat_time_day_combination_in_hierarchy) {
    // Create the suite, starting on a sunday
    // suite s1
    //  family f
    //    repeat integer rep 0 1
    //    family f1
    //       time 10:00  # should run, 2 on monday at midnight, the time has NO effect
    //       task t1
    //          day monday
    Defs defs;
    suite_ptr suite = defs.add_suite("s1");
    auto the_time   = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 4),
                                             boost::posix_time::time_duration(0, 0, 0)); // sunday
    suite->addClock(ClockAttr(the_time));
    family_ptr f  = suite->add_family("f");
    family_ptr f1 = f->add_family("f1");
    f1->addRepeat(RepeatInteger("rep", 0, 3, 1)); // four iteration
    f1->addTime(ecf::TimeAttr(ecf::TimeSlot(10, 0)));
    task_ptr t1 = f1->add_task("t1");
    t1->addDay(DayAttr(DayAttr::MONDAY));
    defs.beginAll();

    CalendarUpdateParams calUpdateParams(boost::posix_time::hours(1));
    auto expected_time1 = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 5),
                                                   boost::posix_time::time_duration(0, 0, 0)); // Monday & 00:00
    auto expected_time3 = boost::posix_time::ptime(boost::gregorian::date(2019, 8, 12),
                                                   boost::posix_time::time_duration(0, 0, 0)); // Monday & 00:00
    // cout << defs << "\n";

    int submitted = 0;
    for (int m = 1; m < 212; m++) { // run for 9 days

        // const std::vector<DayAttr>& days = t1->days();
        // const std::vector<ecf::TimeAttr>& times = f1->timeVec();
        // cout << "Suite time " << suite->calendar().suiteTime() << " dayChanged:" << suite->calendar().dayChanged() <<
        // " " << days[0].dump() << " " << times[0].dump() << " rep: " << f1->repeat().value() << "\n";

        Jobs jobs(&defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);

        if (jobsParam.submitted().size()) {
            submitted++;
            // cout << "   submitted at " << suite->calendar().suiteTime() << " " << days[0].dump() << " " <<
            // times[0].dump() << "\n";

            // 1st Run: Monday at 00:00 am
            if (submitted == 1) {
                ECF_CHECKM(suite->calendar().suiteTime() == expected_time1,
                           {"\nExpected to submit at ",
                            expected_time1,
                            " only, but also found ",
                            suite->calendar().suiteTime()});
            }

            // 1st Run: Monday at 00:00 am
            if (submitted == 2) {
                ECF_CHECKM(suite->calendar().suiteTime() == expected_time3,
                           {"\nExpected to submit at ",
                            expected_time3,
                            " only, but also found ",
                            suite->calendar().suiteTime()});
            }

            t1->set_state(NState::COMPLETE); // cause repeat to loop
            // cout << "   set_complete t1 at " << suite->calendar().suiteTime() << " " << days[0].dump() << " " <<
            // times[0].dump() << "\n"; PrintStyle style(PrintStyle::MIGRATE); cout << defs << "\n";
        }

        defs.updateCalendar(calUpdateParams);
    }
    ECF_CHECKM(submitted == 2, {"Expected two submission but found ", submitted});
}

///
/// @brief Verifies that a task with day Tuesday, under a repeated family with day Monday, is never submitted.
///
ECF_TEST_CASE(test_repeat_with_impossible_day_combination_in_hierarchy) {
    // Create the suite, starting on a sunday
    //   suite s1
    //     clock real 04.08.2019            # Sunday
    //     family f
    //       repeat integer rep 0 1
    //       family f1
    //          day monday
    //          task t1
    //               day tuesday            # cant be free on Monday and Tuesday,
    //               time 10:00
    //               verify complete:1
    Defs defs;
    suite_ptr suite = defs.add_suite("s1");
    suite->addClock(ClockAttr(boost::posix_time::ptime(boost::gregorian::date(2019, 8, 4),
                                                       boost::posix_time::time_duration(0, 0, 0)))); // sunday
    family_ptr f  = suite->add_family("f");
    family_ptr f1 = f->add_family("f1");
    f1->addRepeat(RepeatInteger("rep", 0, 1, 1)); // 2 iteration
    f1->addDay(DayAttr(DayAttr::MONDAY));
    task_ptr t1 = f1->add_task("t1");
    t1->addDay(DayAttr(DayAttr::TUESDAY));
    t1->addTime(ecf::TimeAttr(ecf::TimeSlot(10, 0)));
    defs.beginAll();

    CalendarUpdateParams calUpdateParams(boost::posix_time::hours(1));
    // cout << defs << "\n";

    int submitted = 0;
    for (int m = 1; m < 212; m++) { // run for 9 days

        // const std::vector<DayAttr>& fdays = f1->days();
        // const std::vector<DayAttr>& days = t1->days();
        // const std::vector<ecf::TimeAttr>& times = t1->timeVec();
        // cout << "Suite time " << suite->calendar().suiteTime() << " dayChanged:" << suite->calendar().dayChanged() <<
        // "\n   "
        //          << fdays[0].dump() << " " << days[0].dump() << " " << times[0].dump() << " rep: " <<
        //          f1->repeat().value() << "\n";

        Jobs jobs(&defs);
        JobsParam jobsParam;
        jobs.generate(jobsParam);

        if (jobsParam.submitted().size()) {
            submitted++;
            // cout << " submitted at " << suite->calendar().suiteTime() << " dayChanged:" <<
            // suite->calendar().dayChanged() << "\n   "
            //          << fdays[0].dump() << " " << days[0].dump() << " " << times[0].dump() << " rep: " <<
            //          f1->repeat().value() << "\n";

            t1->set_state(NState::COMPLETE); // cause repeat to loop
                                             // PrintStyle style(PrintStyle::MIGRATE);
            // cout << defs << "\n";
        }

        defs.updateCalendar(calUpdateParams);
    }
    ECF_CHECKM(submitted == 0, {"Expected 0 submission but found ", submitted});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
