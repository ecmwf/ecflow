// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cctype>
#include <cstdint>
#include <ctime>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ChronoAdapter.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

//
// The contract of the dates, times and durations of ecFlow: each operation that ecFlow uses, with the results that it
// relies on, including the unusual ones. The expected values are literals. The library under test is reached only
// through ChronoAdapter.hpp, and through the operators of its three types.
//

using namespace ecf::test::contract;
using ecf::test::scaffold::WithTestEnvironmentVariable;

namespace {

///
/// @brief Returns an instant read from a text, which keeps the tables of the tests short.
///
/// @param[in] text The text, in the form written by to_text.
/// @return The instant.
///
Instant dt(const std::string& text) {
    return instant_from_text(text);
}

///
/// @brief Returns a duration read from a text, which keeps the tables of the tests short.
///
/// @param[in] text The text, in the form written by to_text.
/// @return The duration.
///
Duration td(const std::string& text) {
    return duration_from_text(text);
}

///
/// @brief Returns the six comparisons between two values, in the order `== != < <= > >=`.
///
/// @tparam T The type of both values.
/// @param[in] a The first value.
/// @param[in] b The second value.
/// @return One character per comparison, `1` when it holds and `0` otherwise.
///
template <typename T>
std::string comparisons(const T& a, const T& b) {
    std::string result;
    for (bool holds : {a == b, a != b, a<b, a <= b, a> b, a >= b}) {
        result += holds ? '1' : '0';
    }
    return result;
}

const std::string equal   = "100101"; ///< The comparisons of two equal values.
const std::string less    = "011100"; ///< The comparisons of a value with a greater one.
const std::string greater = "010011"; ///< The comparisons of a value with a lesser one.

///
/// @brief A structure with one value of each type, saved and loaded as part of a JSON document.
///
struct Record
{
    Instant instant;   ///< The point in time.
    Date date;         ///< The date.
    Duration duration; ///< The length of time.

    ///
    /// @brief Saves or loads the three values, each one under its name.
    ///
    /// @tparam Archive The type of the archive.
    /// @param[in,out] ar The archive.
    ///
    template <class Archive>
    void serialize(Archive& ar) {
        ar(CEREAL_NVP(instant), CEREAL_NVP(date), CEREAL_NVP(duration));
    }
};

///
/// @brief Returns the kind of error raised by an action, or an empty text when there is none.
///
/// Python shows a std::out_of_range as an IndexError, while any other exception is not one: the difference is visible.
///
/// @tparam Action A callable without arguments.
/// @param[in] action The action.
/// @return `out_of_range`, `other`, or an empty text.
///
template <typename Action>
std::string_view error_of(Action action) {
    try {
        action();
    }
    catch (const std::out_of_range&) {
        return "out_of_range";
    }
    catch (const std::exception&) {
        return "other";
    }
    return "";
}

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_ChronoContract)

///
/// @brief Verifies that a default instant or date is unset, and that a default duration is zero.
///
ECF_TEST_CASE(test_default_values) {
    ECF_CHECK(is_unset(Instant()));
    ECF_CHECK(is_unset(Date()));
    ECF_CHECK(!is_unset(Duration()));
    ECF_CHECK_EQUAL(total_microseconds(Duration()), 0);

    ECF_CHECK(!is_unset(dt("2012-Jul-16 16:19:35")));
    ECF_CHECK(!is_unset(make_date(2012, 7, 16)));
}

