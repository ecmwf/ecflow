// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <string> // also defines _LIBCPP_VERSION, when built with libc++

#include "ecflow/core/Chrono.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Chrono)

///
/// @brief Verifies that a default instant is the start of the Unix epoch.
///
ECF_TEST_CASE(is_able_to_create_reference_instant) {
    Instant instant;
    ECF_CHECK_EQUAL(Instant::format(instant), "19700101T000000");
}

///
/// @brief Verifies that an instant created from the current system time is unchanged after being formatted and parsed.
///
ECF_TEST_CASE(is_able_to_create_instant_based_on_std_chrono_time_point) {
    Instant original{std::chrono::system_clock::now()};

    auto timestamp        = Instant::format(original);
    Instant reconstructed = Instant::parse(timestamp);
    auto timestamp2       = Instant::format(reconstructed);

    ECF_CHECK_EQUAL(original, reconstructed);
    ECF_CHECK_EQUAL(timestamp, timestamp2);
}

///
/// @brief Verifies that the text of an instant is unchanged after being parsed and formatted, for the epoch and for the
///        last second of a day.
///
ECF_TEST_CASE(is_able_to_parse_and_format_instant) {
    {
        std::string value = "19700101T000000";
        Instant instant   = Instant::parse(value);
        ECF_CHECK_EQUAL(Instant::format(instant), value);
    }
    {
        std::string value = "20000101T235959";
        Instant instant   = Instant::parse(value);
        ECF_CHECK_EQUAL(Instant::format(instant), value);
    }
}

///
/// @brief Verifies that two instants are equal only when they designate the same second, including for a copy.
///
ECF_TEST_CASE(is_able_to_compare_instants_for_equality) {
    Instant instant0 = Instant::parse("20000101T235959");

    Instant instant1 = instant0;
    Instant instant2 = Instant::parse("20000102T000000");
    Instant instant3 = Instant::parse("20000102T000001");

    ECF_CHECK(instant0 == instant1);

    ECF_CHECK(instant1 == instant1);
    ECF_CHECK(instant1 != instant2);
    ECF_CHECK(instant1 != instant3);

    ECF_CHECK(instant2 != instant1);
    ECF_CHECK(instant2 == instant2);
    ECF_CHECK(instant2 != instant3);

    ECF_CHECK(instant3 != instant1);
    ECF_CHECK(instant3 != instant2);
    ECF_CHECK(instant3 == instant3);
}

///
/// @brief Verifies that earlier instants compare as less than later ones, down to a difference of one second.
///
ECF_TEST_CASE(is_able_to_compare_instants_for_inequality) {
    Instant instant1 = Instant::parse("20000101T235959");
    Instant instant2 = Instant::parse("20000102T000000");
    Instant instant3 = Instant::parse("20000102T000001");

    ECF_CHECK(instant1 < instant2);
    ECF_CHECK(instant1 < instant3);

    ECF_CHECK(instant2 > instant1);
    ECF_CHECK(instant2 < instant3);

    ECF_CHECK(instant3 > instant1);
    ECF_CHECK(instant3 > instant2);
}

///
/// @brief Verifies that adding a duration to an instant moves it forward into the next day, and backward when the
///        duration is negative.
///
ECF_TEST_CASE(is_able_to_add_duration_to_instant) {
    {
        Instant instant = Instant::parse("20000101T235959");
        Instant next    = instant + Duration{std::chrono::seconds{1}};
        ECF_CHECK_EQUAL(Instant::format(next), "20000102T000000");
    }
    {
        Instant instant = Instant::parse("20000101T235959");
        Instant next    = instant + Duration{-std::chrono::seconds{1}};
        ECF_CHECK_EQUAL(Instant::format(next), "20000101T235958");
    }
}

///
/// @brief Verifies that subtracting a duration from an instant moves it backward, and forward into the next day when
///        the duration is negative.
///
ECF_TEST_CASE(is_able_to_subtract_duration_from_instant) {
    {
        Instant instant = Instant::parse("20000101T235959");
        Instant next    = instant - Duration{std::chrono::seconds{1}};
        ECF_CHECK_EQUAL(Instant::format(next), "20000101T235958");
    }
    {
        Instant instant = Instant::parse("20000101T235959");
        Instant next    = instant - Duration{-std::chrono::seconds{1}};
        ECF_CHECK_EQUAL(Instant::format(next), "20000102T000000");
    }
}

