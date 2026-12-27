// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/TimeSeries.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CalendarConversion)

auto values = std::array{
    std::make_pair(2451544, 19991231),
    std::make_pair(2451545, 20000101),
};

///
/// @brief Verifies that Julian days and calendar dates convert to each other, on both sides of the change of year from
///        1999 to 2000.
///
ECF_TEST_CASE(test_calendar_conversion_between_julian_day_and_calendar_date) {
    for (auto&& value : values) {
        ECF_CHECK_EQUAL(ecf::JulianDay(value.first).as_calendar_date().value(), value.second);
        ECF_CHECK_EQUAL(ecf::JulianDay(value.first).as_calendar_date(), ecf::CalendarDate(value.second));
        ECF_CHECK_EQUAL(ecf::JulianDay(value.first), ecf::CalendarDate(value.second).as_julian_day());
        ECF_CHECK_EQUAL(value.first, ecf::CalendarDate(value.second).as_julian_day().value());
    }
}

///
/// @brief Verifies the comparison, day arithmetic and printing of calendar dates, across a change of year, and their
///        comparison with Julian days.
///
ECF_TEST_CASE(test_calendar_date_ctor_and_operations) {
    auto a0 = ecf::CalendarDate(19991231);
    auto a  = ecf::CalendarDate(19991231);
    auto b  = ecf::CalendarDate(20000101);
    auto c  = ecf::CalendarDate(20000102);

    auto x = ecf::JulianDay(2451544);
    auto y = ecf::JulianDay(2451545);
    auto z = ecf::JulianDay(2451546);

    ECF_CHECK(a == a0);
    ECF_CHECK(a == a);
    ECF_CHECK(a != b);
    ECF_CHECK(a != c);
    ECF_CHECK(a < b);
    ECF_CHECK(a <= b);
    ECF_CHECK(b <= b);
    ECF_CHECK(c > b);
    ECF_CHECK(b >= b);
    ECF_CHECK(c >= b);

    ECF_CHECK(a == x.as_calendar_date());
    ECF_CHECK(b == y.as_calendar_date());
    ECF_CHECK(c == z.as_calendar_date());

    ECF_CHECK(a == x);
    ECF_CHECK(b == y);
    ECF_CHECK(c == z);
    ECF_CHECK(a != y);
    ECF_CHECK(b != z);
    ECF_CHECK(c != x);

    ECF_CHECK(a + 1 == b);
    ECF_CHECK(b + 1 == c);
    ECF_CHECK(b - 1 == a);
    ECF_CHECK(c - 1 == b);

    auto aa = a;
    aa += 1;
    ECF_CHECK(aa == b);
    auto bb = b;
    bb -= 1;
    ECF_CHECK(bb == a);

    std::ostringstream ss;
    ss << a;
    ECF_CHECK_EQUAL(ss.str(), "19991231");
}

///
/// @brief Verifies the comparison, day arithmetic and printing of Julian days, and their comparison with calendar
///        dates.
///
ECF_TEST_CASE(test_julian_date_ctor_and_operations) {
    auto a0 = ecf::JulianDay(2451544);
    auto a  = ecf::JulianDay(2451544);
    auto b  = ecf::JulianDay(2451545);
    auto c  = ecf::JulianDay(2451546);

    auto x = ecf::CalendarDate(19991231);
    auto y = ecf::CalendarDate(20000101);
    auto z = ecf::CalendarDate(20000102);

    ECF_CHECK(a == a0);
    ECF_CHECK(a == a);
    ECF_CHECK(a != b);
    ECF_CHECK(a != c);
    ECF_CHECK(a < b);
    ECF_CHECK(a <= b);
    ECF_CHECK(b <= b);
    ECF_CHECK(c > b);
    ECF_CHECK(b >= b);
    ECF_CHECK(c >= b);

    ECF_CHECK(a == x.as_julian_day());
    ECF_CHECK(b == y.as_julian_day());
    ECF_CHECK(c == z.as_julian_day());

    ECF_CHECK(a == x);
    ECF_CHECK(b == y);
    ECF_CHECK(c == z);
    ECF_CHECK(a != y);
    ECF_CHECK(b != z);
    ECF_CHECK(c != x);

    ECF_CHECK(a + 1 == b);
    ECF_CHECK(b + 1 == c);
    ECF_CHECK(b - 1 == a);
    ECF_CHECK(c - 1 == b);

    auto aa = a;
    aa += 1;
    ECF_CHECK(aa == b);
    auto bb = b;
    bb -= 1;
    ECF_CHECK(bb == a);

    std::ostringstream ss;
    ss << a;
    ECF_CHECK_EQUAL(ss.str(), "2451544");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Calendar)

