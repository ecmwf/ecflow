// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <utility>
#include <vector>

#include "ChronoAdapter.hpp"
#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

//
// The calendar of a suite over time: a change of day, a hybrid clock, and a system clock that is set back. The
// interface of the calendar takes and returns the types of the library used for dates and times, which are created and
// shown through ChronoAdapter.hpp.
//

using namespace ecf::test::contract;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CalendarContract)

///
/// @brief Verifies the time, date parts, durations and change of day of a calendar moved by given periods across the
///        end of a year: a real clock changes the date, and a hybrid clock keeps it.
///
ECF_TEST_CASE(test_calendar_progress) {
    struct Step
    {
        std::string period, time;
        bool day_changed;
        int day_of_week, day_of_year;
    };
    // A real clock moves to the next day; a hybrid clock keeps its date, and still reports the change of day
    for (const auto& [clock, steps] : std::vector<std::pair<ecf::Calendar::Clock_t, std::vector<Step>>>{
             {ecf::Calendar::REAL,
              {{"00:30:00", "2012-Dec-31 23:59:00", false, 1, 366},
               {"00:01:00", "2013-Jan-01 00:00:00", true, 2, 1},
               {"00:01:00", "2013-Jan-01 00:01:00", false, 2, 1},
               {"48:00:00", "2013-Jan-03 00:01:00", true, 4, 3}}},
             {ecf::Calendar::HYBRID,
              {{"00:30:00", "2012-Dec-31 23:59:00", false, 1, 366},
               {"00:01:00", "2012-Dec-31 00:00:00", true, 1, 366},
               {"00:01:00", "2012-Dec-31 00:01:00", false, 1, 366}}}}) {
        ecf::Calendar calendar;
        calendar.init(clock);
        calendar.begin(instant_from_text("2012-Dec-31 23:29:00"));
        Duration elapsed;
        for (const auto& step : steps) {
            calendar.update(ecf::CalendarUpdateParams(duration_from_text(step.period)));
            elapsed += duration_from_text(step.period);
            ECF_TEST_CONTEXT((calendar.hybrid() ? "hybrid " : "real ") << step.time) {
                ECF_CHECK_EQUAL(to_text(calendar.suiteTime()), step.time);
                ECF_CHECK_EQUAL(calendar.dayChanged(), step.day_changed);
                ECF_CHECK_EQUAL(calendar.year(), std::stoi(step.time.substr(0, 4)));
                ECF_CHECK_EQUAL(calendar.month(), step.time.substr(5, 3) == "Dec" ? 12 : 1);
                ECF_CHECK_EQUAL(calendar.day_of_month(), std::stoi(step.time.substr(9, 2)));
                ECF_CHECK_EQUAL(calendar.day_of_week(), step.day_of_week);
                ECF_CHECK_EQUAL(calendar.day_of_year(), step.day_of_year);
                ECF_CHECK(calendar.duration() == elapsed);
                ECF_CHECK(calendar.calendarIncrement() == duration_from_text(step.period));
            }
        }
    }
}

///
/// @brief Verifies that a calendar follows the system clock, also when it is set back or jumps forward, that the
///        duration updated alone never decreases, and that a poll period under one minute moves it by one minute.
///
ECF_TEST_CASE(test_calendar_follows_the_system_clock) {
    // The times given are relative to the start, which the calendar takes from the clock of the machine
    struct Step
    {
        std::string since_start, increment, time;
        bool day_changed;
    };
    ecf::Calendar calendar;
    calendar.begin(instant_from_text("2012-Feb-28 23:58:00"));
    Instant start = calendar.begin_time();
    for (const auto& step : std::vector<Step>{{"00:01:30", "00:01:30", "2012-Feb-28 23:59:30", false},
                                              {"00:02:00", "00:00:30", "2012-Feb-29 00:00:00", true},
                                              // The system clock is set back by one minute
                                              {"00:01:00", "-00:01:00", "2012-Feb-28 23:59:00", true},
                                              // The system clock is set back to a time before the start
                                              {"-00:01:00", "-00:02:00", "2012-Feb-28 23:57:00", false},
                                              // The server was suspended
                                              {"30:01:00", "30:02:00", "2012-Mar-01 05:59:00", true}}) {
        const Instant now = start + duration_from_text(step.since_start);
        calendar.update(ecf::CalendarUpdateParams(now, minutes(1), true));
        ECF_TEST_CONTEXT(step.since_start) {
            ECF_CHECK_EQUAL(to_text(calendar.suiteTime()), step.time);
            ECF_CHECK_EQUAL(to_text(calendar.duration()), step.since_start);
            ECF_CHECK_EQUAL(to_text(calendar.calendarIncrement()), step.increment);
            ECF_CHECK_EQUAL(calendar.dayChanged(), step.day_changed);
        }
    }

    // The duration alone never decreases
    Instant later = start + hours(31);
    calendar.update_duration_only(later);
    ECF_CHECK_EQUAL(to_text(calendar.duration()), "31:00:00");
    calendar.update_duration_only(start);
    ECF_CHECK_EQUAL(to_text(calendar.duration()), "31:00:00");

    // A poll period under one minute advances the calendar by one minute, whatever the clock
    calendar.update(ecf::CalendarUpdateParams(start, seconds(59), true));
    ECF_CHECK_EQUAL(to_text(calendar.suiteTime()), "2012-Mar-01 06:00:00");
    ECF_CHECK_EQUAL(to_text(calendar.duration()), "31:01:00");
    ECF_CHECK_EQUAL(to_text(calendar.calendarIncrement()), "00:01:00");
}

///
/// @brief Records a known defect: a jump of whole weeks is not seen as a change of day. The expected result is WRONG,
///        and does not depend on the library used for dates; it is kept so that a change of that library is seen to
///        preserve it.
///
ECF_TEST_CASE(test_calendar_known_defect) {
    // The days of the week are compared, so that a jump of whole weeks is not seen as a change of day
    ecf::Calendar calendar;
    calendar.begin(instant_from_text("2012-Jul-16 16:19:35"));
    calendar.update(ecf::CalendarUpdateParams(hours(7 * 24)));
    ECF_CHECK_EQUAL(to_text(calendar.suiteTime()), "2012-Jul-23 16:19:35");
    ECF_CHECK(!calendar.dayChanged());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