///
/// @brief Verifies that the arithmetic keeps the unset state, and how unset values are compared, written and refused
///        when read.
///
ECF_TEST_CASE(test_unset_values) {
    // The unset state is kept by the arithmetic
    const Instant unset;
    ECF_CHECK(is_unset(unset + hours(1)));
    ECF_CHECK(is_unset(unset - hours(1)));
    Instant increased;
    increased += hours(1);
    ECF_CHECK(is_unset(increased));
    ECF_CHECK(is_unset(date_of(unset)));
    ECF_CHECK(is_unset(time_of_day(unset)));
    ECF_CHECK(is_unset(unset - dt("2012-Jul-16 16:19:35")));
    ECF_CHECK(is_unset(dt("2012-Jul-16 16:19:35") - unset));
    ECF_CHECK(is_unset(add_days(Date(), 1)));
    ECF_CHECK(is_unset(subtract_days(Date(), 1)));
    ECF_CHECK(is_unset(make_instant(Date())));
    ECF_CHECK(is_unset(make_instant(Date(), hours(1))));

    // An unset duration makes the result unset, on either side
    const Duration unset_duration = dt("2012-Jul-16 16:19:35") - unset;
    ECF_CHECK(is_unset(unset_duration + hours(1)));
    ECF_CHECK(is_unset(unset_duration - hours(1)));
    ECF_CHECK(is_unset(hours(1) + unset_duration));
    ECF_CHECK(is_unset(hours(1) - unset_duration));
    ECF_CHECK(is_unset(dt("2012-Jul-16 16:19:35") + unset_duration));
    ECF_CHECK(is_unset(dt("2012-Jul-16 16:19:35") - unset_duration));
    ECF_CHECK(is_unset(make_instant(make_date(2012, 7, 16), unset_duration)));

    // An unset instant or date sorts after every other
    ECF_CHECK_EQUAL(comparisons(Instant(), Instant()), equal);
    ECF_CHECK_EQUAL(comparisons(dt("9999-Dec-31 23:59:59"), Instant()), less);
    ECF_CHECK_EQUAL(comparisons(Instant(), dt("9999-Dec-31 23:59:59")), greater);
    ECF_CHECK_EQUAL(comparisons(Date(), Date()), equal);
    ECF_CHECK_EQUAL(comparisons(make_date(9999, 12, 31), Date()), less);

    // An unset duration has no order: neither less nor greater than another
    ECF_CHECK_EQUAL(comparisons(unset_duration, hours(1)), "010101");
    ECF_CHECK_EQUAL(comparisons(hours(1), unset_duration), "010101");
    ECF_CHECK_EQUAL(comparisons(unset_duration, unset_duration), "100101");

    // The seconds of an unset duration are a number: ecFlowUI takes them as the time of the last change of a state
    ECF_CHECK_EQUAL(total_seconds(unset_duration), 9223372036854);

    // The texts
    ECF_CHECK_EQUAL(to_text(Instant()), "not-a-date-time");
    ECF_CHECK_EQUAL(to_text(Date()), "not-a-date-time");
    ECF_CHECK_EQUAL(to_text(unset_duration), "not-a-date-time");
    ECF_CHECK_EQUAL(to_iso(Instant()), "not-a-date-time");
    ECF_CHECK_EQUAL(to_iso_extended(Instant()), "not-a-date-time");

    // The text of an unset value is written, but the functions that read the simple form refuse it
    ECF_CHECK_EQUAL(error_of([] { instant_from_text("not-a-date-time"); }), "other");
    ECF_CHECK_EQUAL(error_of([] { date_from_text("not-a-date-time"); }), "other");
    ECF_CHECK_EQUAL(error_of([] { duration_from_text("not-a-date-time"); }), "other");
}