///
/// @brief Verifies that a default calendar is not hybrid, that initialisation sets its clock type and date, and that
///        copy and assignment keep both.
///
ECF_TEST_CASE(test_calendar_ctor_and_operations) {
    auto a = ecf::Calendar();
    ECF_CHECK(!a.hybrid());

    auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
    a.init(base, Calendar::HYBRID);
    ECF_CHECK(a.hybrid());
    ECF_CHECK(a.year() == 2000);
    ECF_CHECK(a.month() == 1);
    ECF_CHECK(a.day_of_month() == 1);
    ECF_CHECK_EQUAL(a.begin_time(), a.begin_time());

    auto b = a;
    ECF_CHECK(b.hybrid());
    ECF_CHECK(b.year() == 2000);
    ECF_CHECK(b.month() == 1);
    ECF_CHECK(b.day_of_month() == 1);

    auto c = ecf::Calendar();
    c      = a;
    ECF_CHECK(c.hybrid());
    ECF_CHECK(c.year() == 2000);
    ECF_CHECK(c.month() == 1);
    ECF_CHECK(c.day_of_month() == 1);
}

///
/// @brief Verifies that two calendars differ when their clock type, initial time or duration differs, and after one of
///        them is updated.
///
ECF_TEST_CASE(test_calendar_equality) {
    auto a     = ecf::Calendar();
    auto base0 = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
    a.init(base0, Calendar::REAL);

    { // ecf::Calendar::ctype_
        auto x    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
        x.init(base, Calendar::HYBRID);
        ECF_CHECK(!(x == a));
    }

    { // ecf::Calendar::initTime_
        auto x    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 2));
        x.init(base, Calendar::REAL);
        ECF_CHECK(!(x == a));
    }
    { // ecf::Calendar::suiteTime_
        auto x    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
        x.init(base, Calendar::REAL);
        auto now      = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 2));
        auto interval = boost::posix_time::minutes(1);
        x.update(ecf::CalendarUpdateParams(now, interval, false, true));
        ECF_CHECK(!(x == a));
    }
    { // ecf::Calendar::duration_
        auto x    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
        x.init(base, Calendar::REAL);
        auto now = boost::posix_time::second_clock::universal_time() + boost::posix_time::minutes(1);
        x.update_duration_only(now);
        ECF_CHECK(!(x == a));
    }
    { // ecf::Calendar::dayChanged_ (interval < 60 seconds)
        auto x    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
        x.init(base, Calendar::REAL);
        auto now      = boost::posix_time::second_clock::universal_time() + boost::posix_time::hours(24);
        auto interval = boost::posix_time::seconds(30);
        x.update(ecf::CalendarUpdateParams(now, interval, false));
        ECF_CHECK(!(x == a));
    }
    { // ecf::Calendar::dayChanged_ (interval >= 60 seconds)
        auto x    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(2000, 1, 1));
        x.init(base, Calendar::REAL);
        auto now      = boost::posix_time::second_clock::universal_time() + boost::posix_time::hours(24);
        auto interval = boost::posix_time::minutes(2);
        x.update(ecf::CalendarUpdateParams(now, interval, false));
        ECF_CHECK(!(x == a));
    }
}

