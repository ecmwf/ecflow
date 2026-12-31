// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

//
// The behaviour of the types of ecflow/core/chrono/Chrono.hpp that is not part of the contract in
// TestChronoContract.cpp: the values that Boost.Date_Time, used before, treated in another way, and the details that
// these types keep from it.
//

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Chrono)

///
/// @brief Verifies that the year 10000 is refused, given as numbers or as text, and that a date moved beyond the last
///        day of 9999 cannot be read or written.
///
ECF_TEST_CASE(test_years_after_the_last_one_are_refused) {
    ECF_CHECK_EQUAL(to_simple_string(Date(9999, 12, 31)), "9999-Dec-31");
    ECF_CHECK_THROW(Date(10000, 1, 1), std::out_of_range);
    ECF_CHECK_THROW(Date::from_simple_string("10000-Jan-01"), std::out_of_range);
    ECF_CHECK_THROW(Instant::from_simple_string("10000-Jan-01 00:00:00"), std::out_of_range);

    const Date beyond = Date(9999, 12, 31) + 1;
    ECF_CHECK_THROW(beyond.year(), std::out_of_range);
    ECF_CHECK_THROW(beyond.month(), std::out_of_range);
    ECF_CHECK_THROW(beyond.day(), std::out_of_range);
    ECF_CHECK_THROW(beyond.day_of_week(), std::out_of_range);
    ECF_CHECK_THROW(beyond.day_of_year(), std::out_of_range);
    ECF_CHECK_THROW(beyond.julian_day(), std::out_of_range);
    ECF_CHECK_THROW(beyond.end_of_month(), std::out_of_range);
    ECF_CHECK_THROW(to_simple_string(beyond), std::out_of_range);
    ECF_CHECK_THROW(to_simple_string(Instant(beyond)), std::out_of_range);
}

///
/// @brief Verifies that a year, month or day too large for the type that holds it is refused, instead of being cut to
///        another valid value.
///
ECF_TEST_CASE(test_parts_that_do_not_fit_are_refused) {
    // 67548 is 2012 when cut to 16 bits
    ECF_CHECK_THROW(Date(67548, 7, 16), std::out_of_range);
    ECF_CHECK_THROW(Date(2012, 65536 + 7, 16), std::out_of_range);
    ECF_CHECK_THROW(Date(2012, 7, 65536 + 16), std::out_of_range);
    ECF_CHECK_THROW(Date(2012 - 65536, 7, 16), std::out_of_range);
    ECF_CHECK_THROW(Date(std::numeric_limits<int>::max(), 7, 16), std::out_of_range);
    ECF_CHECK_THROW(Date(std::numeric_limits<int>::min(), 7, 16), std::out_of_range);
}

///
/// @brief Verifies that an instant is not read from an empty text, nor from the names of the special values of
///        Boost.Date_Time.
///
ECF_TEST_CASE(test_iso_texts_of_special_values_are_refused) {
    for (const std::string text :
         {"", "not-a-date-time", "+infinity", "-infinity", "minimum-date-time", "maximum-date-time"}) {
        ECF_TEST_CONTEXT("text: '" << text << "'") {
            ECF_CHECK_THROW(Instant::from_iso_string(text), std::invalid_argument);
        }
    }
}

///
/// @brief Verifies that a date moved by the largest numbers of days stays outside the range of years, on the right
///        side, instead of wrapping around or becoming unset.
///
ECF_TEST_CASE(test_steps_that_do_not_fit_stay_outside_the_range) {
    constexpr int highest = std::numeric_limits<int>::max();
    constexpr int lowest  = std::numeric_limits<int>::min();
    const Date date(2012, 7, 16);
    for (const Date& far : {date + highest, date + highest + highest, date - lowest, date - highest, date + lowest}) {
        ECF_CHECK(!far.is_unset());
        ECF_CHECK(!Instant(far).is_unset());
        ECF_CHECK_THROW(far.year(), std::out_of_range);
        ECF_CHECK_THROW(to_simple_string(Instant(far)), std::out_of_range);
    }
    ECF_CHECK(date + highest > date);
    ECF_CHECK(date - lowest > date);
    ECF_CHECK(date - highest < date);
    ECF_CHECK(date + lowest < date);
}

