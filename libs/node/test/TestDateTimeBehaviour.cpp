// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <ctime>
#include <iomanip>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

//
// The tests in this file fix the behaviour related to dates and times that is visible outside ecFlow: texts that are
// stored, exchanged or shown. They use only text and numbers, and name no type of ecFlow or of Boost for dates and
// times, so that they do not depend on the types used by the implementation.
//
// Unless stated otherwise, the time of a suite is set by loading its calendar from the text of a checkpoint. Three
// tests read the clock of the machine instead, because the code that they cover reads it: the start of a suite without
// a date, the catch-up to the real time, and the pruning of the edit history.
//

namespace {

///
/// @brief The time used by the tests, unless stated otherwise: a Monday, the 198th day of a leap year.
///
const std::string monday = "2012-Jul-16 16:19:35";

///
/// @brief Returns the calendar line of a checkpoint, for a suite started at the given time.
///
/// @param[in] time The date and time of the suite, as `YYYY-Mon-DD HH:MM:SS`.
/// @return The line, without indentation.
///
std::string calendar_at(const std::string& time) {
    return "calendar initTime:" + time + " suiteTime:" + time + " duration:00:00:00 initLocalTime:" + time +
           " lastTime:" + time + " calendarIncrement:00:01:00";
}

///
/// @brief Returns the text of a time in UTC.
///
/// @param[in] time The time, in seconds since 1970.
/// @param[in] format The format, as for std::put_time.
/// @return The text.
///
std::string text_of(std::time_t time, const char* format) {
    std::tm parts{};
    gmtime_r(&time, &parts);
    std::ostringstream os;
    os << std::put_time(&parts, format);
    return os.str();
}

///
/// @brief Returns the text of a checkpoint with the suite `/s`, already begun, and the task `/s/t`.
///
/// @param[in] calendar The calendar line of the suite.
/// @param[in] attributes The lines of the attributes of the task.
/// @param[in] task_state The state written after the name of the task.
/// @return The text of the checkpoint.
///
std::string checkpoint(const std::string& calendar,
                       const std::string& attributes = "",
                       const std::string& task_state = "state:queued") {
    return "#5.0.0\n"
           "defs_state MIGRATE state>:queued cal_count:0\n"
           "suite s # begun:1 state:queued\n" +
           calendar + "\n" + "task t # " + task_state + "\n" + attributes + "\nendsuite\n# enddef\n";
}

///
/// @brief Loads a checkpoint, which is required to be valid.
///
/// @param[out] defs The definitions to load into.
/// @param[in] text The text of the checkpoint.
///
void load(Defs& defs, const std::string& text) {
    std::string error, warning;
    ECF_REQUIREM(defs.restore_from_string(text, error, warning), {"Unable to load: ", error, "\n", text});
}

///
/// @brief Returns the lines of the checkpoint of some definitions that contain a text, without indentation.
///
/// @param[in] defs The definitions.
/// @param[in] text The text to look for.
/// @return The matching lines, each one followed by a new line.
///
std::string saved_lines(const Defs& defs, const std::string& text) {
    std::istringstream in(ecf::as_string(defs, PrintStyle::MIGRATE));
    std::string line, found;
    while (std::getline(in, line)) {
        if (line.find(text) != std::string::npos) {
            found += line.substr(line.find_first_not_of(' ')) + "\n";
        }
    }
    return found;
}

///
/// @brief Returns a JSON text without its layout, keeping the only space that is part of a date and time.
///
/// @param[in] json The text.
/// @return The text without new lines, and without a space next to a brace, a bracket, a colon or a comma.
///
std::string compact(const std::string& json) {
    return std::regex_replace(json, std::regex(R"(\s*([{}\[\]:,])\s+|\s+([{}\[\]])|\n)"), "$1$2");
}

///
/// @brief Returns the reasons that hold the task `/s/t`, for a time and some attributes.
///
/// @param[in] time The date and time of the suite.
/// @param[in] attributes The lines of the attributes of the task.
/// @return The reasons, separated by a new line, without the leading path and state of the task.
///
std::string why(const std::string& time, const std::string& attributes) {
    Defs defs;
    load(defs, checkpoint(calendar_at(time), attributes));
    std::vector<std::string> reasons;
    defs.findAbsNode("/s/t")->top_down_why(reasons);

    const std::string prefix = "TASK /s/t(queued) ";
    std::string all;
    for (const auto& reason : reasons) {
        all += all.empty() ? "" : "\n";
        all += reason.rfind(prefix, 0) == 0 ? reason.substr(prefix.size()) : reason;
    }
    return all;
}

///
/// @brief Returns the generated variables of the suite `/s` that depend on the time.
///
/// @param[in] time The date and time of the suite.
/// @return The variables as `NAME=value`, separated by a space.
///
std::string suite_variables(const std::string& time) {
    Defs defs;
    load(defs, checkpoint(calendar_at(time)));
    auto suite = defs.findSuite("s");
    suite->update_generated_variables();

    std::string all;
    for (const char* name : {"ECF_DATE",
                             "YYYY",
                             "DOW",
                             "DOY",
                             "DATE",
                             "DAY",
                             "DD",
                             "MM",
                             "MONTH",
                             "ECF_CLOCK",
                             "ECF_TIME",
                             "ECF_JULIAN",
                             "TIME"}) {
        all += all.empty() ? "" : " ";
        all += std::string(name) + "=" + suite->findGenVariable(name).value();
    }
    return all;
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_DateTimeBehaviour)

///
/// @brief Verifies that the calendar of a suite is written to a checkpoint exactly as it was read, for every month, the
///        first and last years, fractions of a second and a negative increment.
///
ECF_TEST_CASE(test_calendar_in_checkpoint_is_written_as_it_was_read) {
    const std::vector<std::string> calendars = {
        calendar_at(monday),
        // Every month name, in English
        calendar_at("2012-Jan-01 00:00:00"),
        calendar_at("2012-Feb-29 23:59:59"),
        calendar_at("2012-Mar-31 00:00:01"),
        calendar_at("2012-Apr-30 01:00:00"),
        calendar_at("2012-May-05 05:05:05"),
        calendar_at("2012-Jun-09 09:09:09"),
        calendar_at("2012-Aug-10 10:10:10"),
        calendar_at("2012-Sep-11 11:11:11"),
        calendar_at("2012-Oct-12 12:12:12"),
        calendar_at("2012-Nov-13 13:13:13"),
        calendar_at("2012-Dec-31 23:59:59"),
        // First and last years
        calendar_at("1400-Jan-01 00:00:00"),
        calendar_at("9999-Dec-31 23:59:59"),
        // Five different times, a duration above one day, and a change of day
        "calendar initTime:2009-Oct-12 00:00:00 suiteTime:2010-Nov-21 23:35:07 duration:9743:35:07"
        " initLocalTime:2026-Jul-09 09:11:11 lastTime:2027-Aug-19 08:46:18 calendarIncrement:01:00:00 dayChanged:1",
        // Fractions of a second, always with six digits
        "calendar initTime:2012-Jul-16 16:19:35.000001 suiteTime:2012-Jul-16 16:19:35.500000 duration:00:00:00.001082"
        " initLocalTime:2012-Jul-16 16:19:35.123456 lastTime:2012-Jul-16 16:19:35.999999"
        " calendarIncrement:00:00:01.250000",
        // A negative increment, as after a correction of the system clock
        "calendar initTime:2012-Jul-16 16:19:35 suiteTime:2012-Jul-16 16:19:35 duration:00:00:00"
        " initLocalTime:2012-Jul-16 16:19:35 lastTime:2012-Jul-16 16:19:35 calendarIncrement:-01:02:03"};

    for (const auto& calendar : calendars) {
        Defs defs;
        load(defs, checkpoint(calendar));
        ECF_CHECK_EQUAL(saved_lines(defs, "calendar "), calendar + "\n");
    }
}

///
/// @brief Verifies that the times of a calendar are read from a checkpoint in several notations, including times beyond
///        the end of the day, and are always written in the same one.
///
ECF_TEST_CASE(test_calendar_in_checkpoint_accepts_other_notations) {
    // The time given, and the time written afterwards
    const std::vector<std::pair<std::string, std::string>> times = {
        {"2012-07-16 16:19:35", "2012-Jul-16 16:19:35"},
        {"2012/7/16 16:19:35", "2012-Jul-16 16:19:35"},
        {"2012-jul-16 16:19:35", "2012-Jul-16 16:19:35"},
        {"2012-July-16 16:19:35", "2012-Jul-16 16:19:35"},
        {"2012-Jul-16 16:19", "2012-Jul-16 16:19:00"},
        {"2012-Jul-16 6:9:5", "2012-Jul-16 06:09:05"},
        {"2012-Jul-16 24:00:00", "2012-Jul-17 00:00:00"},
        {"2012-Dec-31 25:61:61", "2013-Jan-01 02:02:01"},
        {"2012-Jul-16 16:19:35.5", "2012-Jul-16 16:19:35.500000"}};
    for (const auto& [given, written] : times) {
        Defs defs;
        load(defs, checkpoint(calendar_at(given)));
        ECF_CHECK_EQUAL(saved_lines(defs, "calendar "), calendar_at(written) + "\n");
    }
}

///
/// @brief Verifies that a checkpoint is refused, with a message, when a time of its calendar does not exist, is outside
///        the range of years or is not set.
///
ECF_TEST_CASE(test_calendar_in_checkpoint_rejects_invalid_times) {
    for (const std::string time : {"2011-Feb-29 00:00:00",
                                   "2012-Feb-30 00:00:00",
                                   "2012-Apr-31 00:00:00",
                                   "2012-Jul-00 00:00:00",
                                   "2012-Jul-32 00:00:00",
                                   "2012-Xyz-16 00:00:00",
                                   "2012-13-16 00:00:00",
                                   "1399-Dec-31 00:00:00",
                                   "10001-Jan-01 00:00:00",
                                   "not-a-date-time 00:00:00",
                                   "2012-Jul-16 aa:00:00"}) {
        Defs defs;
        std::string error, warning;
        ECF_CHECKM(!defs.restore_from_string(checkpoint(calendar_at(time)), error, warning), {"Accepted: ", time});
        ECF_CHECKM(!error.empty(), {"No message for: ", time});
    }
}

///
/// @brief Verifies the variables that a suite generates from its date and time, including the day of the week, the day
///        of the year and the Julian day, in leap years and at the end of a year.
///
ECF_TEST_CASE(test_generated_variables_of_a_suite) {
    // The time of the suite, and the variables expected
    const std::vector<std::pair<std::string, std::string>> expected = {
        {monday,
         "ECF_DATE=20120716 YYYY=2012 DOW=1 DOY=198 DATE=16.07.2012 DAY=monday DD=16 MM=07 MONTH=july"
         " ECF_CLOCK=monday:july:1:198 ECF_TIME=16:19 ECF_JULIAN=2456125 TIME=1619"},
        {"2012-Dec-31 23:59:59",
         "ECF_DATE=20121231 YYYY=2012 DOW=1 DOY=366 DATE=31.12.2012 DAY=monday DD=31 MM=12 MONTH=december"
         " ECF_CLOCK=monday:december:1:366 ECF_TIME=23:59 ECF_JULIAN=2456293 TIME=2359"},
        {"2000-Jan-01 00:00:00",
         "ECF_DATE=20000101 YYYY=2000 DOW=6 DOY=1 DATE=01.01.2000 DAY=saturday DD=01 MM=01 MONTH=january"
         " ECF_CLOCK=saturday:january:6:1 ECF_TIME=00:00 ECF_JULIAN=2451545 TIME=0000"},
        {"2023-Oct-15 09:05:00",
         "ECF_DATE=20231015 YYYY=2023 DOW=0 DOY=288 DATE=15.10.2023 DAY=sunday DD=15 MM=10 MONTH=october"
         " ECF_CLOCK=sunday:october:0:288 ECF_TIME=09:05 ECF_JULIAN=2460233 TIME=0905"},
        // 1900 is not a leap year
        {"1900-Mar-01 12:00:00",
         "ECF_DATE=19000301 YYYY=1900 DOW=4 DOY=60 DATE=01.03.1900 DAY=thursday DD=01 MM=03 MONTH=march"
         " ECF_CLOCK=thursday:march:4:60 ECF_TIME=12:00 ECF_JULIAN=2415080 TIME=1200"}};
    for (const auto& [time, variables] : expected) {
        ECF_CHECK_EQUAL(suite_variables(time), variables);
    }
}

///
/// @brief Verifies how the duration of a state and the run time are read from a checkpoint and written again, that
///        those below one second are not written, and that invalid ones are refused.
///
ECF_TEST_CASE(test_duration_of_a_state_in_checkpoint) {
    // The durations given, and the ones written afterwards
    const std::vector<std::pair<std::string, std::string>> states = {
        {"dur:00:00:01 rt:00:00:02", "dur:00:00:01 rt:00:00:02"},
        {"dur:23:59:59 rt:24:00:00", "dur:23:59:59 rt:24:00:00"},
        {"dur:9742:11:35 rt:100:00:00", "dur:9742:11:35 rt:100:00:00"},
        {"dur:00:05:00.001082 rt:00:00:01.500000", "dur:00:05:00.001082 rt:00:00:01.500000"},
        // The fields are not limited, and the missing ones are zero
        {"dur:00:99:00 rt:00:00:3600", "dur:01:39:00 rt:01:00:00"},
        {"dur:5 rt:5:30", "dur:05:00:00 rt:05:30:00"},
        // Durations below one second are not written
        {"dur:00:00:00 rt:00:00:00", ""},
        {"dur:00:00:00.900000 rt:00:00:00.900000", ""}};
    for (const auto& [given, written] : states) {
        Defs defs;
        load(defs, checkpoint(calendar_at(monday), "", "state:complete " + given));
        ECF_CHECK_EQUAL(saved_lines(defs, "task t"),
                        "task t # state:complete" + (written.empty() ? "" : " " + written) + "\n");
    }

    for (const std::string invalid : {"dur:abc", "rt:abc", "dur:00:xx:00", "rt:not-a-date-time"}) {
        Defs defs;
        std::string error, warning;
        ECF_CHECKM(
            !defs.restore_from_string(checkpoint(calendar_at(monday), "", "state:complete " + invalid), error, warning),
            {"Accepted: ", invalid});
    }
}

///
/// @brief Verifies how the date kept with a day attribute is read from a checkpoint and written again, also when it is
///        not set, and that invalid dates are refused.
///
ECF_TEST_CASE(test_date_of_a_day_in_checkpoint) {
    // The state given, and the one written afterwards
    const std::vector<std::pair<std::string, std::string>> days = {
        {"day monday # date:2012-Jul-16", "day monday # date:2012-Jul-16"},
        {"day friday # free date:2012-Jul-06", "day friday # free date:2012-Jul-06"},
        {"day sunday # expired date:2016-Feb-29", "day sunday # expired date:2016-Feb-29"},
        {"day sunday # date:2012-02-05", "day sunday # date:2012-Feb-05"},
        {"day sunday # date:not-a-date-time", "day sunday # date:not-a-date-time"},
        {"day sunday", "day sunday # date:not-a-date-time"}};
    for (const auto& [given, written] : days) {
        Defs defs;
        load(defs, checkpoint(calendar_at(monday), given));
        ECF_CHECK_EQUAL(saved_lines(defs, "day "), written + "\n");
    }

    for (const std::string invalid : {"2012-Feb-30", "2012-Xyz-16", "10001-Jan-01", "abc"}) {
        Defs defs;
        std::string error, warning;
        ECF_CHECKM(
            !defs.restore_from_string(checkpoint(calendar_at(monday), "day monday # date:" + invalid), error, warning),
            {"Accepted: ", invalid});
    }
}

///
/// @brief Verifies the reason given for a task held by a day attribute: the date of the next run is the first matching
///        day, or the one kept in the state of the attribute.
///
ECF_TEST_CASE(test_why_day) {
    ECF_CHECK_EQUAL(why(monday, "day tuesday"),
                    " is day dependent ( next run on tuesday 2012-Jul-17 the current day is monday )");
    ECF_CHECK_EQUAL(why(monday, "day sunday"),
                    " is day dependent ( next run on sunday 2012-Jul-22 the current day is monday )");
    // Across the end of February of a leap year, and the end of a year
    ECF_CHECK_EQUAL(why("2012-Feb-28 10:00:00", "day thursday"),
                    " is day dependent ( next run on thursday 2012-Mar-01 the current day is tuesday )");
    ECF_CHECK_EQUAL(why("2012-Dec-31 10:00:00", "day sunday"),
                    " is day dependent ( next run on sunday 2013-Jan-06 the current day is monday )");
    // The date kept in the state is preferred
    ECF_CHECK_EQUAL(why(monday, "day tuesday # date:2012-Jul-24"),
                    " is day dependent ( next run on tuesday 2012-Jul-24 the current day is monday )");
}

///
/// @brief Verifies the reason given for a task held by a date attribute: the date of the next run, for a full date and
///        for one with wildcards.
///
ECF_TEST_CASE(test_why_date) {
    ECF_CHECK_EQUAL(why(monday, "date 17.7.2012"),
                    " is date dependent ( next run on 2012-Jul-17 the current date is 16/7/2012 )");
    ECF_CHECK_EQUAL(why(monday, "date 15.*.*"),
                    " is date dependent ( next run on 2012-Aug-15 the current date is 16/7/2012 )");
    ECF_CHECK_EQUAL(why(monday, "date *.1.*"),
                    " is date dependent ( next run on 2013-Jan-01 the current date is 16/7/2012 )");
}

///
/// @brief Verifies the reason given for a task held by a time or today attribute, and the date of the next run when the
///        slot of a time attribute is over, alone or combined with day and date attributes.
///
ECF_TEST_CASE(test_why_time_and_today) {
    ECF_CHECK_EQUAL(why(monday, "time 18:30"),
                    "is time dependent ( next run time is 18:30, current suite time is 16:19 )");
    ECF_CHECK_EQUAL(why(monday, "today 18:30"),
                    "is today dependent ( next run time is 18:30, current suite time is 16:19 )");
    ECF_CHECK_EQUAL(why(monday, "time +00:30"),
                    "is time dependent ( next run time is +00:30, current suite time is +00:00 )");

    // The slot of today is over: the next one is tomorrow, or on the first matching day or date
    const std::string over = " # isValid:false";
    ECF_CHECK_EQUAL(why("2012-Dec-31 16:19:35", "time 10:00" + over),
                    "is time dependent ( 'time 10:00' has expired, next run tomorrow at 10:00 2013-Jan-01 )");
    ECF_CHECK_EQUAL(why("2012-Feb-28 16:19:35", "time 10:00" + over),
                    "is time dependent ( 'time 10:00' has expired, next run tomorrow at 10:00 2012-Feb-29 )");
    // The next run given in the last line is WRONG: the task never runs, because no date is both a Wednesday and 20
    // July 2012 (a Friday)
    ECF_CHECK_EQUAL(why(monday, "day wednesday\ndate 20.7.2012\ntime 10:00" + over),
                    " is day dependent ( next run on wednesday 2012-Jul-18 the current day is monday )\n"
                    " is date dependent ( next run on 2012-Jul-20 the current date is 16/7/2012 )\n"
                    "is time and day and date dependent ( 'time 10:00' has expired, next run at 10:00 2012-Jul-18 )");
    ECF_CHECK_EQUAL(why(monday, "date 20.7.2012\ntime 10:00" + over),
                    " is date dependent ( next run on 2012-Jul-20 the current date is 16/7/2012 )\n"
                    "is time and date dependent ( 'time 10:00' has expired, next run at 10:00 2012-Jul-20 )");
    ECF_CHECK_EQUAL(why(monday, "day friday\nday wednesday\ntime 10:00" + over),
                    " is day dependent ( next run on friday 2012-Jul-20 the current day is monday )\n"
                    " is day dependent ( next run on wednesday 2012-Jul-18 the current day is monday )\n"
                    "is time and day dependent ( 'time 10:00' has expired, next run at 10:00 2012-Jul-18 )");
    // The next run given in the last line is WRONG: the task never runs, because no date is both a Friday and 18 July
    // 2012 (a Wednesday)
    ECF_CHECK_EQUAL(why(monday, "day friday\ndate 18.7.2012\ntime 10:00" + over),
                    " is day dependent ( next run on friday 2012-Jul-20 the current day is monday )\n"
                    " is date dependent ( next run on 2012-Jul-18 the current date is 16/7/2012 )\n"
                    "is time and day and date dependent ( 'time 10:00' has expired, next run at 10:00 2012-Jul-18 )");
}

///
/// @brief Verifies the reason given for a task held by a today attribute whose time slot or series has expired, alone
///        or combined with day and date attributes.
///
ECF_TEST_CASE(test_why_expired_today) {
    // A single slot in the past does not hold the task: only one that is still to come can be reported as expired
    const std::string over = " # isValid:false";
    ECF_CHECK_EQUAL(why(monday, "today 18:30" + over),
                    "is today dependent ( 'today 18:30' has expired, *re-queue* to run at this time )");

    // A series that is over: the next one is tomorrow, or on the first matching day or date
    const std::string series = "today 10:00 12:00 01:00" + over;
    ECF_CHECK_EQUAL(
        why("2012-Dec-31 16:19:35", series),
        "is today dependent ( 'today 10:00 12:00 01:00' has expired, next run tomorrow at 10:00 2013-Jan-01 )");
    // The next run given in the last line is WRONG: the task never runs, because no date is both a Wednesday and 20
    // July 2012 (a Friday)
    ECF_CHECK_EQUAL(why(monday, "day wednesday\ndate 20.7.2012\n" + series),
                    " is day dependent ( next run on wednesday 2012-Jul-18 the current day is monday )\n"
                    " is date dependent ( next run on 2012-Jul-20 the current date is 16/7/2012 )\n"
                    "is today and day and date dependent"
                    " ( 'today 10:00 12:00 01:00' has expired, next run at 10:00 2012-Jul-18 )");
    ECF_CHECK_EQUAL(why(monday, "date 20.7.2012\n" + series),
                    " is date dependent ( next run on 2012-Jul-20 the current date is 16/7/2012 )\n"
                    "is today and date dependent"
                    " ( 'today 10:00 12:00 01:00' has expired, next run at 10:00 2012-Jul-20 )");
    ECF_CHECK_EQUAL(why(monday, "day friday\nday wednesday\n" + series),
                    " is day dependent ( next run on friday 2012-Jul-20 the current day is monday )\n"
                    " is day dependent ( next run on wednesday 2012-Jul-18 the current day is monday )\n"
                    "is today and day dependent"
                    " ( 'today 10:00 12:00 01:00' has expired, next run at 10:00 2012-Jul-18 )");
    // The next run given in the last line is WRONG: the task never runs, because no date is both a Friday and 18 July
    // 2012 (a Wednesday)
    ECF_CHECK_EQUAL(why(monday, "day friday\ndate 18.7.2012\n" + series),
                    " is day dependent ( next run on friday 2012-Jul-20 the current day is monday )\n"
                    " is date dependent ( next run on 2012-Jul-18 the current date is 16/7/2012 )\n"
                    "is today and day and date dependent"
                    " ( 'today 10:00 12:00 01:00' has expired, next run at 10:00 2012-Jul-18 )");
}

///
/// @brief Verifies the reason given for a task held by a series of times while it waits for its next slot, and after a
///        time slot, a series or a relative time has expired.
///
ECF_TEST_CASE(test_why_series_and_relative_times) {
    const std::string over = " # isValid:false";

    // A series that waits for its next slot
    ECF_CHECK_EQUAL(why(monday, "time 10:00 20:00 01:00 # nextTimeSlot/17:00"),
                    "is time dependent ( next run time is 17:00, current suite time is 16:19 )");
    ECF_CHECK_EQUAL(why(monday, "cron 10:00 20:00 01:00 # nextTimeSlot/17:00"),
                    "is cron dependent ( next run time is 17:00, current suite time is 16:19 )");

    // An expired slot, or series, that can still run today when the task is queued again
    ECF_CHECK_EQUAL(why(monday, "time 18:30" + over),
                    "is time dependent ( 'time 18:30' has expired, *re-queue* to run at this time )");
    ECF_CHECK_EQUAL(why(monday, "time 10:00 20:00 01:00" + over),
                    "is time dependent ( 'time 10:00 20:00 01:00' has expired, *re-queue* to run at 17:00 )");
    ECF_CHECK_EQUAL(why(monday, "cron 10:00 20:00 01:00" + over),
                    "is cron dependent ( *re-queue* to run at 17:00, otherwise next run is at 10:00 2012-Jul-17,"
                    " current time 16:19 2012-Jul-16 )");

    // A relative time, one hour after the task was queued
    ECF_CHECK_EQUAL(
        why(monday, "time +00:30 # isValid:false relativeDuration/01:00:00"),
        "is time dependent ( 'time +00:30' has expired, please *re-queue*, to reset the relative duration )");
}

///
/// @brief Verifies that the state of a time or cron attribute, with its next time slot and relative duration, is
///        written to a checkpoint as it was read, except a relative duration of zero, which is not written.
///
ECF_TEST_CASE(test_state_of_a_time_in_checkpoint) {
    // The state given, and the one written afterwards
    const std::vector<std::pair<std::string, std::string>> times = {
        {"time 10:00 20:00 01:00 # isValid:false nextTimeSlot/17:00",
         "time 10:00 20:00 01:00 # isValid:false nextTimeSlot/17:00"},
        {"time +00:30 # relativeDuration/00:12:34", "time +00:30 # relativeDuration/00:12:34"},
        // More than one day, for a relative time
        {"cron +00:00 18:00 06:00 # nextTimeSlot/523:00 relativeDuration/522:59:59",
         "cron +00:00 18:00 06:00 # nextTimeSlot/523:00 relativeDuration/522:59:59"},
        // A duration of zero is not written
        {"time +00:30 # free relativeDuration/00:00:00", "time +00:30 # free"}};
    for (const auto& [given, written] : times) {
        Defs defs;
        load(defs, checkpoint(calendar_at(monday), given));
        ECF_CHECK_EQUAL(saved_lines(defs, given.substr(0, 10)), written + "\n");
    }
}

///
/// @brief Verifies that a suite with a date in its clock begins at midnight on that date, moved by the gain.
///
ECF_TEST_CASE(test_begin_from_a_clock) {
    // The clock of a suite, and the time at which the suite begins: midnight on the date given, plus the gain
    const std::vector<std::pair<std::string, std::string>> clocks = {
        {"clock real 31.12.2012", "2012-Dec-31 00:00:00"},
        {"clock hybrid 29.2.2012", "2012-Feb-29 00:00:00"},
        {"clock real 31.12.2012 +01:30", "2012-Dec-31 01:30:00"},
        {"clock real 31.12.2012 +86400", "2013-Jan-01 00:00:00"},
        {"clock real 31.12.2012 -3600", "2012-Dec-30 23:00:00"}};
    for (const auto& [clock, time] : clocks) {
        Defs defs;
        load(defs, "suite s\n" + clock + "\ntask t\nendsuite\n");
        defs.beginAll();
        const std::string expected = "calendar initTime:" + time + " suiteTime:" + time + " duration:00:00:00 ";
        ECF_CHECK_EQUAL(saved_lines(defs, "calendar ").substr(0, expected.size()), expected);
    }
}

///
/// @brief Verifies that a suite without a date in its clock begins at the present time, moved by the gain.
///
ECF_TEST_CASE(test_begin_from_a_clock_without_a_date) {
    // The suite begins at the current time, plus the gain
    for (const auto& [clock, gain] :
         std::vector<std::pair<std::string, int>>{{"clock real +01:00", 3600}, {"clock real -86400", -86400}}) {
        Defs defs;
        load(defs, "suite s\n" + clock + "\ntask t\nendsuite\n");
        const std::time_t before = std::time(nullptr);
        defs.beginAll();
        const std::time_t after = std::time(nullptr);

        const std::string line = saved_lines(defs, "calendar ");
        bool found             = false;
        for (std::time_t t = before; t <= after; ++t) {
            found = found || line.find("calendar initTime:" + text_of(t + gain, "%Y-%b-%d %H:%M:%S") + " ") == 0;
        }
        ECF_CHECKM(found, {"Unexpected start with ", clock, ": ", line});
    }
}

///
/// @brief Verifies that a suite that is late by up to one hour moves forward in whole minutes to the present time, and
///        that a suite that is later than that, or ahead, does not move.
///
ECF_TEST_CASE(test_catch_up_to_real_time) {
    // A server that restarts moves its suites forward, in steps of one minute, when they are late by up to one hour.
    // The time by which the suite is late, in seconds, and the time by which it moves
    struct Expected
    {
        int late, moved;
    };
    for (const auto& e : std::vector<Expected>{{90, 60}, {330, 300}, {3510, 3480}, {3690, 0}, {90000, 0}, {-600, 0}}) {
        const std::time_t start = std::time(nullptr) - e.late;
        Defs defs;
        load(defs, checkpoint(calendar_at(text_of(start, "%Y-%b-%d %H:%M:%S")), "time 10:00"));
        ECF_TEST_CONTEXT("late by " << e.late << " seconds") {
            ECF_CHECK_EQUAL(defs.catch_up_to_real_time(), e.moved != 0);
            const std::string expected = " suiteTime:" + text_of(start + e.moved, "%Y-%b-%d %H:%M:%S") + " ";
            const std::string line     = saved_lines(defs, "calendar ");
            ECF_CHECKM(line.find(expected) != std::string::npos, {"Expected", expected, "in: ", line});
        }
    }
}

///
/// @brief Verifies that restoring a checkpoint drops the entries of the edit history that are older than the limit in
///        days, and keeps the others, also one with an invalid date.
///
ECF_TEST_CASE(test_pruning_of_the_edit_history) {
    // The entries older than 30 days are dropped; those without a valid date are kept
    const std::string invalid = "MSG:[07:36:05 30.2.2016] --requeue force /s :tester";
    std::vector<std::string> expected, history;
    std::time_t now = 0;
    do { // again, when midnight passes in between
        now              = std::time(nullptr);
        const auto entry = [&](int days_ago) {
            return "MSG:[07:36:05 " + text_of(now - days_ago * 86400, "%d.%m.%Y") + "] --requeue force /s :tester";
        };

        Defs original;
        load(original, checkpoint(calendar_at(monday)));
        for (const auto& text : {entry(400), entry(31), entry(30), invalid, entry(0), entry(-2)}) {
            original.add_edit_history("/s", text);
        }
        original.save_edit_history(true);

        Defs restored;
        restored.ecf_prune_node_log(30);
        load(restored, ecf::as_string(original, PrintStyle::MIGRATE));
        ECF_REQUIRE_EQUAL(restored.get_edit_history().count("/s"), 1);
        history  = restored.get_edit_history().at("/s");
        expected = {entry(30), invalid, entry(0), entry(-2)};
    } while (std::time(nullptr) / 86400 != now / 86400);
    ECF_CHECK_EQUAL_COLLECTIONS(history.begin(), history.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies the date of the next run given for an expired cron, for days of the month, the last day of the month
///        and months, also across the end of a year and up to the next leap year.
///
ECF_TEST_CASE(test_why_cron) {
    const std::string over = " # isValid:false";

    // The cron, and the next date expected, seen from Monday 16 July 2012 at 16:19
    const std::vector<std::pair<std::string, std::string>> crons = {{"cron 10:00", "2012-Jul-17"},
                                                                    {"cron -d 15 10:00", "2012-Aug-15"},
                                                                    {"cron -d 31 10:00", "2012-Jul-31"},
                                                                    {"cron -d L 10:00", "2012-Jul-31"},
                                                                    {"cron -m 2 10:00", "2013-Feb-01"},
                                                                    {"cron -d L -m 2 10:00", "2013-Feb-28"},
                                                                    {"cron -d 29 -m 2 10:00", "2016-Feb-29"}};
    for (const auto& [cron, date] : crons) {
        ECF_CHECK_EQUAL(why(monday, cron + over),
                        "is cron dependent ( next run is at 10:00 " + date + ", current time 16:19 2012-Jul-16 )");
    }
}

///
/// @brief Records known defects of the reasons given by --why, which do not depend on the library used for dates. The
///        expected texts are WRONG, and are kept so that a change of that library is seen to preserve them; correct
///        them together with the defects.
///
ECF_TEST_CASE(test_why_known_defects) {
    const std::string over = " # isValid:false";

    // The days of the week given by -w are ignored: Monday 23 July, Monday 30 July and Monday 6 August are the
    // correct dates
    ECF_CHECK_EQUAL(why(monday, "cron -w 1 10:00" + over),
                    "is cron dependent ( next run is at 10:00 2012-Jul-17, current time 16:19 2012-Jul-16 )");
    ECF_CHECK_EQUAL(why(monday, "cron -w 1L 10:00" + over),
                    "is cron dependent ( next run is at 10:00 2012-Jul-17, current time 16:19 2012-Jul-16 )");

    ECF_CHECK_EQUAL(why(monday, "cron -w 1 -m 8 10:00" + over),
                    "is cron dependent ( next run is at 10:00 2012-Aug-01, current time 16:19 2012-Jul-16 )");

    // Any Monday is taken as the last one of the month: Friday 27 July is the correct date
    ECF_CHECK_EQUAL(why("2012-Jul-20 16:19:35", "cron -w 5,1L 10:00" + over),
                    "is cron dependent ( next run is at 10:00 2012-Jul-23, current time 16:19 2012-Jul-20 )");

    // The day and the month are matched on different days: 15 February is the correct date
    ECF_CHECK_EQUAL(why("2012-Jan-10 16:19:35", "date 15.2.*"),
                    " is date dependent ( next run on 2012-Feb-01 the current date is 10/1/2012 )");

    // The space before the time is missing, unlike for the attribute time
    ECF_CHECK_EQUAL(why(monday, "today 10:00 20:00 01:00" + over),
                    "is today dependent ( 'today 10:00 20:00 01:00' has expired, *re-queue* to run at17:00 )");

    // The search ends after 365 days, and gives the current date: 1 January 2015 is the correct date
    ECF_CHECK_EQUAL(why(monday, "date 1.1.2015"),
                    " is date dependent ( next run on 2012-Jul-16 the current date is 16/7/2012 )");
}

///
/// @brief Verifies that the JSON of a calendar leaves out the values equal to the default ones, and that these are
///        restored.
///
ECF_TEST_CASE(test_calendar_in_json_omits_default_values) {
    // Times equal to the start, a zero duration and an increment of one minute are not written, but are restored
    Defs defs;
    load(defs, checkpoint(calendar_at(monday)));
    std::string json;
    ecf::save_as_string(json, defs);
    ECF_CHECK(compact(json).find(R"("initTime_":{"ptime":"2012-Jul-16 16:19:35"})") != std::string::npos);
    for (const std::string member :
         {"suiteTime_", "initLocalTime_", "lastTime_", "duration_", "increment_", "dayChanged_"}) {
        ECF_CHECKM(json.find(member) == std::string::npos, {"Unexpected ", member, " in:\n", json});
    }

    Defs restored;
    ecf::restore_from_string(json, restored);
    ECF_CHECK_EQUAL(saved_lines(restored, "calendar "), calendar_at(monday) + "\n");
}

///
/// @brief Verifies the JSON of a calendar, of the duration of a state and of the date of a day attribute, and that
///        reading it restores the same values.
///
ECF_TEST_CASE(test_calendar_in_json_is_read_as_it_was_written) {
    const std::string calendar =
        "calendar initTime:2009-Oct-12 00:00:00 suiteTime:2010-Nov-21 23:35:07 duration:9743:35:07"
        " initLocalTime:2026-Jul-09 09:11:11 lastTime:2027-Aug-19 08:46:18 calendarIncrement:01:00:00 dayChanged:1";
    Defs defs;
    load(defs, checkpoint(calendar, "day sunday # expired date:2016-Feb-29", "state:complete dur:9742:11:35"));

    std::string json;
    ecf::save_as_string(json, defs);
    for (const std::string member : {R"("initTime_":{"ptime":"2009-Oct-12 00:00:00"})",
                                     R"("suiteTime_":{"ptime":"2010-Nov-21 23:35:07"})",
                                     R"("initLocalTime_":{"ptime":"2026-Jul-09 09:11:11"})",
                                     R"("lastTime_":{"ptime":"2027-Aug-19 08:46:18"})",
                                     R"("duration_":{"duration":"9743:35:07"})",
                                     R"("increment_":{"duration":"01:00:00"})",
                                     R"("dayChanged_":true)",
                                     R"("date":"2016-Feb-29")",
                                     R"("duration":"9742:11:35")"}) {
        ECF_CHECKM(compact(json).find(member) != std::string::npos, {"Missing ", member, " in:\n", json});
    }

    Defs restored;
    ecf::restore_from_string(json, restored);
    ECF_CHECK_EQUAL(saved_lines(restored, "calendar "), calendar + "\n");
    ECF_CHECK_EQUAL(saved_lines(restored, "task t"), "task t # state:complete dur:9742:11:35\n");
    ECF_CHECK_EQUAL(saved_lines(restored, "day "), "day sunday # expired date:2016-Feb-29\n");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