///
/// @brief Verifies that an uninitialised calendar is special and returns -1 for the day of the week, day of the year,
///        day of the month, month and year.
///
ECF_TEST_CASE(test_calendar_default_uninitiated_values) {
    {
        auto a = ecf::Calendar();
        auto x = a.day_of_week();
        ECF_CHECK(x == -1);
        ECF_CHECK(a.is_special());
    }
    {
        auto a = ecf::Calendar();
        auto x = a.day_of_year();
        ECF_CHECK(x == -1);
    }
    {
        auto a = ecf::Calendar();
        auto x = a.day_of_month();
        ECF_CHECK(x == -1);
    }
    {
        auto a = ecf::Calendar();
        auto x = a.month();
        ECF_CHECK(x == -1);
    }
    {
        auto a = ecf::Calendar();
        auto x = a.year();
        ECF_CHECK(x == -1);
    }
}

///
/// @brief Verifies that a calendar that was not initialised writes an empty state.
///
ECF_TEST_CASE(test_calendar_default_uninitiated_values_invariants) {
    auto a = ecf::Calendar();
    std::string buffer;
    a.write_state(buffer);
    ECF_CHECK(buffer.empty());
}

///
/// @brief Verifies that a calendar that was not initialised satisfies its invariants, without an error message.
///
ECF_TEST_CASE(test_calendar_default_uninitiated_values_write_state) {
    auto a = ecf::Calendar();
    std::string message;
    ECF_CHECK(a.checkInvariants(message));
    ECF_CHECK(message.empty());
}

///
/// @brief Verifies that the clock type of a calendar can be changed to hybrid and back to real.
///
ECF_TEST_CASE(test_calendar_setting_clock_type) {
    auto a = ecf::Calendar();
    a.set_clock_type(ecf::Calendar::HYBRID);
    ECF_CHECK(a.hybrid());
    a.set_clock_type(ecf::Calendar::REAL);
    ECF_CHECK(!a.hybrid());
}