///
/// @brief Verifies the year, month, day, day of the week, day of the year, Julian day and end of the month of selected
///        dates, from 1400 to 9999.
///
ECF_TEST_CASE(test_date_parts) {
    struct Expected
    {
        int year, month, day, day_of_week, day_of_year;
        long julian_day;
        int last_day_of_month;
    };
    for (const auto& e : std::vector<Expected>{{2012, 7, 16, 1, 198, 2456125, 31},
                                               {2012, 2, 29, 3, 60, 2455987, 29},
                                               {2012, 12, 31, 1, 366, 2456293, 31},
                                               {2011, 2, 1, 2, 32, 2455594, 28},
                                               {2000, 2, 1, 2, 32, 2451576, 29},
                                               {1900, 2, 1, 4, 32, 2415052, 28},
                                               {2023, 10, 15, 0, 288, 2460233, 31},
                                               {2023, 4, 1, 6, 91, 2460036, 30},
                                               {1400, 1, 1, 3, 1, 2232400, 31},
                                               {9999, 12, 31, 5, 365, 5373484, 31}}) {
        const Date date = make_date(e.year, e.month, e.day);
        ECF_TEST_CONTEXT(to_text(date)) {
            ECF_CHECK_EQUAL(year(date), e.year);
            ECF_CHECK_EQUAL(month(date), e.month);
            ECF_CHECK_EQUAL(day(date), e.day);
            ECF_CHECK_EQUAL(day_of_week(date), e.day_of_week);
            ECF_CHECK_EQUAL(day_of_year(date), e.day_of_year);
            ECF_CHECK_EQUAL(julian_day(date), e.julian_day);
            ECF_CHECK(end_of_month(date) == make_date(e.year, e.month, e.last_day_of_month));
        }
    }
}

///
/// @brief Verifies the parts of every date from 1400 to 9999 against a calendar computed by the test.
///
ECF_TEST_CASE(test_every_date) {
    // Every day from 1400 to 9999, followed with a calendar computed here
    const auto leap = [](int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; };
    long julian     = 2232400;
    int week_day    = 3;
    long mismatches = 0;
    for (int y = 1400; y <= 9999; ++y) {
        int year_day = 1;
        for (int m = 1; m <= 12; ++m) {
            const int last = m == 2 ? (leap(y) ? 29 : 28) : (m == 4 || m == 6 || m == 9 || m == 11) ? 30 : 31;
            for (int d = 1; d <= last; ++d) {
                const Date date = make_date(y, m, d);
                mismatches += year(date) != y || month(date) != m || day(date) != d || julian_day(date) != julian ||
                              day_of_week(date) != week_day || day_of_year(date) != year_day ||
                              day(end_of_month(date)) != last;
                ++julian;
                ++year_day;
                week_day = (week_day + 1) % 7;
            }
        }
    }
    ECF_CHECK_EQUAL(mismatches, 0);
    ECF_CHECK_EQUAL(julian - 1, 5373484);
}