///
/// @brief Verifies that parsing an instant with an hour, minute, second or day out of range throws, including days that
///        the month does not have.
///
ECF_TEST_CASE(parsing_invalid_value_throws) {
    using expected = std::runtime_error;
    ECF_CHECK_THROW(Instant::parse("20000101T235961"), expected);
    ECF_CHECK_THROW(Instant::parse("20000101T236059"), expected);
    ECF_CHECK_THROW(Instant::parse("20000101T240000"), expected);
    ECF_CHECK_THROW(Instant::parse("20000101T555555"), expected);
    ECF_CHECK_THROW(Instant::parse("20000132T000000"), expected);
    ECF_CHECK_THROW(Instant::parse("20000230T000000"), expected);
    ECF_CHECK_THROW(Instant::parse("20000431T000000"), expected);
    ECF_CHECK_THROW(Instant::parse("20000631T000000"), expected);
}

///
/// @brief Verifies that an instant converts to the number of seconds and of nanoseconds since the Unix epoch.
///
ECF_TEST_CASE(is_able_to_cast_instant_to_duration) {
    {
        ecf::Instant instant;
        ECF_CHECK_EQUAL(ecf::Instant::format(instant), "19700101T000000");
        ECF_CHECK_EQUAL(ecf::coerce_from_instant_into_seconds(instant), 0);
        ECF_CHECK_EQUAL(ecf::coerce_from_instant_into<std::chrono::nanoseconds>(instant), 0);
    }

    {
        ecf::Instant instant = ecf::Instant::parse("20230601T000000");
        ECF_CHECK_EQUAL(ecf::Instant::format(instant), "20230601T000000");
        ECF_CHECK_EQUAL(ecf::coerce_from_instant_into_seconds(instant), 1685577600);
        ECF_CHECK_EQUAL(ecf::coerce_from_instant_into<std::chrono::nanoseconds>(instant), 1685577600000000000);
    }
}

///
/// @brief Verifies that durations with one to three fields and an optional sign are parsed, and that formatted
///        durations parse back to the same value.
///
ECF_TEST_CASE(is_able_to_parse_and_format_duration) {
    auto seconds = [](const std::string& value) { return Duration::parse(value).as_seconds().count(); };

    ECF_CHECK_EQUAL(seconds("12"), 43200);
    ECF_CHECK_EQUAL(seconds("12:00"), 43200);
    ECF_CHECK_EQUAL(seconds("12:00:00"), 43200);
    ECF_CHECK_EQUAL(seconds("01:02:03"), 3723);
    ECF_CHECK_EQUAL(seconds("+01:00:00"), 3600);
    ECF_CHECK_EQUAL(seconds("-06:00:00"), -21600);
    ECF_CHECK_EQUAL(seconds("-01:30:00"), -5400);
    ECF_CHECK_EQUAL(seconds("00:-30:00"), -1800);
    ECF_CHECK_THROW(seconds("1.5"), std::runtime_error);
    ECF_CHECK_THROW(seconds("abc"), std::runtime_error);

    ECF_CHECK_EQUAL(Duration::format(Duration{std::chrono::seconds{43200}}), "12:00:00");
    ECF_CHECK_EQUAL(Duration::format(Duration{std::chrono::seconds{-5400}}), "-1:30:00");
    ECF_CHECK_EQUAL(Duration::format(Duration{std::chrono::seconds{-1800}}), "00:-30:00");

    // The formatted durations parse back to the same value
    for (long value : {43200L, 3723L, -5400L, -1800L, -30L}) {
        auto duration = Duration{std::chrono::seconds{value}};
        ECF_CHECK_EQUAL(seconds(Duration::format(duration)), value);
    }
}