///
/// @brief Verifies that the texts of the suite time and of the calendar name the correct day, for each day of the week.
///
ECF_TEST_CASE(test_calendar_get_day_of_week) {
    auto generate = [](int year, int month, int day) {
        auto a    = ecf::Calendar();
        auto base = boost::posix_time::ptime(boost::gregorian::date(year, month, day));
        a.init(base, Calendar::HYBRID);
        return a;
    };

    {
        auto a = generate(2000, 1, 2);
        ECF_CHECK(a.suite_time_str().find("SUNDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("SUNDAY") != std::string::npos);
    }
    {
        auto a = generate(2000, 1, 3);
        ECF_CHECK(a.suite_time_str().find("MONDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("MONDAY") != std::string::npos);
    }
    {
        auto a = generate(2000, 1, 4);
        ECF_CHECK(a.suite_time_str().find("TUESDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("TUESDAY") != std::string::npos);
    }
    {
        auto a = generate(2000, 1, 5);
        ECF_CHECK(a.suite_time_str().find("WEDNESDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("WEDNESDAY") != std::string::npos);
    }
    {
        auto a = generate(2000, 1, 6);
        ECF_CHECK(a.suite_time_str().find("THURSDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("THURSDAY") != std::string::npos);
    }
    {
        auto a = generate(2000, 1, 7);
        ECF_CHECK(a.suite_time_str().find("FRIDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("FRIDAY") != std::string::npos);
    }
    {
        auto a = generate(2000, 1, 8);
        ECF_CHECK(a.suite_time_str().find("SATURDAY") != std::string::npos);
        ECF_CHECK(a.toString().find("SATURDAY") != std::string::npos);
    }
}

///
/// @brief Verifies that a default Boost ptime is special and not a date time, but not an infinity.
///
ECF_TEST_CASE(test_calendar_default_ptime) {
    boost::posix_time::ptime time;
    ECF_CHECKM(time.is_special(), "Default ptime is special");
    ECF_CHECKM(time.is_not_a_date_time(), "Default ptime is_not_a_date_time");
    ECF_CHECKM(!time.is_infinity(), "Expected Default ptime not is_infinity");
    ECF_CHECKM(!time.is_pos_infinity(), "Expected default ptime not is_pos_infinity");
    ECF_CHECKM(!time.is_neg_infinity(), "Expected default ptime not is_neg_infinity");
}

///
/// @brief Verifies that a calendar restored from its written state equals the original, both after initialisation and
///        after an update.
///
ECF_TEST_CASE(test_calendar_state_parsing) {
    Calendar calendar;
    ECF_CHECKM(!calendar.hybrid(), "Default calendar type should be real");

    // init the calendar to 2009, Feb, 10th, then write out the state
    auto theDate = boost::gregorian::date(2009, 2, 10);
    auto time    = boost::posix_time::ptime(theDate, boost::posix_time::hours(23) + boost::posix_time::minutes(59));
    calendar.init(time, Calendar::REAL);
    std::string calendar_state;
    calendar.write_state(calendar_state);

    // read the state, into a different calendar & compare
    std::vector<std::string> lineTokens;
    ecf::algorithm::split_at(lineTokens, calendar_state);
    Calendar calendar2;
    calendar2.read_state(calendar_state, lineTokens);
    ECF_CHECKM(calendar == calendar2,
               {"Calendar should be the same\n", calendar.toString(), "\n", calendar2.toString()});

    // Update calendar.
    calendar.update(boost::posix_time::minutes(2));
    ECF_CHECKM(!(calendar == calendar2), "Calendar should be different");

    // re-compare after reloading state
    lineTokens.clear();
    calendar_state.clear();
    calendar.write_state(calendar_state);

    ecf::algorithm::split_at(lineTokens, calendar_state);
    calendar2.read_state(calendar_state, lineTokens);

    ECF_CHECKM(calendar == calendar2, "Calendar should be the same");
}

///
/// @brief Verifies that initialisation can change a calendar from real to hybrid, and that an update past midnight then
///        does not throw.
///
ECF_TEST_CASE(test_calendar_1) {
    Calendar calendar;
    ECF_CHECKM(!calendar.hybrid(), "Default calendar type should be real");

    // init the calendar to 2009, Feb, 10th,  15 minutes past midnight
    auto theDate = boost::gregorian::date(2009, 2, 10);
    auto time    = boost::posix_time::ptime(theDate, boost::posix_time::hours(23) + boost::posix_time::minutes(59));
    calendar.init(time, Calendar::HYBRID);
    ECF_CHECKM(calendar.hybrid(), "init failed to reset calendar type");

    calendar.update(boost::posix_time::minutes(2));
}

///
/// @brief Verifies that updating a real calendar advances the suite time by the given duration, including into the next
///        day.
///
ECF_TEST_CASE(test_calendar) {
    Calendar calendar;
    ECF_CHECKM(!calendar.hybrid(), "Default calendar type should be real");

    // init the calendar to 2009, Feb, 10th,  15 minutes past midnight
    auto theDate = boost::gregorian::date(2009, 2, 10);
    auto time    = boost::posix_time::ptime(theDate, boost::posix_time::minutes(15));
    calendar.init(time, Calendar::REAL);
    ECF_CHECKM(!calendar.hybrid(), "Calendar should now be REAL");

    std::string expectedTime = "2009-Feb-10 00:15:00";
    std::string actualTime   = to_simple_string(calendar.suiteTime());
    ECF_CHECKM(actualTime == expectedTime, {"Expected '", expectedTime, "' but found ", actualTime});

    auto td = boost::posix_time::hours(1) + boost::posix_time::minutes(10);
    calendar.update(td);
    expectedTime = "2009-Feb-10 01:25:00";
    actualTime   = to_simple_string(calendar.suiteTime());
    ECF_CHECKM(actualTime == expectedTime, {"Expected '", expectedTime, "' but found ", actualTime});

    // Increment by 24 hours
    calendar.update(boost::posix_time::hours(24));
    expectedTime = "2009-Feb-11 01:25:00";
    actualTime   = to_simple_string(calendar.suiteTime());
    ECF_CHECKM(actualTime == expectedTime, {"Expected '", expectedTime, "' but found ", actualTime});
}

///
/// @brief Verifies that a relative hourly time series is free from 10:00 to 20:00 inclusive and is blocked at every
///        other whole hour from 01:00 to 23:00.
///
ECF_TEST_CASE(test_calendar_time_series_relative) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);

    std::string expectedTime = "2010-Feb-10 00:00:00";
    std::string actualTime   = to_simple_string(calendar.suiteTime());
    ECF_CHECKM(actualTime == expectedTime, {"Expected '", expectedTime, "' but found ", actualTime});

    // Create a test when we can match a time series. Need to sync hour with suite time
    // at hour 1, suite time should also be 01:00, for test to work
    //
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr    1:00
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0), true /*relative*/);

    for (int hour = 1; hour < 24; hour++) {
        // Update calendar every hour, then see we can match time series, *RELATIVE* to suite start
        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(1)));
        timeSeries.calendarChanged(calendar);

        if (hour >= timeSeries.start().hour() && hour <= timeSeries.finish().hour()) {
            ECF_CHECKM(timeSeries.isFree(calendar), {"Calendar should match relative time series at hour ", hour});
        }
        else {
            ECF_CHECKM(!timeSeries.isFree(calendar), {"Calendar should NOT match relative time series at hour ", hour});
        }
    }
}

///
/// @brief Verifies that a relative time series with a 15 minute increment is free only on its slots, from start to
///        finish, when a hybrid calendar advances minute by minute.
///
ECF_TEST_CASE(test_calendar_time_series_relative_complex) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);

    // Create a test when we can match a time series
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr   00:15
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(0, 15), true /*relative*/);

    for (int hour = 0; hour < 24; hour++) {
        for (int minute = 0; minute < 60; minute++) {

            // Update calendar every hour, then see we can match time series, *RELATIVE* to suite start
            calendar.update(boost::posix_time::minutes(1));
            timeSeries.calendarChanged(calendar);

            tm suiteTm = to_tm(calendar.suiteTime());

            bool matches = timeSeries.isFree(calendar);

            bool intersects =
                (suiteTm.tm_hour >= timeSeries.start().hour() && suiteTm.tm_hour <= timeSeries.finish().hour() &&
                 (suiteTm.tm_min == 0 || suiteTm.tm_min % timeSeries.incr().minute() == 0));
            // Ovoid overshooting past end of series
            bool boundaryOk = true;
            if (suiteTm.tm_hour == timeSeries.finish().hour()) {
                boundaryOk = (suiteTm.tm_min <= timeSeries.finish().minute());
            }

            if (intersects && boundaryOk) {
                ECF_CHECKM(matches,
                           {"Calendar should match relative time series at ",
                            suiteTm.tm_hour,
                            ecf::string_constants::colon,
                            suiteTm.tm_min,
                            " suite time = ",
                            to_simple_string(calendar.suiteTime())});
                if (!matches) {
                    ECF_TEST_ERR("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
                                                     << " timeSeries.start().hour() " << timeSeries.start().hour()
                                                     << " timeSeries.start().minute() " << timeSeries.start().minute()
                                                     << " timeSeries.finish().hour() " << timeSeries.finish().hour()
                                                     << " timeSeries.finish().minute() " << timeSeries.finish().minute()
                                                     << " suiteTm.tm_min % 15 = " << suiteTm.tm_min % 15);
                }
            }
            else {
                ECF_CHECKM(!matches,
                           {"Calendar should NOT match relative time series at ",
                            suiteTm.tm_hour,
                            ecf::string_constants::colon,
                            suiteTm.tm_min,
                            " suite time = ",
                            to_simple_string(calendar.suiteTime())});

                if (matches) {
                    ECF_TEST_ERR("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
                                                     << " timeSeries.start().hour() " << timeSeries.start().hour()
                                                     << " timeSeries.start().minute() " << timeSeries.start().minute()
                                                     << " timeSeries.finish().hour() " << timeSeries.finish().hour()
                                                     << " timeSeries.finish().minute() " << timeSeries.finish().minute()
                                                     << " suiteTm.tm_min % 15 = " << suiteTm.tm_min % 15);
                }
            }
        }
    }
}

///
/// @brief Verifies that an hourly time series that is not relative is free at each hour from its start to its finish,
///        with a real calendar.
///
ECF_TEST_CASE(test_calendar_time_series_real) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::REAL);

    std::string expectedTime = "2010-Feb-10 00:00:00";
    std::string actualTime   = to_simple_string(calendar.suiteTime());
    ECF_CHECKM(actualTime == expectedTime, {"Expected '", expectedTime, "' but found ", actualTime});

    // Create a test when we can match a time series
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr    1:00
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0));

    for (int hour = 1; hour < 24; hour++) {
        // Update calendar every hour, then see we can match time series, in REAL
        // Update will set the local time from the computers system clock, however
        // for testing this will need to be overridden below.
        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(1)));

        if (hour >= timeSeries.start().hour() && hour <= timeSeries.finish().hour()) {
            ECF_CHECKM(timeSeries.isFree(calendar), {"Calendar should match time series at hour ", hour});
        }
        else {
            ECF_CHECKM(!timeSeries.isFree(calendar), {"Calendar should NOT match time series at hour ", hour});
        }
    }
}