///
/// @brief Verifies that a date that does not exist, or is outside the range of years, is refused, and that a date moved
///        beyond the last year cannot be read.
///
ECF_TEST_CASE(test_invalid_dates_are_refused) {
    ECF_CHECK_EQUAL(error_of([] { make_date(2011, 2, 29); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(1900, 2, 29); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(2012, 2, 30); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(2012, 4, 31); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(2012, 7, 0); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(2012, 7, 32); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(2012, 0, 1); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(2012, 13, 1); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(1399, 12, 31); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(10001, 1, 1); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { make_date(0, 1, 1); }), "out_of_range");

    // A search for a date that never comes ends at the end of the range: the addition is accepted, and the result
    // cannot be read. The last valid year is 9999.
    const Date beyond = add_days(make_date(9999, 12, 31), 367);
    ECF_CHECK_EQUAL(error_of([&] { year(beyond); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([&] { month(beyond); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([&] { day(beyond); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([&] { day_of_week(beyond); }), "out_of_range");
}

///
/// @brief Verifies the addition and subtraction of days, the number of days between two dates and the order of dates,
///        across leap days and the end of a year.
///
ECF_TEST_CASE(test_date_arithmetic) {
    ECF_CHECK(add_days(make_date(2012, 2, 28), 1) == make_date(2012, 2, 29));
    ECF_CHECK(add_days(make_date(2011, 2, 28), 1) == make_date(2011, 3, 1));
    ECF_CHECK(add_days(make_date(2012, 12, 31), 1) == make_date(2013, 1, 1));
    ECF_CHECK(add_days(make_date(2012, 7, 16), 0) == make_date(2012, 7, 16));
    ECF_CHECK(add_days(make_date(2012, 3, 1), -1) == make_date(2012, 2, 29));
    ECF_CHECK(add_days(make_date(2012, 1, 1), 366) == make_date(2013, 1, 1));
    ECF_CHECK(subtract_days(make_date(2013, 1, 1), 1) == make_date(2012, 12, 31));
    ECF_CHECK(subtract_days(make_date(2012, 2, 29), -1) == make_date(2012, 3, 1));

    ECF_CHECK_EQUAL(days_between(make_date(2012, 1, 1), make_date(2013, 1, 1)), 366);
    ECF_CHECK_EQUAL(days_between(make_date(2013, 1, 1), make_date(2012, 1, 1)), -366);
    ECF_CHECK_EQUAL(days_between(make_date(2012, 7, 16), make_date(2012, 7, 16)), 0);

    ECF_CHECK_EQUAL(comparisons(make_date(2012, 7, 16), make_date(2012, 7, 16)), equal);
    ECF_CHECK_EQUAL(comparisons(make_date(2012, 7, 16), make_date(2012, 7, 17)), less);
    ECF_CHECK_EQUAL(comparisons(make_date(2013, 1, 1), make_date(2012, 12, 31)), greater);
}

///
/// @brief Verifies the hours, minutes, seconds, totals and text of durations, including negative ones and those with a
///        fraction of a second.
///
ECF_TEST_CASE(test_duration_parts) {
    struct Expected
    {
        std::string text;
        long hours, minutes, seconds;
        std::int64_t total_seconds, total_milliseconds, total_microseconds;
    };
    for (const auto& e :
         std::vector<Expected>{{"00:00:00", 0, 0, 0, 0, 0, 0},
                               {"01:02:03", 1, 2, 3, 3723, 3723000, 3723000000},
                               {"9743:35:07", 9743, 35, 7, 35076907, 35076907000, 35076907000000},
                               {"00:00:00.001082", 0, 0, 0, 0, 1, 1082},
                               {"00:00:01.999999", 0, 0, 1, 1, 1999, 1999999},
                               // Every part of a negative duration is negative, and the totals are cut towards zero
                               {"-01:02:03", -1, -2, -3, -3723, -3723000, -3723000000},
                               {"-00:00:01.999999", 0, 0, -1, -1, -1999, -1999999}}) {
        const Duration duration = td(e.text);
        ECF_TEST_CONTEXT(e.text) {
            ECF_CHECK_EQUAL(hours_of(duration), e.hours);
            ECF_CHECK_EQUAL(minutes_of(duration), e.minutes);
            ECF_CHECK_EQUAL(seconds_of(duration), e.seconds);
            ECF_CHECK_EQUAL(total_seconds(duration), e.total_seconds);
            ECF_CHECK_EQUAL(total_milliseconds(duration), e.total_milliseconds);
            ECF_CHECK_EQUAL(total_microseconds(duration), e.total_microseconds);
            ECF_CHECK_EQUAL(is_negative(duration), e.total_microseconds < 0);
            ECF_CHECK_EQUAL(to_text(duration), e.text);
        }
    }
}

///
/// @brief Verifies that durations are made from parts of any size and sign, and are added, subtracted and compared.
///
ECF_TEST_CASE(test_duration_arithmetic) {
    // The parts given are not limited; a negative part makes the whole duration negative
    ECF_CHECK(make_duration(0, 0, 3600) == hours(1));
    ECF_CHECK(make_duration(0, 99, 0) == make_duration(1, 39, 0));
    ECF_CHECK(make_duration(100, 0, 0) == hours(100));
    ECF_CHECK(make_duration(-1, 0, 0) == hours(-1));
    ECF_CHECK(make_duration(-1, 30, 0) == td("-01:30:00"));
    ECF_CHECK(make_duration(1, -30, 0) == td("-01:30:00"));
    ECF_CHECK(minutes(90) == make_duration(1, 30, 0));
    ECF_CHECK(seconds(-90) == td("-00:01:30"));

    ECF_CHECK(hours(1) + minutes(30) == make_duration(1, 30, 0));
    ECF_CHECK(minutes(30) - hours(1) == td("-00:30:00"));
    Duration sum = hours(23);
    sum += hours(2);
    ECF_CHECK(sum == hours(25));
    sum -= minutes(1);
    ECF_CHECK(sum == make_duration(24, 59, 0));

    ECF_CHECK_EQUAL(comparisons(minutes(60), hours(1)), equal);
    ECF_CHECK_EQUAL(comparisons(minutes(59), hours(1)), less);
    ECF_CHECK_EQUAL(comparisons(hours(1), hours(-1)), greater);
}

///
/// @brief Verifies the arithmetic and the order of instants, their creation from a date and an offset, and their
///        separation into a date and a time of day.
///
ECF_TEST_CASE(test_instant_arithmetic) {
    const Date date = make_date(2012, 2, 28);
    ECF_CHECK(make_instant(date) == dt("2012-Feb-28 00:00:00"));
    ECF_CHECK(make_instant(date, make_duration(16, 19, 35)) == dt("2012-Feb-28 16:19:35"));
    // The offset can exceed one day, or be negative
    ECF_CHECK(make_instant(date, hours(49)) == dt("2012-Mar-01 01:00:00"));
    ECF_CHECK(make_instant(date, seconds(-1)) == dt("2012-Feb-27 23:59:59"));

    ECF_CHECK(dt("2012-Dec-31 23:59:59") + seconds(1) == dt("2013-Jan-01 00:00:00"));
    ECF_CHECK(dt("2012-Mar-01 00:00:00") - seconds(1) == dt("2012-Feb-29 23:59:59"));
    ECF_CHECK(dt("2012-Jul-16 16:19:35") + hours(-17) == dt("2012-Jul-15 23:19:35"));
    Instant time = dt("2009-Oct-12 00:00:00");
    time += td("9743:35:07");
    ECF_CHECK(time == dt("2010-Nov-21 23:35:07"));

    ECF_CHECK(dt("2010-Nov-21 23:35:07") - dt("2009-Oct-12 00:00:00") == td("9743:35:07"));
    ECF_CHECK(dt("2009-Oct-12 00:00:00") - dt("2009-Oct-12 00:00:01") == seconds(-1));

    ECF_CHECK(date_of(dt("2012-Jul-16 23:59:59")) == make_date(2012, 7, 16));
    ECF_CHECK(time_of_day(dt("2012-Jul-16 23:59:59")) == make_duration(23, 59, 59));

    ECF_CHECK_EQUAL(comparisons(dt("2012-Jul-16 16:19:35"), dt("2012-Jul-16 16:19:35")), equal);
    ECF_CHECK_EQUAL(comparisons(dt("2012-Jul-16 16:19:35"), dt("2012-Jul-16 16:19:35.000001")), less);
    ECF_CHECK_EQUAL(comparisons(dt("2013-Jan-01 00:00:00"), dt("2012-Dec-31 23:59:59")), greater);
}

///
/// @brief Verifies that instants before 1970 have the right date and time of day, counted from midnight, and that the
///        arithmetic works across the start of 1970.
///
ECF_TEST_CASE(test_instants_before_1970) {
    // A library that counts from 1970 meets negative numbers here: the time of day still counts from midnight
    struct Expected
    {
        std::string text;
        int year, month, day;
        std::string time_of_day;
    };
    for (const auto& e : std::vector<Expected>{{"1969-Dec-31 12:00:00", 1969, 12, 31, "12:00:00"},
                                               {"1969-Dec-31 23:59:59.999999", 1969, 12, 31, "23:59:59.999999"},
                                               {"1969-Dec-31 00:00:00", 1969, 12, 31, "00:00:00"},
                                               {"1970-Jan-01 00:00:00", 1970, 1, 1, "00:00:00"},
                                               {"1400-Jan-01 00:00:01", 1400, 1, 1, "00:00:01"}}) {
        const Instant time = dt(e.text);
        ECF_TEST_CONTEXT(e.text) {
            ECF_CHECK(date_of(time) == make_date(e.year, e.month, e.day));
            ECF_CHECK_EQUAL(to_text(time_of_day(time)), e.time_of_day);
            ECF_CHECK_EQUAL(to_text(time), e.text);
            ECF_CHECK(make_instant(make_date(e.year, e.month, e.day), td(e.time_of_day)) == time);
        }
    }

    // Across the start of 1970
    ECF_CHECK(dt("1969-Dec-31 23:00:00") + hours(2) == dt("1970-Jan-01 01:00:00"));
    ECF_CHECK(dt("1970-Jan-01 01:00:00") - hours(2) == dt("1969-Dec-31 23:00:00"));
    ECF_CHECK(dt("1970-Jan-01 01:00:00") - dt("1969-Dec-31 23:00:00") == hours(2));
    ECF_CHECK_EQUAL(comparisons(dt("1969-Dec-31 23:59:59"), dt("1970-Jan-01 00:00:00")), less);
    ECF_CHECK(add_days(make_date(1969, 12, 31), 1) == make_date(1970, 1, 1));
    ECF_CHECK_EQUAL(days_between(make_date(1970, 1, 1), make_date(1969, 12, 30)), -2);
}

///
/// @brief Verifies the simple and ISO texts of dates, instants and durations, with and without a fraction of a second,
///        and the text written by the stream operators.
///
ECF_TEST_CASE(test_texts_written) {
    ECF_CHECK_EQUAL(to_text(make_date(2012, 7, 6)), "2012-Jul-06");
    ECF_CHECK_EQUAL(to_iso(make_date(2012, 7, 6)), "20120706");
    ECF_CHECK_EQUAL(to_text(make_instant(make_date(1400, 1, 1))), "1400-Jan-01 00:00:00");

    const Instant whole = dt("2012-Jul-06 01:02:03");
    ECF_CHECK_EQUAL(to_text(whole), "2012-Jul-06 01:02:03");
    ECF_CHECK_EQUAL(to_iso(whole), "20120706T010203");
    ECF_CHECK_EQUAL(to_iso_extended(whole), "2012-07-06T01:02:03");

    // A fraction is written only when it is not zero, always with six digits
    const Instant fraction = dt("2012-Jul-06 01:02:03.5");
    ECF_CHECK_EQUAL(to_text(fraction), "2012-Jul-06 01:02:03.500000");
    ECF_CHECK_EQUAL(to_iso(fraction), "20120706T010203.500000");
    ECF_CHECK_EQUAL(to_iso_extended(fraction), "2012-07-06T01:02:03.500000");

    // The hours have at least two digits
    ECF_CHECK_EQUAL(to_text(make_duration(5, 0, 0)), "05:00:00");
    ECF_CHECK_EQUAL(to_text(make_duration(100, 0, 0)), "100:00:00");
    ECF_CHECK_EQUAL(to_text(hours(-100)), "-100:00:00");
    ECF_CHECK_EQUAL(to_iso(make_duration(1, 2, 3)), "010203");
    ECF_CHECK_EQUAL(to_iso(make_duration(100, 2, 3)), "1000203");
    ECF_CHECK_EQUAL(to_iso(seconds(-1)), "-000001");

    // The messages of the log and of the tests use the stream operators
    std::ostringstream os;
    os << make_date(2012, 7, 6) << "|" << fraction << "|" << hours(100) << "|" << Instant();
    ECF_CHECK_EQUAL(os.str(), "2012-Jul-06|2012-Jul-06 01:02:03.500000|100:00:00|not-a-date-time");
}

///
/// @brief Verifies that a month is written with its short English name, and is read from its short or full name; the
///        short name is accepted in any case.
///
ECF_TEST_CASE(test_month_names) {
    // The short name is written; it is read in any case, and the full name as written here
    const std::vector<std::pair<std::string, std::string>> months = {{"Jan", "January"},
                                                                     {"Feb", "February"},
                                                                     {"Mar", "March"},
                                                                     {"Apr", "April"},
                                                                     {"May", "May"},
                                                                     {"Jun", "June"},
                                                                     {"Jul", "July"},
                                                                     {"Aug", "August"},
                                                                     {"Sep", "September"},
                                                                     {"Oct", "October"},
                                                                     {"Nov", "November"},
                                                                     {"Dec", "December"}};
    int number                                                    = 0;
    for (const auto& [name, full_name] : months) {
        ECF_TEST_CONTEXT(full_name) {
            const Date date = make_date(2012, ++number, 6);
            ECF_CHECK_EQUAL(to_text(date), "2012-" + name + "-06");
            ECF_CHECK_EQUAL(to_text(make_instant(date)), "2012-" + name + "-06 00:00:00");

            std::string upper, lower;
            for (char c : name) {
                upper += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            for (const auto& read : {name, full_name, upper, lower}) {
                ECF_CHECK(date_from_text("2012-" + read + "-06") == date);
                ECF_CHECK(instant_from_text("2012-" + read + "-06 00:00:00") == make_instant(date));
            }
        }
    }
}

///
/// @brief Verifies the notations in which instants and dates are read, and the kind of error for texts that are
///        incomplete, out of range or not a number.
///
ECF_TEST_CASE(test_instant_and_date_texts_read) {
    for (const auto& [text, expected] : std::vector<std::pair<std::string, std::string>>{
             {"2012-Jul-06 01:02:03", "2012-Jul-06 01:02:03"},
             {"2012-07-06 01:02:03", "2012-Jul-06 01:02:03"},
             {"2012/7/6 1:2:3", "2012-Jul-06 01:02:03"},
             {"2012-JULY-06 01:02", "2012-Jul-06 01:02:00"},
             {"2012-Jul-06 25:61:61", "2012-Jul-07 02:02:01"},
             {"2012-Jul-06 01:02:03.000001", "2012-Jul-06 01:02:03.000001"},
             // The digits after the sixth are dropped
             {"2012-Jul-06 01:02:03.1234567", "2012-Jul-06 01:02:03.123456"}}) {
        ECF_TEST_CONTEXT(text) {
            ECF_CHECK_EQUAL(to_text(instant_from_text(text)), expected);
        }
    }

    ECF_CHECK_EQUAL(to_text(date_from_text("2012-Jul-06")), "2012-Jul-06");
    ECF_CHECK_EQUAL(to_text(date_from_text("2012-7-6")), "2012-Jul-06");
    ECF_CHECK_EQUAL(to_text(date_from_text("2012-07-06")), "2012-Jul-06");
    ECF_CHECK_EQUAL(to_text(date_from_text("2012/7/6")), "2012-Jul-06");
    ECF_CHECK_EQUAL(to_text(date_from_iso("20120706")), "2012-Jul-06");
    ECF_CHECK_EQUAL(to_text(instant_from_iso("20120706T010203")), "2012-Jul-06 01:02:03");

    // The kind of error differs between a part that is missing or out of range, and one that is not a number
    ECF_CHECK_EQUAL(error_of([] { instant_from_text(""); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { instant_from_text("2012-Jul-06"); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { instant_from_text("2012-Feb-30 00:00:00"); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { instant_from_text("2012-Xyz-06 00:00:00"); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { instant_from_text("2012-Jul-06 aa:00:00"); }), "other");
    ECF_CHECK_EQUAL(error_of([] { date_from_text("2011-Feb-29"); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { date_from_iso("20110229"); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { date_from_iso("abcdefgh"); }), "other");
    ECF_CHECK_EQUAL(error_of([] { instant_from_iso("20110229T000000"); }), "out_of_range");
}

///
/// @brief Verifies the notations in which durations are read, including one followed by other text as in the log of the
///        client, and the kind of error for invalid texts.
///
ECF_TEST_CASE(test_duration_texts_read) {
    for (const auto& [text, expected] : std::vector<std::pair<std::string, std::string>>{
             {"01:02:03", "01:02:03"},
             {"5", "05:00:00"},
             {"5:30", "05:30:00"},
             {"00:99:00", "01:39:00"},
             {"-01:02:03", "-01:02:03"},
             {"9743:35:07", "9743:35:07"},
             {"00:00:00.5", "00:00:00.500000"},
             {"00:00:00.1234567", "00:00:00.123456"},
             // The log of the client writes a text after the round trip time; it is dropped after six digits
             {"00:00:00.001082 : <error>", "00:00:00.001082"},
             {"00:00:00.001082 : a:b-c,d", "00:00:00.001082"}}) {
        ECF_TEST_CONTEXT(text) {
            ECF_CHECK_EQUAL(to_text(duration_from_text(text)), expected);
        }
    }

    ECF_CHECK_EQUAL(error_of([] { duration_from_text(""); }), "out_of_range");
    ECF_CHECK_EQUAL(error_of([] { duration_from_text("abc"); }), "other");
    ECF_CHECK_EQUAL(error_of([] { duration_from_text("00:xx:00"); }), "other");
    ECF_CHECK_EQUAL(error_of([] { duration_from_text("00:00:01 : <error>"); }), "other");
}

///
/// @brief Verifies the JSON of an instant, a date and a duration, and that reading it gives the same values.
///
ECF_TEST_CASE(test_json) {
    const Record saved{dt("2012-Jul-06 01:02:03"), make_date(2016, 2, 29), td("9743:35:07")};
    std::ostringstream os;
    {
        cereal::JSONOutputArchive ar(os, cereal::JSONOutputArchive::Options::NoIndent());
        ar(cereal::make_nvp("record", saved));
    }
    std::string json;
    for (char c : os.str()) {
        if (c != '\n') {
            json += c;
        }
    }
    ECF_CHECK_EQUAL(json,
                    R"({"record": {"instant": {"ptime": "2012-Jul-06 01:02:03"},"date": {"date": "2016-Feb-29"},)"
                    R"("duration": {"duration": "9743:35:07"}}})");

    Record loaded;
    std::istringstream is(json);
    cereal::JSONInputArchive ar(is);
    ar(cereal::make_nvp("record", loaded));
    ECF_CHECK(loaded.instant == saved.instant);
    ECF_CHECK(loaded.date == saved.date);
    ECF_CHECK(loaded.duration == saved.duration);
}

///
/// @brief Verifies that the clocks give the present time in UTC whatever the time zone of the machine, one in whole
///        seconds and one with a fraction of a second.
///
ECF_TEST_CASE(test_clocks) {
    // The clocks give the time in UTC, whatever the time zone of the machine. At any moment, the local date of at least
    // one of the two zones below is not the date in UTC
    for (const std::string zone : {"<+14>-14", "<-12>12"}) {
        const WithTestEnvironmentVariable tz("TZ", zone);
        tzset();
        ECF_TEST_CONTEXT("time zone " << zone) {
            // The clock of seconds can be late by a fraction of a second, compared with the clock of microseconds
            const Instant before = now_in_seconds();
            const Instant now    = now_in_microseconds();
            const Instant after  = now_in_seconds();
            ECF_CHECK_EQUAL(total_microseconds(time_of_day(before)) % 1000000, 0);
            ECF_CHECK(before <= now);
            ECF_CHECK(now < after + seconds(2));

            const std::time_t clock = std::time(nullptr);
            const Duration gap      = now_in_seconds() - (make_instant(make_date(1970, 1, 1)) + seconds(clock));
            ECF_CHECK(gap >= seconds(0) && gap <= minutes(1));

            const Date first = date_of(now_in_seconds());
            const Date date  = today();
            ECF_CHECK(first <= date && date <= date_of(now_in_seconds()));
        }
    }
    tzset();

    // The clock of microseconds has a fraction of a second: a hundred readings without one are not a coincidence
    int with_fraction = 0;
    for (int i = 0; i < 100; ++i) {
        with_fraction += total_microseconds(time_of_day(now_in_microseconds())) % 1000000 != 0;
    }
    ECF_CHECK_GT(with_fraction, 0);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
