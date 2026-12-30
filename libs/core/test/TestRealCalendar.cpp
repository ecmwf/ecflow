// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/TimeSeries.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_RealCalendar)

///
/// @brief Verifies that a real calendar advances its suite time and its duration by the time elapsed between updates,
///        also past midnight.
///
ECF_TEST_CASE(test_REAL_calendar) {
    // init the calendar to 2009, Feb, 10th,
    auto theDate = boost::gregorian::date(2009, 2, 10);
    auto time    = boost::posix_time::ptime(theDate, boost::posix_time::hours(22) + boost::posix_time::minutes(10));

    Calendar calendar;
    calendar.init(time, Calendar::REAL);

    // record the time for the test
    auto theSuiteTime = calendar.suiteTime();
    auto theDuration  = calendar.duration();

    // Take time now and add 2 minutes, use this to update calendar by 2 minutes
    auto time_now = Calendar::second_clock_time();
    time_now += boost::posix_time::minutes(2);
    theSuiteTime += boost::posix_time::minutes(2);
    theDuration += boost::posix_time::minutes(2);

    calendar.update(time_now);

    ECF_CHECKM(calendar.suiteTime() == theSuiteTime,
               {" Expected ", to_simple_string(theSuiteTime), " but found ", to_simple_string(calendar.suiteTime())});
    ECF_CHECKM(calendar.duration() == theDuration,
               {" Expected ", to_simple_string(theDuration), " but found ", to_simple_string(calendar.duration())});

    time_now += boost::posix_time::hours(24);
    theSuiteTime += boost::posix_time::hours(24);
    theDuration += boost::posix_time::hours(24);

    calendar.update(time_now);

    ECF_CHECKM(calendar.suiteTime() == theSuiteTime,
               {" Expected ", to_simple_string(theSuiteTime), " but found ", to_simple_string(calendar.suiteTime())});
    ECF_CHECKM(calendar.duration() == theDuration,
               {" Expected ", to_simple_string(theDuration), " but found ", to_simple_string(calendar.duration())});
}

///
/// @brief Verifies that a relative time series with a 15-minute increment is free only at its slots, during one day of
///        a hybrid calendar.
///
ECF_TEST_CASE(test_REAL_calendar_time_series_relative_complex) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);

    // Create a test when we can match a time series
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr   00:15
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(0, 15), true /*relative*/);

    auto time_now = Calendar::second_clock_time();

    for (int hour = 0; hour < 24; hour++) {
        for (int minute = 0; minute < 60; minute++) {

            // Update calendar every hour, then see we can match time series, *RELATIVE* to suite start
            time_now += boost::posix_time::minutes(1);

            calendar.update(time_now);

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
                            ":",
                            suiteTm.tm_min,
                            " suite time = ",
                            to_simple_string(calendar.suiteTime())});
                if (!matches) {
                    ECF_TEST_DBG("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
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
                    ECF_TEST_DBG("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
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
/// @brief Verifies that a time series with a one-hour increment is free at each hour from its start to its finish, and
///        at no other hour of a real calendar.
///
ECF_TEST_CASE(test_REAL_calendar_time_series) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::REAL);

    // Create a test when we can match a time series
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr    1:00
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0));

    auto time_now = Calendar::second_clock_time();

    for (int hour = 1; hour < 24; hour++) {
        // Update calendar every hour, then see we can match time series, in REAL
        // Update will set the local time from the computers system clock, however
        // for testing this will need to be overridden below.

        time_now += boost::posix_time::hours(1);

        calendar.update(time_now);

        if (hour >= timeSeries.start().hour() && hour <= timeSeries.finish().hour()) {
            ECF_CHECKM(timeSeries.isFree(calendar), {"Calendar should match time series at hour ", hour});
        }
        else {
            ECF_CHECKM(!timeSeries.isFree(calendar), {"Calendar should NOT match time series at hour ", hour});
        }
    }
}