///
/// @brief Verifies that a time series with a 15 minute increment that is not relative is free only on its slots, when a
///        real calendar advances minute by minute.
///
ECF_TEST_CASE(test_calendar_time_series_real_complex) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::REAL);

    // Create a test when we can match a time series
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr   00:15
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(0, 15));

    for (int hour = 0; hour < 24; hour++) {
        for (int minute = 0; minute < 60; minute++) {

            // Update calendar every minute, then see we can match time series, *RELATIVE* to suite start
            calendar.update(boost::posix_time::minutes(1));

            tm suiteTm = to_tm(calendar.suiteTime());

            bool matches = timeSeries.isFree(calendar);

            bool intersects =
                (suiteTm.tm_hour >= timeSeries.start().hour() && suiteTm.tm_hour <= timeSeries.finish().hour() &&
                 (suiteTm.tm_min == 0 || suiteTm.tm_min % timeSeries.incr().minute() == 0));
            // Ovoid overshooting past end of series
            bool boundaryOk = true;
            if (suiteTm.tm_hour == timeSeries.finish().hour()) {
                boundaryOk = (suiteTm.tm_min <= timeSeries.finish().minute());
            }

            if (intersects && boundaryOk) {
                ECF_CHECKM(matches,
                           {"Calendar should match relative time series at ",
                            suiteTm.tm_hour,
                            ":",
                            suiteTm.tm_min,
                            " suite time = ",
                            to_simple_string(calendar.suiteTime())});
                if (!matches) {
                    ECF_TEST_ERR("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
                                                     << " timeSeries.start().hour() " << timeSeries.start().hour()
                                                     << " timeSeries.start().minute() " << timeSeries.start().minute()
                                                     << " timeSeries.finish().hour() " << timeSeries.finish().hour()
                                                     << " timeSeries.finish().minute() " << timeSeries.finish().minute()
                                                     << " suiteTm.tm_min % 15 = " << suiteTm.tm_min % 15);
                }
            }
            else {
                ECF_CHECKM(!matches,
                           {"Calendar should NOT match relative time series at ",
                            suiteTm.tm_hour,
                            ":",
                            suiteTm.tm_min,
                            " suite time = ",
                            to_simple_string(calendar.suiteTime())});

                if (matches) {
                    ECF_TEST_ERR("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
                                                     << " timeSeries.start().hour() " << timeSeries.start().hour()
                                                     << " timeSeries.start().minute() " << timeSeries.start().minute()
                                                     << " timeSeries.finish().hour() " << timeSeries.finish().hour()
                                                     << " timeSeries.finish().minute() " << timeSeries.finish().minute()
                                                     << " suiteTm.tm_min % 15 = " << suiteTm.tm_min % 15);
                }
            }
        }
    }
}