///
/// @brief Verifies that a sign before the first field applies to the whole duration, even when that field is zero.
///
ECF_TEST_CASE(duration_parsing_applies_a_leading_sign_to_the_whole_duration) {
    auto seconds = [](const std::string& value) { return Duration::parse(value).as_seconds().count(); };

    ECF_CHECK_EQUAL(seconds("-00:30:00"), -1800);
    ECF_CHECK_EQUAL(seconds("-0:0:30"), -30);
    ECF_CHECK_EQUAL(seconds("-00:30"), -1800);
    ECF_CHECK_EQUAL(seconds("-1:30:00"), -5400);
    ECF_CHECK_EQUAL(seconds("-12"), -43200);
    ECF_CHECK_EQUAL(seconds("-0"), 0);
    ECF_CHECK_EQUAL(seconds("+00:30:00"), 1800);
    ECF_CHECK_EQUAL(seconds("+0:0:30"), 30);
}

///
/// @brief Verifies that a sign placed after fields that are zero, as written when formatting a negative duration,
///        applies to the whole duration.
///
ECF_TEST_CASE(duration_parsing_accepts_the_sign_written_by_format) {
    auto seconds = [](const std::string& value) { return Duration::parse(value).as_seconds().count(); };

    // A negative duration is written with the sign on its first non-zero field, the preceding fields being zero
    ECF_CHECK_EQUAL(seconds("00:-30:00"), -1800);
    ECF_CHECK_EQUAL(seconds("00:00:-30"), -30);
    ECF_CHECK_EQUAL(seconds("00:-1:30"), -90);
    ECF_CHECK_EQUAL(seconds("0:-30"), -1800);
    ECF_CHECK_EQUAL(seconds("00:-00:30"), -30);

    // Every formatted duration parses back to the same value
    for (long value : {0L,  1L,   59L,  60L,  61L,    3599L,  3600L,  3601L,   86399L,  86400L,  259200L,
                       -1L, -59L, -60L, -61L, -3599L, -3600L, -3601L, -86399L, -86400L, -259200L}) {
        auto formatted = Duration::format(Duration{std::chrono::seconds{value}});
        ECF_CHECKM(seconds(formatted) == value,
                   {value, " is formatted as ", formatted, ", which parses as ", seconds(formatted)});
    }
}

///
/// @brief Verifies that parsing a duration throws when a sign is repeated, stands alone, follows a digit or a field
///        that is signed or not zero, or is a plus sign after the first field.
///
ECF_TEST_CASE(duration_parsing_refuses_misplaced_signs) {
    for (const std::string value : {"01:-30:00",
                                    "-1:-30:00",
                                    "-00:-30:00",
                                    "00:-30:-10",
                                    "00:30:-10",
                                    "00:+30:00",
                                    "00:00:+30",
                                    "--1",
                                    "+-1",
                                    "-+1",
                                    "-",
                                    "+",
                                    "00:-",
                                    "1-",
                                    "1:3-0"}) {
        ECF_CHECK_THROW(Duration::parse(value), std::runtime_error);
    }
}

///
/// @brief Verifies that parsing a duration throws for empty fields, more than three fields, spaces, decimals, letters
///        or other number notations.
///
ECF_TEST_CASE(duration_parsing_refuses_malformed_fields) {
    for (const std::string value :
         {"",   ":",     "::",    ":30", "1:",     "1::", "1::00", "01:02:03:04", "1:2:3:4", "00:00:00:00", " 1",
          "1 ", "1:00 ", "1: 00", "1.5", "1:30.5", "abc", "1h",    "0x10",        "1e2",     "12:3a"}) {
        ECF_CHECK_THROW(Duration::parse(value), std::runtime_error);
    }
}