///
/// @brief Verifies that a time series with a 15-minute increment is free only at its slots, during one day of a real
///        calendar updated every minute.
///
ECF_TEST_CASE(test_REAL_calendar_time_series_complex) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::REAL);

    // Create a test when we can match a time series
    // Create the time series: start  10:00
    //                         finish 20:00
    //                         incr   00:15
    TimeSeries timeSeries(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(0, 15));

    auto time_now = Calendar::second_clock_time();

    for (int hour = 0; hour < 24; hour++) {
        for (int minute = 0; minute < 60; minute++) {

            // Update calendar every minute, then see we can match time series, *RELATIVE* to suite start
            time_now += boost::posix_time::minutes(1);
            calendar.update(time_now);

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
                    ECF_TEST_DBG("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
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
                    ECF_TEST_DBG("suiteTm.tm_hour =" << suiteTm.tm_hour << " suiteTm.tm_min = " << suiteTm.tm_min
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
/// @brief Verifies that a hybrid calendar keeps its initial date over 59 hourly updates, and that its suite time
///        advances by one hour at each, except at the two midnights, where this is not checked.
///
ECF_TEST_CASE(test_REAL_calendar_hybrid_date) {
    // The hybrid calendar should not change the suite date.
    // Test by updating calendar by more than 24 hours

    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);

    std::string expectedDate = "2010-Feb-10";
    auto time_now            = Calendar::second_clock_time();

    for (int hour = 1; hour < 60; hour++) {
        // Update calendar every hour, for 60 hours
        // the date should be the same, i.e 2009, Feb, 10th

        auto timeBeforeUpdate = calendar.suiteTime();

        time_now += boost::posix_time::hours(1);

        calendar.update(time_now);

        auto timeAfterUpdate = calendar.suiteTime();

        if (hour != 24 && hour != 48) {
            auto diff = boost::posix_time::time_period(timeBeforeUpdate, timeAfterUpdate);
            auto gap  = diff.length();
            ECF_CHECKM(gap.hours() == 1, {"Expected one hour difference but found ", gap.hours(), " at hour ", hour});
        }

        std::string actualDate = to_simple_string(calendar.suiteTime().date());
        ECF_CHECKM(actualDate == expectedDate,
                   {"Expected '", expectedDate, "' but found ", actualDate, " at hour ", hour});
    }
}

///
/// @brief Verifies that a real calendar updated every hour reports a change of day only at each midnight, over three
///        days.
///
ECF_TEST_CASE(test_REAL_day_changed) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::REAL);
    ECF_CHECKM(!calendar.hybrid(), "calendar type should be real");

    auto time_now = Calendar::second_clock_time();

    for (int hour = 1; hour < 73; hour++) {
        // Update calendar every hour, for 72 hours

        time_now += boost::posix_time::hours(1);

        calendar.update(time_now);

        if (hour == 24 || hour == 48 || hour == 72) {
            ECF_CHECKM(calendar.dayChanged(),
                       {"Expected day change at hour ", hour, " calendar ", calendar.toString()});
        }
        else {
            ECF_CHECKM(!calendar.dayChanged(),
                       {"Un-Expected day change at hour ", hour, " calendar ", calendar.toString()});
        }
    }
}

///
/// @brief Verifies that a hybrid calendar reports a change of day at each midnight, over three days, although its date
///        stays the same.
///
ECF_TEST_CASE(test_REAL_day_changed_for_hybrid) {
    // init the calendar to 2009, Feb, 10th,  0 minutes past midnight
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2010, 2, 10), boost::posix_time::minutes(0)),
                  Calendar::HYBRID);
    ECF_CHECKM(calendar.hybrid(), "calendar type should be real");

    // HYBRID calendars allow for day change but not date.
    std::string expected_date = to_simple_string(calendar.date());

    auto time_now = Calendar::second_clock_time();

    for (int hour = 1; hour < 73; hour++) {
        // Update calendar every hour, for 72 hours

        time_now += boost::posix_time::hours(1);
        calendar.update(time_now);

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
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