///
/// @brief Verifies that a hybrid calendar advances its time but keeps its date, and the cached day, month and year
///        values, during 72 hourly updates.
///
ECF_TEST_CASE(test_calendar_hybrid) {
    // The hybrid calendar should not change the suite date.
    // Test by updating calendar by more than 24 hours

    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);
    ECF_CHECKM(calendar.hybrid(), "calendar type should be hybrid");

    std::string expectedTime = "2010-Feb-10 00:00:00";
    std::string actualTime   = to_simple_string(calendar.suiteTime());
    ECF_CHECKM(actualTime == expectedTime, {"Expected '", expectedTime, "' but found ", actualTime});

    std::string expectedDate = "2010-Feb-10";

    // Check cache is correct
    int expected_day_of_week  = calendar.day_of_week();
    int expected_day_of_year  = calendar.day_of_year();
    int expected_day_of_month = calendar.day_of_month();
    int expected_month        = calendar.month();
    int expected_year         = calendar.year();

    for (int hour = 1; hour < 73; hour++) {
        // Update calendar every hour, for 73 hours
        // the date should be the same, i.e 2009, Feb, 10th

        auto timeBeforeUpdate = calendar.suiteTime();

        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(1)));

        auto timeAfterUpdate = calendar.suiteTime();

        if (hour != 24 && hour != 48 && hour != 72) {
            auto diff = boost::posix_time::time_period(timeBeforeUpdate, timeAfterUpdate);
            auto gap  = diff.length();
            ECF_CHECKM(gap.hours() == 1, {"Expected one hour difference but found ", gap.hours(), " at hour ", hour});
        }

        std::string actualDate = to_simple_string(calendar.suiteTime().date());
        ECF_CHECKM(actualDate == expectedDate,
                   {"Expected '", expectedDate, "' but found ", actualDate, " at hour ", hour});

        // check cache ECFLOW-458
        int actual_day_of_week  = calendar.day_of_week();
        int actual_day_of_year  = calendar.day_of_year();
        int actual_day_of_month = calendar.day_of_month();
        int actual_month        = calendar.month();
        int actual_year         = calendar.year();
        ECF_CHECKM(
            actual_day_of_week == expected_day_of_week,
            {"Expected day of week '", expected_day_of_week, "' but found ", actual_day_of_week, " at hour ", hour});
        ECF_CHECKM(
            actual_day_of_year == expected_day_of_year,
            {"Expected day of year '", expected_day_of_year, "' but found ", actual_day_of_year, " at hour ", hour});
        ECF_CHECKM(
            actual_day_of_month == expected_day_of_month,
            {"Expected day of month '", expected_day_of_month, "' but found ", actual_day_of_month, " at hour ", hour});
        ECF_CHECKM(actual_month == expected_month,
                   {"Expected month '", expected_month, "' but found ", actual_month, " at hour ", hour});
        ECF_CHECKM(actual_year == expected_year,
                   {"Expected year '", expected_year, "' but found ", actual_year, " at hour ", hour});
    }
}

