// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "TestUtil.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/simulator/Simulator.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

/// Simulate definition files that are created on then fly. This allows us to create
/// tests with todays date/time this speeds up the test, we can also validate
/// Defs file, to check for correctness

ECF_TEST_SUITE(S_Simulator)

ECF_TEST_SUITE(T_Time)

///
/// @brief Verifies that a task with a time one minute after the start of the suite completes once in the simulation.
///
ECF_TEST_CASE(test_time) {
    std::cout << "Simulator:: ...test_time\n";

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   clock real <todays date>
    //   family family
    //     task t1
    //       time <start>
    //   endfamily
    // endsuite

    // Initialise clock with todays date  then create a time attribute + minutes
    // such that the task should only run once, in the next minute
    auto theLocalTime     = Calendar::second_clock_time();
    auto time_plus_minute = theLocalTime + boost::posix_time::minutes(1);

    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_time");
        ClockAttr clockAttr(theLocalTime, false /*false means use real clock*/);
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(TimeSlot(time_plus_minute.time_of_day())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 1)); // expect task to complete 1 time
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_time.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_time.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a time series with a hybrid clock runs its task once per time slot of the single simulated day.
///
ECF_TEST_CASE(test_time_series) {
    std::cout << "Simulator:: ...test_time_series\n";

    // suite suite
    //   clock real <sunday>
    //   family family
    //     task t1
    //     time 00:30 23:59 04:00  # should run 6 times 00:30 4:30 8:30 12:30 16:30 20:30
    //   endfamily
    // endsuite

    // Initialise real clock on a Monday, such that task should _only_ run
    // on Monday since we are using a hybrid clock
    Defs theDefs;
    {
        ClockAttr clockAttr(true /*false means use hybrid clock*/);
        clockAttr.date(12, 10, 2009); // 12 October 2009 was a Monday
        suite_ptr suite = theDefs.add_suite("test_time_series");
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        TimeSeries timeSeries(TimeSlot(00, 30), TimeSlot(23, 59), TimeSlot(4, 0), false /* relative */);

        task->addTime(TimeAttr(timeSeries));
        task->addVerify(VerifyAttr(NState::COMPLETE, 6)); // expect task to complete 6 times
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_time_series.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_time_series.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a task with the current date and a time one minute ahead completes once.
///
ECF_TEST_CASE(test_time_and_date) {
    std::cout << "Simulator:: ...test_time_and_date\n";

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   clock real <todays date>
    //   family family
    //     task t1
    //       date  <today date>
    //       time <start>
    //   endfamily
    // endsuite

    Defs theDefs;
    {
        // Initialise clock with todays date  then create a time attribute + minutes
        // such that the task should only run once, in the next minute
        auto theLocalTime     = Calendar::second_clock_time();
        auto todaysDate       = theLocalTime.date();
        auto time_plus_minute = theLocalTime + boost::posix_time::minutes(1);

        ClockAttr clockAttr(theLocalTime, false /*false means use real clock*/);
        suite_ptr suite = theDefs.add_suite("test_time_and_date");
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addDate(DateAttr(todaysDate));
        task->addTime(ecf::TimeAttr(TimeSlot(time_plus_minute.time_of_day())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 1)); // expect task to complete 1 time
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_time_and_date.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_time_and_date.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a task with the date of tomorrow and a time one minute after the suite start completes only
///        once.
///
ECF_TEST_CASE(test_time_and_tomorrows_date) {
    std::cout << "Simulator:: ...test_time_and_tomorrows_date\n";

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   clock real <todays date>
    //   family family
    //     task t1
    //       date  <tomorrows date>
    //       time <start>
    //   endfamily
    // endsuite

    Defs theDefs;
    {
        // Initialise clock with todays date  then create a time attribute + minutes
        // such that the task should only run once, in the next minute
        auto theLocalTime   = Calendar::second_clock_time();
        auto tomorrows_date = theLocalTime.date();
        tomorrows_date += boost::gregorian::days(1);
        auto time_plus_minute = theLocalTime + boost::posix_time::minutes(1);

        ClockAttr clockAttr(theLocalTime, false /*false means use real clock*/);
        suite_ptr suite = theDefs.add_suite("test_time_and_tomorrows_date");
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addDate(DateAttr(tomorrows_date));
        task->addTime(ecf::TimeAttr(TimeSlot(time_plus_minute.time_of_day())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 1)); // expect task to complete 1 time
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_time_and_tomorrows_date.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_time_and_tomorrows_date.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a task with two dates and two times runs at each time on each date with a real clock.
///
ECF_TEST_CASE(test_multiple_times_and_dates) {
    std::cout << "Simulator:: ...test_multiple_times_and_dates\n";

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   clock real <todays date>
    //   family family
    //     task t1
    //       date <today date>
    //       date <tomorrows date>
    //       time <start>
    //       time <start>
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with todays date  then create a time attribute + minutes
        // Note: we do not use:
        //    auto theLocalTime = Calendar::second_clock_time();
        // because if run at late we can end up with illegal for the hour, i.e., > 24

        auto todaysDate     = boost::gregorian::date(2009, 2, 10);
        auto theLocalTime   = boost::posix_time::ptime(todaysDate, boost::posix_time::hours(3));
        auto tomarrows_date = todaysDate + boost::gregorian::date_duration(1);
        auto td_plus_minute = theLocalTime.time_of_day() + boost::posix_time::minutes(1);
        auto td_plus_hour   = theLocalTime.time_of_day() + boost::posix_time::hours(1);

        ClockAttr clockAttr(theLocalTime, false /*false means use real clock*/);
        suite_ptr suite = theDefs.add_suite("test_multiple_times_and_dates");
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addDate(DateAttr(todaysDate));
        task->addDate(DateAttr(tomarrows_date));
        task->addTime(TimeAttr(TimeSlot(td_plus_minute)));
        task->addTime(TimeAttr(TimeSlot(td_plus_hour)));
        task->addVerify(VerifyAttr(NState::COMPLETE, 4)); // expect task to complete 4 time
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_multiple_times_and_dates.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_multiple_times_and_dates.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a task with two dates and two times runs only on the first date with a hybrid clock, whose date
///        does not change.
///
ECF_TEST_CASE(test_multiple_times_and_dates_hybrid) {
    std::cout << "Simulator:: ...test_multiple_times_and_dates_hybrid\n";

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   clock hybrid <todays date>
    //   family family
    //     task t1
    //       date  <today date>
    //       date  <tomorrows date>
    //       time <start>
    //       time <start>
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with todays date  then create a time attribute + minutes
        // such that the task should only run once, in the next minute
        auto theLocalTime =
            boost::posix_time::ptime(boost::gregorian::date(2012, 2, 22), boost::posix_time::time_duration(10, 20, 0));
        auto todaysDate        = theLocalTime.date();
        auto tomorrows_date    = todaysDate + boost::gregorian::date_duration(1);
        auto td_plus_minute    = theLocalTime.time_of_day() + boost::posix_time::minutes(1);
        auto td_plus_10_minute = theLocalTime.time_of_day() + boost::posix_time::minutes(10);

        suite_ptr suite = theDefs.add_suite("test_multiple_times_and_dates_hybrid");
        suite->addClock(ClockAttr(theLocalTime, true)); // true means use hybrid clock

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addDate(DateAttr(todaysDate));
        task->addDate(DateAttr(tomorrows_date));
        task->addTime(TimeAttr(TimeSlot(td_plus_minute)));
        task->addTime(TimeAttr(TimeSlot(td_plus_10_minute)));
        task->addVerify(VerifyAttr(NState::COMPLETE, 2)); // expect task to complete 2 time
                                                          // std::cout << theDefs << "\n";
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_multiple_times_and_dates_hybrid.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_multiple_times_and_dates_hybrid.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a task with two week days and two times runs at each time on each of the days with a real
///        clock.
///
ECF_TEST_CASE(test_multiple_times_and_days) {
    std::cout << "Simulator:: ...test_multiple_times_and_days\n";

    // suite suite
    //   clock real <sunday>
    //   family family
    //     rep integer 0 1 1 # repeat twice
    //     task t1
    //       day  monday
    //       day  tuesday
    //       time <start>
    //       time <start>
    //   endfamily
    // endsuite

    // Initialise real clock on a sunday, such that task should run on Monday & tuesday twice
    Defs theDefs;
    {
        ClockAttr clockAttr(false /*false means use real clock*/);
        clockAttr.date(11, 10, 2009); // 11 October 2009 was a sunday
        suite_ptr suite = theDefs.add_suite("test_multiple_times_and_days");
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        // fam->addRepeat( RepeatInteger("rep",0,1,1) );
        task_ptr task = fam->add_task("t");
        task->addDay(DayAttr(DayAttr::MONDAY));
        task->addDay(DayAttr(DayAttr::TUESDAY));
        task->addTime(TimeAttr(TimeSlot(10, 0)));
        task->addTime(TimeAttr(TimeSlot(20, 0)));
        task->addVerify(VerifyAttr(NState::COMPLETE, 4)); // expect task to complete 4 time
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_multiple_times_and_days.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_multiple_times_and_days.def") + ".log";
    fs::remove(logFileName);
}

///
/// @brief Verifies that a time series with a day attribute runs in all its slots on that day, when the suite begins the
///        day before at a later time of day.
///
ECF_TEST_CASE(test_time_series_and_day_begun_later_in_the_day) {
    // The simulation writes its log next to the definition, in a directory of its own removed at the end
    const ecf::test::scaffold::MakeDirectory make;
    const auto directory = make.create();

    // GitHub issue #21: a time series guarded by a day only ran in its first time slot, when the suite
    // was begun at a time of day later than that slot.
    //
    // suite suite
    //   clock real 16.10.2009 10:00   # Friday, 10:00
    //   family family
    //     task t
    //       time 00:00 02:00 00:30
    //       day saturday
    //       verify complete:5
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        auto clock_start = boost::posix_time::ptime(boost::gregorian::date(2009, 10, 16), boost::posix_time::hours(10));
        suite_ptr suite  = theDefs.add_suite("test_time_series_and_day_begun_later_in_the_day");
        suite->addClock(ClockAttr(clock_start, false /* real clock */));

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
        task->addDay(DayAttr(DayAttr::SATURDAY));
        task->addVerify(VerifyAttr(NState::COMPLETE, 5)); // 00:00, 00:30, 01:00, 01:30, 02:00 on Saturday
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs,
                             (directory.path() / "test_time_series_and_day_begun_later_in_the_day.def").string(),
                             errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});
}

///
/// @brief Verifies that a time series with a date attribute runs in all its slots on that date, when the suite begins
///        the day before at a later time of day.
///
ECF_TEST_CASE(test_time_series_and_date_begun_later_in_the_day) {
    // The simulation writes its log next to the definition, in a directory of its own removed at the end
    const ecf::test::scaffold::MakeDirectory make;
    const auto directory = make.create();

    // GitHub issue #21, with a date instead of a day.
    //
    // suite suite
    //   clock real 16.10.2009 10:00   # Friday, 10:00
    //   family family
    //     task t
    //       time 00:00 02:00 00:30
    //       date 17.10.2009
    //       verify complete:5
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        auto clock_start = boost::posix_time::ptime(boost::gregorian::date(2009, 10, 16), boost::posix_time::hours(10));
        suite_ptr suite  = theDefs.add_suite("test_time_series_and_date_begun_later_in_the_day");
        suite->addClock(ClockAttr(clock_start, false /* real clock */));

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
        task->addDate(DateAttr(17, 10, 2009));
        task->addVerify(VerifyAttr(NState::COMPLETE, 5)); // 00:00, 00:30, 01:00, 01:30, 02:00 on 17.10.2009
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs,
                             (directory.path() / "test_time_series_and_date_begun_later_in_the_day.def").string(),
                             errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});
}

///
/// @brief Verifies that a time series runs in all its slots on the next day, when the suite begins after the last slot
///        of the current day.
///
ECF_TEST_CASE(test_time_series_begun_after_last_slot) {
    // The simulation writes its log next to the definition, in a directory of its own removed at the end
    const ecf::test::scaffold::MakeDirectory make;
    const auto directory = make.create();

    // GitHub issue #21, without a day: the series is begun after its last time slot, and therefore first
    // runs on the next day.
    //
    // suite suite
    //   clock real 16.10.2009 10:00
    //   family family
    //     task t
    //       time 00:00 02:00 00:30
    //       verify complete:5
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        auto clock_start = boost::posix_time::ptime(boost::gregorian::date(2009, 10, 16), boost::posix_time::hours(10));
        suite_ptr suite  = theDefs.add_suite("test_time_series_begun_after_last_slot");
        suite->addClock(ClockAttr(clock_start, false /* real clock */));

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
        task->addVerify(VerifyAttr(NState::COMPLETE, 5)); // 00:00, 00:30, 01:00, 01:30, 02:00 on the next day
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(
        simulator.run(theDefs, (directory.path() / "test_time_series_begun_after_last_slot.def").string(), errorMsg),
        {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});
}

///
/// @brief Verifies that a task with two week days and three times runs only on the first day with a hybrid clock, whose
///        date does not change.
///
ECF_TEST_CASE(test_multiple_times_and_days_hybrid) {
    std::cout << "Simulator:: ...test_multiple_times_and_days_hybrid\n";

    // suite suite
    //   clock hybrid <monday>
    //   family family
    //     task t1
    //       day  monday
    //       day  tuesday
    //       time <start>
    //       time <start>
    //   endfamily
    // endsuite

    // Initialise real clock on a Monday, such that task should _only_ run
    // on Monday since we are using a hybrid clock
    Defs theDefs;
    {
        ClockAttr clockAttr(true /*false means use hybrid clock*/);
        clockAttr.date(12, 10, 2009); // 12 October 2009 was a Monday
        suite_ptr suite = theDefs.add_suite("test_multiple_times_and_days_hybrid");
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addDay(DayAttr(DayAttr::MONDAY));
        task->addDay(DayAttr(DayAttr::TUESDAY));
        task->addTime(TimeAttr(TimeSlot(10, 0)));
        task->addTime(TimeAttr(TimeSlot(11, 0)));
        task->addTime(TimeAttr(TimeSlot(20, 0)));
        task->addVerify(VerifyAttr(NState::COMPLETE, 3)); // expect task to complete 3 times
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(simulator.run(theDefs, findTestDataLocation("test_multiple_times_and_days_hybrid.def"), errorMsg),
               {errorMsg, "\n", ecf::as_string(theDefs, PrintStyle::DEFS)});

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_multiple_times_and_days_hybrid.def") + ".log";
    fs::remove(logFileName);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