///
/// @brief Verifies that the minutes and seconds of a duration are limited to 59, and that fields can have one digit or
///        leading zeros.
///
ECF_TEST_CASE(duration_parsing_limits_minutes_and_seconds_to_59) {
    auto seconds = [](const std::string& value) { return Duration::parse(value).as_seconds().count(); };

    ECF_CHECK_EQUAL(seconds("00:59:59"), 3599);
    ECF_CHECK_EQUAL(seconds("0:0:59"), 59);
    ECF_CHECK_EQUAL(seconds("00:-59:59"), -3599);
    ECF_CHECK_EQUAL(seconds("1:2:3"), 3723);
    ECF_CHECK_EQUAL(seconds("007:05:09"), 25509);

    for (const std::string value : {"00:60", "00:60:00", "00:00:60", "00:90:00", "00:-60:00", "0:0:-60", "1:100:00"}) {
        ECF_CHECK_THROW(Duration::parse(value), std::runtime_error);
    }
}

///
/// @brief Verifies that the longest duration that fits in 64-bit seconds is parsed, and that a longer one throws
///        instead of overflowing.
///
ECF_TEST_CASE(duration_parsing_refuses_hours_beyond_the_range_of_seconds) {
    auto seconds = [](const std::string& value) { return Duration::parse(value).as_seconds().count(); };

    // The largest number of seconds is 9223372036854775807, i.e. 2562047788015215 hours, 30 minutes and 7 seconds
    ECF_CHECK_EQUAL(seconds("4800:00:00"), 17280000);
    ECF_CHECK_EQUAL(seconds("2562047788015215:30:07"), 9223372036854775807L);
    ECF_CHECK_EQUAL(seconds("-2562047788015215:30:07"), -9223372036854775807L);

    for (const std::string value :
         {"2562047788015215:30:08", "2562047788015216", "-2562047788015216", "99999999999999999999"}) {
        ECF_CHECK_THROW(Duration::parse(value), std::runtime_error);
    }
}

///
/// @brief Verifies that instants across and beyond the signed 32-bit range survive parsing and formatting, with correct
///        second counts at the epoch and just outside both limits.
///
ECF_TEST_CASE(instants_beyond_the_range_of_32_bit_seconds_round_trip) {
    // The range of 32-bit seconds since the epoch is [19011213T204552, 20380119T031407]. The values stay within the
    // range of std::chrono::system_clock with libstdc++ (nanoseconds, [16770922, 22620411]); libc++ uses microseconds
    for (const std::string value : {"16780101T000000",
                                    "18000101T000000",
                                    "19011213T204551",
                                    "19011213T204552",
                                    "19700101T000000",
                                    "20380119T031407",
                                    "20380119T031408",
                                    "21000101T000000",
                                    "22611231T235959"}) {
        ECF_CHECK_EQUAL(Instant::format(Instant::parse(value)), value);
    }

    ECF_CHECK_EQUAL(ecf::coerce_from_instant_into_seconds(Instant::parse("20380119T031408")), 2147483648L);
    ECF_CHECK_EQUAL(ecf::coerce_from_instant_into_seconds(Instant::parse("19011213T204551")), -2147483649L);
    ECF_CHECK_EQUAL(ecf::coerce_from_instant_into_seconds(Instant::parse("19700101T000000")), 0L);
}

#if defined(_LIBCPP_VERSION)

///
/// @brief Verifies that, with libc++, parsing an instant tolerates a leading space, trailing text, missing time fields
///        and a second of 60, but not an incomplete date.
///
ECF_TEST_CASE(instant_parsing_is_lenient_with_libcxx) {
    // No check is made for the end of the input, and libc++ stops at the end of the input after any complete field
    ECF_CHECK_EQUAL(Instant::format(Instant::parse("20240101T000000Z")), "20240101T000000");
    ECF_CHECK_EQUAL(Instant::format(Instant::parse(" 20240101T000000")), "20240101T000000");
    ECF_CHECK_EQUAL(Instant::format(Instant::parse("20240101")), "20240101T000000");
    ECF_CHECK_EQUAL(Instant::format(Instant::parse("20240101T1")), "20240101T010000");
    ECF_CHECK_EQUAL(Instant::format(Instant::parse("20240101t000000")), "20240101T000000");
    ECF_CHECK_EQUAL(Instant::format(Instant::parse("20240101T235960")), "20240102T000000");
    ECF_CHECK_THROW(Instant::parse("20240101T"), std::runtime_error);
    ECF_CHECK_THROW(Instant::parse("202401"), std::runtime_error);
}
#endif

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