///
/// @brief Verifies that a real calendar reports a day change only at midnight, when the cached days of the week, month
///        and year advance by one.
///
ECF_TEST_CASE(test_day_changed_for_real) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::REAL);
    ECF_CHECKM(!calendar.hybrid(), "calendar type should be real");

    // Check cache is correct
    int expected_day_of_week  = calendar.day_of_week();
    int expected_day_of_year  = calendar.day_of_year();
    int expected_day_of_month = calendar.day_of_month();

    for (int hour = 1; hour < 73; hour++) {
        // Update calendar every hour, for 72 hours
        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(1)));

        if (hour == 24 || hour == 48 || hour == 72) {
            ECF_CHECKM(calendar.dayChanged(),
                       {"Expected day change at hour ", hour, " calendar ", calendar.toString()});
            expected_day_of_week++;
            expected_day_of_year++;
            expected_day_of_month++;
        }
        else {
            ECF_CHECKM(!calendar.dayChanged(),
                       {"Un-Expected day change at hour ", hour, " calendar ", calendar.toString()});
        }

        // check cache ECFLOW-458
        int actual_day_of_week  = calendar.day_of_week();
        int actual_day_of_year  = calendar.day_of_year();
        int actual_day_of_month = calendar.day_of_month();
        ECF_CHECKM(
            actual_day_of_week == expected_day_of_week,
            {"Expected day of week '", expected_day_of_week, "' but found ", actual_day_of_week, " at hour ", hour});
        ECF_CHECKM(
            actual_day_of_year == expected_day_of_year,
            {"Expected day of year '", expected_day_of_year, "' but found ", actual_day_of_year, " at hour ", hour});
        ECF_CHECKM(
            actual_day_of_month == expected_day_of_month,
            {"Expected day of month '", expected_day_of_month, "' but found ", actual_day_of_month, " at hour ", hour});
    }
}