///
/// @brief Verifies the message of each error raised for an invalid or unset date.
///
ECF_TEST_CASE(test_messages_of_the_errors) {
    // The messages are shown to the users, for example for the dates of a repeat
    const std::string year   = "Year is out of valid range: 1400..9999";
    const std::string month  = "Month number is out of range 1..12";
    const std::string day    = "Day of month value is out of range 1..31";
    const std::string both   = "Day of month is not valid for year";
    const std::string number = "bad conversion: the value cannot be represented in the requested type";
    for (const auto& [text, expected] : std::vector<std::pair<std::string, std::string>>{{"13991231", year},
                                                                                         {"20121301", month},
                                                                                         {"20120001", month},
                                                                                         {"20120732", day},
                                                                                         {"20120700", day},
                                                                                         {"20110229", both},
                                                                                         {"20120431", both},
                                                                                         {"201x0101", number},
                                                                                         {"", year}}) {
        ECF_TEST_CONTEXT("text: '" << text << "'") {
            const std::string& input   = text; // a lambda cannot capture a structured binding
            const std::string& message = expected;
            ECF_CHECK_EXCEPTION(
                Date::from_iso_string(input), std::exception, [&](const auto& e) { return e.what() == message; });
        }
    }
    ECF_CHECK_EXCEPTION(Date().year(), std::out_of_range, [&](const auto& e) { return e.what() == year; });
}

///
/// @brief Verifies the irregular texts accepted for dates and durations: a last digit missing, repeated separators,
///        signs, and other text at the end.
///
ECF_TEST_CASE(test_lenient_texts) {
    // The last part of a date can be one digit short
    ECF_CHECK_EQUAL(Date::from_iso_string("2012071"), Date(2012, 7, 1));
    ECF_CHECK_THROW(Date::from_iso_string("201207"), std::out_of_range);

    // The separators can be repeated, and the numbers can have a sign
    ECF_CHECK_EQUAL(Date::from_simple_string("2012--Jul, +6"), Date(2012, 7, 6));
    ECF_CHECK_EQUAL(Duration::from_simple_string("+1::2,3.5"), Duration::from_simple_string("01:02:03.500000"));

    // The text after the last part is ignored
    ECF_CHECK_EQUAL(Date::from_simple_string("2012-Jul-06-x"), Date(2012, 7, 6));
    ECF_CHECK_EQUAL(Date::from_iso_string("20120706x"), Date(2012, 7, 6));
    ECF_CHECK_EQUAL(Duration::from_simple_string("1:2:3.1234567x:y"), Duration::from_simple_string("1:2:3.123456"));
}

///
/// @brief Verifies that the time in the text of an instant is an offset from its date, which can be negative or reach
///        another day, and that a result outside the range of years is refused.
///
ECF_TEST_CASE(test_time_in_the_text_of_a_date_and_time) {
    // The time is an offset from the date: it can have a fraction and a sign, and reach another day
    const Date date(2012, 7, 16);
    ECF_CHECK_EQUAL(Instant::from_iso_string("20120716T010203.5"),
                    Instant(date, Duration::from_simple_string("01:02:03.500000")));
    ECF_CHECK_EQUAL(Instant::from_iso_string("20120716T-010000"), Instant(Date(2012, 7, 15), Duration(23, 0, 0)));
    ECF_CHECK_EQUAL(Instant::from_iso_string("20120716T250000"), Instant(Date(2012, 7, 17), Duration(1, 0, 0)));

    // The result is refused when it is outside the range of years
    ECF_CHECK_THROW(Instant::from_iso_string("99991231T240000"), std::out_of_range);
    ECF_CHECK_THROW(Instant::from_simple_string("9999-Dec-31 24:00:00"), std::out_of_range);
    ECF_CHECK_THROW(Instant::from_simple_string("1400-Jan-01 -00:00:01"), std::out_of_range);
}

