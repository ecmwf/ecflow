// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <string>

#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/cereal_boost_time.hpp"

//
// The operations on dates and times that ecFlow requires, each one as a function on three types, used by the contract
// tests (TestChronoContract.cpp and TestCalendarContract.cpp). This is the only file of these tests that names the
// functions of the types, so that the tests state what ecFlow relies on, and not how the types provide it.
//
// The comparisons, the sums and the differences are used directly in the tests, as the operators of the types.
//

namespace ecf::test::contract {

///
/// @brief A point in time, without a time zone; unset by default.
///
using Instant = boost::posix_time::ptime;

///
/// @brief A calendar date; unset by default.
///
using Date = boost::gregorian::date;

///
/// @brief A length of time, possibly negative; zero by default.
///
using Duration = boost::posix_time::time_duration;

// The creation of values

///
/// @brief Creates a date.
///
/// @param[in] year The year.
/// @param[in] month The month, from 1.
/// @param[in] day The day of the month, from 1.
/// @return The date.
/// @throws std::out_of_range when the date does not exist, or is out of the years 1400 to 9999 (10000 in Boost 1.66).
///
inline Date make_date(int year, int month, int day) {
    return Date(year, month, day);
}

///
/// @brief Creates a duration from parts without limits; a negative part makes it negative.
///
/// @param[in] hours The hours.
/// @param[in] minutes The minutes.
/// @param[in] seconds The seconds.
/// @return The duration.
///
inline Duration make_duration(long hours, long minutes, long seconds) {
    return Duration(hours, minutes, seconds);
}

///
/// @brief Creates a duration from a number of hours.
///
/// @param[in] count The number.
/// @return The duration.
///
inline Duration hours(long count) {
    return boost::posix_time::hours(count);
}

///
/// @brief Creates a duration from a number of minutes.
///
/// @param[in] count The number.
/// @return The duration.
///
inline Duration minutes(long count) {
    return boost::posix_time::minutes(count);
}

///
/// @brief Creates a duration from a number of seconds.
///
/// @param[in] count The number.
/// @return The duration.
///
inline Duration seconds(long count) {
    return boost::posix_time::seconds(count);
}

///
/// @brief Creates an instant from a date, and an offset from its midnight that can exceed one day or be negative.
///
/// @param[in] date The date.
/// @param[in] offset The offset.
/// @return The instant.
///
inline Instant make_instant(const Date& date, const Duration& offset) {
    return Instant(date, offset);
}

///
/// @brief Creates an instant at the midnight that starts a date.
///
/// @param[in] date The date.
/// @return The instant.
///
inline Instant make_instant(const Date& date) {
    return Instant(date);
}

///
/// @brief Returns the current time in UTC, in whole seconds.
///
/// @return The instant.
///
inline Instant now_in_seconds() {
    return boost::posix_time::second_clock::universal_time();
}

///
/// @brief Returns the current time in UTC, in microseconds.
///
/// @return The instant.
///
inline Instant now_in_microseconds() {
    return boost::posix_time::microsec_clock::universal_time();
}

///
/// @brief Returns the current date in UTC.
///
/// @return The date.
///
inline Date today() {
    return boost::gregorian::day_clock::universal_day();
}

// The unset values

///
/// @brief Returns whether an instant is unset.
///
/// @param[in] value The value.
/// @return true when it is so, and false otherwise.
///
inline bool is_unset(const Instant& value) {
    return value.is_special();
}

///
/// @brief Returns whether a date is unset.
///
/// @param[in] value The value.
/// @return true when it is so, and false otherwise.
///
inline bool is_unset(const Date& value) {
    return value.is_special();
}

///
/// @brief Returns whether a duration is unset, as the result of an unset instant.
///
/// @param[in] value The value.
/// @return true when it is so, and false otherwise.
///
inline bool is_unset(const Duration& value) {
    return value.is_special();
}

// The parts of a value

///
/// @brief Returns the date of an instant.
///
/// @param[in] value The value.
/// @return The date.
///
inline Date date_of(const Instant& value) {
    return value.date();
}

///
/// @brief Returns the time elapsed since the midnight that starts the date of an instant.
///
/// @param[in] value The value.
/// @return The duration.
///
inline Duration time_of_day(const Instant& value) {
    return value.time_of_day();
}

///
/// @brief Returns the year.
///
/// @param[in] value The value.
/// @return The number.
///
inline int year(const Date& value) {
    return value.year();
}

///
/// @brief Returns the month, from 1 to 12.
///
/// @param[in] value The value.
/// @return The number.
///
inline int month(const Date& value) {
    return value.month();
}

///
/// @brief Returns the day of the month, from 1.
///
/// @param[in] value The value.
/// @return The number.
///
inline int day(const Date& value) {
    return value.day();
}

///
/// @brief Returns the day of the week, from 0 for Sunday to 6.
///
/// @param[in] value The value.
/// @return The number.
///
inline int day_of_week(const Date& value) {
    return value.day_of_week().as_number();
}

///
/// @brief Returns the day of the year, from 1.
///
/// @param[in] value The value.
/// @return The number.
///
inline int day_of_year(const Date& value) {
    return value.day_of_year();
}

///
/// @brief Returns the Julian day number.
///
/// @param[in] value The value.
/// @return The number.
///
inline long julian_day(const Date& value) {
    return static_cast<long>(value.julian_day());
}

///
/// @brief Returns the last date of the month of a date.
///
/// @param[in] value The value.
/// @return The date.
///
inline Date end_of_month(const Date& value) {
    return value.end_of_month();
}

///
/// @brief Returns the hours of a duration, without an upper limit.
///
/// @param[in] value The value.
/// @return The number.
///
inline long hours_of(const Duration& value) {
    return static_cast<long>(value.hours());
}

///
/// @brief Returns the minutes of a duration that exceed its hours.
///
/// @param[in] value The value.
/// @return The number.
///
inline long minutes_of(const Duration& value) {
    return static_cast<long>(value.minutes());
}

///
/// @brief Returns the seconds of a duration that exceed its minutes.
///
/// @param[in] value The value.
/// @return The number.
///
inline long seconds_of(const Duration& value) {
    return static_cast<long>(value.seconds());
}

///
/// @brief Returns a duration in seconds, cut towards zero.
///
/// @param[in] value The value.
/// @return The number.
///
inline std::int64_t total_seconds(const Duration& value) {
    return value.total_seconds();
}

///
/// @brief Returns a duration in milliseconds, cut towards zero.
///
/// @param[in] value The value.
/// @return The number.
///
inline std::int64_t total_milliseconds(const Duration& value) {
    return value.total_milliseconds();
}

///
/// @brief Returns a duration in microseconds.
///
/// @param[in] value The value.
/// @return The number.
///
inline std::int64_t total_microseconds(const Duration& value) {
    return value.total_microseconds();
}

///
/// @brief Returns whether a duration is below zero.
///
/// @param[in] value The value.
/// @return true when it is so, and false otherwise.
///
inline bool is_negative(const Duration& value) {
    return value.is_negative();
}

// The arithmetic of days

///
/// @brief Returns a date moved forward by a number of days.
///
/// @param[in] value The value.
/// @param[in] count The number.
/// @return The date.
///
inline Date add_days(Date value, int count) {
    value += boost::gregorian::date_duration(count);
    return value;
}

///
/// @brief Returns a date moved back by a number of days.
///
/// @param[in] value The value.
/// @param[in] count The number.
/// @return The date.
///
inline Date subtract_days(Date value, int count) {
    value -= boost::gregorian::date_duration(count);
    return value;
}

///
/// @brief Returns the number of days from a date to another, negative when the second one is earlier.
///
/// @param[in] from The first date.
/// @param[in] to The second date.
/// @return The number.
///
inline long days_between(const Date& from, const Date& to) {
    return static_cast<long>((to - from).days());
}

// The texts

///
/// @brief Returns the text of an instant, as `YYYY-Mon-DD HH:MM:SS[.ffffff]`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_text(const Instant& value) {
    return boost::posix_time::to_simple_string(value);
}

