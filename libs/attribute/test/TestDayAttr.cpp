// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/attribute/DayAttr.hpp"
#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_DayAttr)

///
/// @brief Verifies that a day attribute is free only on its day, and that checkForRequeue holds only before that day.
///
ECF_TEST_CASE(test_day_attr) {
    // See TimeAttr.hpp for rules concerning isFree() and checkForReque()
    // test time attr isFree(), and checkForRequeue
    Calendar calendar;
    calendar.init(boost::posix_time::ptime(boost::gregorian::date(2013, 7, 9), boost::posix_time::minutes(0)),
                  Calendar::REAL); // tuesday

    // Represent a day within a week (range 0==Sun to 6==Sat)
    ECF_CHECKM(calendar.day_of_week() == 2, {" Expected tuesday(2) but found ", calendar.day_of_week()});

    DayAttr day(DayAttr::WEDNESDAY);
    day.reset(calendar);

    // int day_changed = 0; // after midnight make sure we keep day_changed
    // day_changed = 0;  tuesday
    // day_changed = 1;  wednesday
    // day_changed = 3;  thursday
    for (int m = 1; m < 96; m++) {
        calendar.update(boost::posix_time::time_duration(boost::posix_time::hours(1)));
        // if (calendar.dayChanged())
        //     day_changed++;

        day.calendarChanged(calendar);

        if (day.date() < calendar.date()) {
            ECF_CHECKM(!day.isFree(calendar), {day.toString(), " is free should fail at day ", calendar.day_of_week()});
            ECF_CHECKM(
                !day.checkForRequeue(calendar),
                {day.toString(), " checkForRequeue should return false for a single day ", calendar.day_of_week()});
        }
        else if (day.date() == calendar.date()) {
            ECF_CHECKM(day.isFree(calendar), {day.toString(), " is free should pass at day ", calendar.day_of_week()});
            ECF_CHECKM(!day.checkForRequeue(calendar),
                       {day.toString(), " checkForRequeue should fail at ", calendar.day_of_week()});
        }
        else {
            ECF_CHECKM(day.date() > calendar.date(), "");
            ECF_CHECKM(!day.isFree(calendar), {day.toString(), " is free should pass at day ", calendar.day_of_week()});
            ECF_CHECKM(day.checkForRequeue(calendar),
                       {day.toString(), " checkForRequeue should fail at ", calendar.day_of_week()});
        }
    }
}

///
/// @brief Verifies that a day attribute is Sunday by default, takes the day given as a value or by name, and starts not
///        free with state change number zero.
///
ECF_TEST_CASE(test_day_attr_constructor) {
    {
        DayAttr day;
        ECF_CHECKM(day.day() == DayAttr::SUNDAY, "");
        ECF_CHECKM(day.state_change_no() == 0, "");
        ECF_CHECKM(day.isSetFree() == false, "");
    }
    {
        DayAttr day(DayAttr::WEDNESDAY);
        ECF_CHECKM(day.day() == DayAttr::WEDNESDAY, "");
        ECF_CHECKM(day.state_change_no() == 0, "");
        ECF_CHECKM(day.isSetFree() == false, "");
    }
    {
        DayAttr day("monday");
        ECF_CHECKM(day.day() == DayAttr::MONDAY, "");
        ECF_CHECKM(day.state_change_no() == 0, "");
        ECF_CHECKM(day.isSetFree() == false, "");
    }
}

static DayAttr print_and_parse_attr(DayAttr& day) {

    std::string output;
    ecf::write_t(output, day, PrintStyle::MIGRATE);
    output.erase(output.begin() + output.size() - 1); // remove trailing newline

    std::vector<std::string> tokens;
    ecf::algorithm::split_at(tokens, output);

    return DayAttr::create(tokens, true /*read state*/);
}

///
/// @brief Verifies that a day attribute, free or not, built from a day of the week or from a date, is unchanged after
///        being written with its state and parsed back.
///
ECF_TEST_CASE(test_day_parsing) {
    {
        DayAttr day(DayAttr::WEDNESDAY);
        day.setFree();
        DayAttr parsed_day = print_and_parse_attr(day);

        ECF_CHECKM(day == parsed_day, {"Parse failed expected ", day.dump(), " but found ", parsed_day.dump()});
    }
    {
        DayAttr day(DayAttr::WEDNESDAY);
        day.setFree();
        DayAttr parsed_day = print_and_parse_attr(day);

        ECF_CHECKM(day == parsed_day, {"Parse failed expected ", day.dump(), " but found ", parsed_day.dump()});
    }
    {
        DayAttr day(DayAttr::WEDNESDAY);
        DayAttr parsed_day = print_and_parse_attr(day);

        ECF_CHECKM(day == parsed_day, {"Parse failed expected ", day.dump(), " but found ", parsed_day.dump()});
    }
    {
        Calendar calendar;
        calendar.init(boost::posix_time::ptime(boost::gregorian::date(2020, 6, 26), boost::posix_time::minutes(0)),
                      Calendar::REAL); // friday

        DayAttr day(calendar.date());

        DayAttr parsed_day = print_and_parse_attr(day);
        ECF_CHECKM(day == parsed_day, {"Parse failed expected ", day.dump(), " but found ", parsed_day.dump()});
    }
    {
        Calendar c;
        c.init(boost::posix_time::ptime(boost::gregorian::date(2020, 6, 26), boost::posix_time::minutes(0)),
               Calendar::REAL); // friday

        auto one_day  = boost::gregorian::date_duration(1);
        auto next_day = c.date(); // todays date

        for (int i = 0; i < 7; i++) {
            next_day += one_day;

            DayAttr day(next_day);
            DayAttr parsed_day = print_and_parse_attr(day);
            ECF_CHECKM(day == parsed_day, {"Parse failed expected ", day.dump(), " but found ", parsed_day.dump()});
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