///
/// @brief Verifies that the stream operators write the simple text of dates, instants and durations, also of unset
///        ones.
///
ECF_TEST_CASE(test_stream_operators_write_the_simple_text) {
    std::ostringstream os;
    os << Date(2012, 7, 16) << '|' << Instant(Date(2012, 7, 16), Duration(16, 19, 35)) << '|' << Duration(-1, 2, 3)
       << '|' << Date() << '|' << Instant() << '|' << Instant().time_of_day();
    ECF_CHECK_EQUAL(os.str(),
                    "2012-Jul-16|2012-Jul-16 16:19:35|-01:02:03|not-a-date-time|not-a-date-time|not-a-date-time");
}

///
/// @brief Verifies that instants and durations are held as a count of microseconds in 64 bits, on every platform.
///
ECF_TEST_CASE(test_values_are_held_in_microseconds) {
    // The same unit on every platform, unlike std::chrono::system_clock
    using held_duration = decltype(Duration().as_chrono());
    using held_time     = decltype(Instant().as_chrono());
    ECF_CHECK((std::is_same_v<held_duration, std::chrono::duration<std::int64_t, std::micro>>));
    ECF_CHECK((std::is_same_v<held_time::duration, held_duration>));
    ECF_CHECK_EQUAL(sizeof(Duration), 8U);
    ECF_CHECK_EQUAL(sizeof(Instant), 8U);
}

///
/// @brief Verifies the conversion of durations from and to std::chrono, also of an unset one, and that no conversion is
///        implicit or loses precision.
///
ECF_TEST_CASE(test_durations_convert_from_and_to_chrono) {
    using std::chrono::microseconds;
    ECF_CHECK_EQUAL(Duration(std::chrono::hours(-25)), Duration::of_hours(-25));
    ECF_CHECK_EQUAL(to_simple_string(Duration(microseconds(-1))), "-00:00:00.000001");
    ECF_CHECK_EQUAL(Duration(1, 2, 3).as_chrono().count(), 3723000000);
    ECF_CHECK_EQUAL(Duration().as_chrono().count(), 0);

    // A finer unit is not rounded silently, and no conversion is implicit
    ECF_CHECK(!(std::is_constructible_v<Duration, std::chrono::nanoseconds>));
    ECF_CHECK(!(std::is_convertible_v<std::chrono::seconds, Duration>));
    ECF_CHECK(!(std::is_constructible_v<Duration, int>));

    ECF_CHECK(Duration(Duration::duration_t::max()).is_unset());
    ECF_CHECK(Duration((Instant() - Instant()).as_chrono()).is_unset());
}

///
/// @brief Verifies the conversion of instants from and to std::chrono, from 1400 to 9999 and for an unset one, and that
///        no conversion is implicit or loses precision.
///
ECF_TEST_CASE(test_date_times_convert_from_and_to_chrono) {
    using std::chrono::microseconds;
    using time_point = decltype(Instant().as_chrono());
    ECF_CHECK_EQUAL(to_iso_string(Instant(time_point())), "19700101T000000");
    ECF_CHECK_EQUAL(to_iso_string(Instant(time_point(microseconds(-1)))), "19691231T235959.999999");
    ECF_CHECK_EQUAL(Instant::from_iso_string("20380119T031408").as_chrono().time_since_epoch().count(),
                    2147483648000000);

    // The limits of the years, which a count of nanoseconds cannot hold
    for (const std::string text : {"14000101T000000", "99991231T235959"}) {
        ECF_CHECK_EQUAL(to_iso_string(Instant(Instant::from_iso_string(text).as_chrono())), text);
    }

    ECF_CHECK(Instant(Instant().as_chrono()).is_unset());
    ECF_CHECK(Instant(time_point::max()).is_unset());

    // A coarser unit is accepted; a finer one is not rounded silently, and no conversion is implicit
    using std::chrono::system_clock;
    using in_seconds     = std::chrono::time_point<system_clock, std::chrono::seconds>;
    using in_nanoseconds = std::chrono::time_point<system_clock, std::chrono::nanoseconds>;
    ECF_CHECK_EQUAL(to_iso_string(Instant(in_seconds(std::chrono::seconds(86399)))), "19700101T235959");
    ECF_CHECK(!(std::is_constructible_v<Instant, in_nanoseconds>));
    ECF_CHECK(!(std::is_convertible_v<time_point, Instant>));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