///
/// @brief Verifies that a hybrid calendar reports a day change every 24 hours, while its date and the cached days of
///        the week, month and year stay the same.
///
ECF_TEST_CASE(test_day_changed_for_hybrid) {
    // init the calendar
    Calendar calendar; // default clock is real
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2015, 10, 31), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);
    ECF_CHECKM(calendar.hybrid(), "calendar type should be hybrid");

    // HYBRID calendars allow for day change but not date.
    std::string expected_date = to_simple_string(calendar.date());

    // Check cache is correct
    int expected_day_of_week  = calendar.day_of_week();
    int expected_day_of_year  = calendar.day_of_year();
    int expected_day_of_month = calendar.day_of_month();

    for (int hour = 1; hour < 73; hour++) {
        // Update calendar every hour, for 72 hours
        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(1)));

        ECF_CHECKM(expected_date == to_simple_string(calendar.date()),
                   {"Unexpected date change for hybrid calendar at hour ", hour});

        // Day should change even for hybrid calendar,
        if (hour == 24 || hour == 48 || hour == 72) {
            ECF_CHECKM(calendar.dayChanged(),
                       {"Expected day change at hour ", hour, " calendar ", calendar.toString()});
        }
        else {
            ECF_CHECKM(!calendar.dayChanged(),
                       {"Un-Expected day change at hour ", hour, " calendar ", calendar.toString()});
        }

        // check cache ECFLOW-458
        int actual_day_of_week  = calendar.day_of_week();
        int actual_day_of_year  = calendar.day_of_year();
        int actual_day_of_month = calendar.day_of_month();
        ECF_CHECKM(
            actual_day_of_week == expected_day_of_week,
            {"Expected day of week '", expected_day_of_week, "' but found ", actual_day_of_week, " at hour ", hour});
        ECF_CHECKM(
            actual_day_of_year == expected_day_of_year,
            {"Expected day of year '", expected_day_of_year, "' but found ", actual_day_of_year, " at hour ", hour});
        ECF_CHECKM(
            actual_day_of_month == expected_day_of_month,
            {"Expected day of month '", expected_day_of_month, "' but found ", actual_day_of_month, " at hour ", hour});
    }
}

///
/// @brief Verifies that CalendarDate and Boost give the same Julian day for each of the 365 days of 2017.
///
ECF_TEST_CASE(test_calendar_julian) {
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2017, 1, 1), boost::posix_time::minutes(0)),
                  Calendar::REAL);
    ECF_CHECKM(!calendar.hybrid(), "calendar type should be real");

    int days = 0;
    while (calendar.year() != 2018) {

        auto cal_date     = calendar.date();
        long boost_julian = cal_date.julian_day();

        std::string iso_string = to_iso_string(cal_date);
        auto date_as_long      = ecf::convert_to<long>(iso_string);
        long ecmwf_julian      = ecf::CalendarDate(date_as_long).as_julian_day().value();

        ECF_CHECKM(boost_julian == ecmwf_julian,
                   {"boost julian ", boost_julian, " != ecmwf julian ", ecmwf_julian, " for ", iso_string});

        // Update calendar every day for a year
        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(24)));
        days++;
    }
    ECF_CHECKM(days == 365, {"expected 365 days but found ", days});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