///
/// @brief Returns the text of a date, as `YYYY-Mon-DD`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_text(const Date& value) {
    return boost::gregorian::to_simple_string(value);
}

///
/// @brief Returns the text of a duration, as `[-]HH:MM:SS[.ffffff]`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_text(const Duration& value) {
    return boost::posix_time::to_simple_string(value);
}

///
/// @brief Returns the basic ISO text of an instant, as `YYYYMMDDTHHMMSS[.ffffff]`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_iso(const Instant& value) {
    return boost::posix_time::to_iso_string(value);
}

///
/// @brief Returns the basic ISO text of a date, as `YYYYMMDD`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_iso(const Date& value) {
    return boost::gregorian::to_iso_string(value);
}

///
/// @brief Returns the basic ISO text of a duration, as `[-]HHMMSS`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_iso(const Duration& value) {
    return boost::posix_time::to_iso_string(value);
}

///
/// @brief Returns the extended ISO text of an instant, as `YYYY-MM-DDTHH:MM:SS[.ffffff]`.
///
/// @param[in] value The value.
/// @return The text.
///
inline std::string to_iso_extended(const Instant& value) {
    return boost::posix_time::to_iso_extended_string(value);
}

///
/// @brief Reads an instant from the text given by to_text, or from similar notations.
///
/// @param[in] text The text.
/// @return The instant.
/// @throws std::exception when the text is not valid.
///
inline Instant instant_from_text(const std::string& text) {
    return boost::posix_time::time_from_string(text);
}

///
/// @brief Reads a date from the text given by to_text, or from similar notations.
///
/// @param[in] text The text.
/// @return The date.
/// @throws std::exception when the text is not valid.
///
inline Date date_from_text(const std::string& text) {
    return boost::gregorian::from_simple_string(text);
}

///
/// @brief Reads a duration from the text given by to_text, or from its first parts.
///
/// @param[in] text The text.
/// @return The duration.
/// @throws std::exception when the text is not valid.
///
inline Duration duration_from_text(const std::string& text) {
    return boost::posix_time::duration_from_string(text);
}

///
/// @brief Reads an instant from its basic ISO text.
///
/// @param[in] text The text.
/// @return The instant.
/// @throws std::exception when the text is not valid.
///
inline Instant instant_from_iso(const std::string& text) {
    return boost::posix_time::from_iso_string(text);
}

///
/// @brief Reads a date from its basic ISO text.
///
/// @param[in] text The text.
/// @return The date.
/// @throws std::exception when the text is not valid.
///
inline Date date_from_iso(const std::string& text) {
    return boost::gregorian::from_undelimited_string(text);
}

} // namespace ecf::test::contract
