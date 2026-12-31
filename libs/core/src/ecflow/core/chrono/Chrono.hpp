// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <cstdint>
#include <iosfwd>
#include <limits>
#include <string>

//
// The types for the dates and times of suites, attributes and logs. Two other headers are related:
//  - CalendarDate.hpp has CalendarDate, a date as a number such as 20120716, and JulianDay; each converts to the other;
//  - ecflow/attribute/RepeatInstant.hpp has the texts and the limits of these types in the repeats over date-times.
//

namespace ecf {

///
/// @brief A signed length of time, or a time of day, with a resolution of one microsecond.
///
/// The default value is zero. An unset duration results from an operation on an unset Instant; it stays unset when a
/// duration is added or subtracted, and is neither less nor greater than any other duration.
///
class Duration {
public:
    ///
    /// @brief The value as held: a count of microseconds in 64 bits, on every platform.
    ///
    /// The largest value stands for an unset duration. The unit of std::chrono::system_clock is not used, because it
    /// depends on the standard library: microseconds with libc++, and nanoseconds with libstdc++, which cannot hold the
    /// years 1400 to 9999.
    ///
    using duration_t = std::chrono::duration<std::int64_t, std::micro>;

    ///
    /// @brief Creates a duration of zero.
    ///
    constexpr Duration() = default;

    ///
    /// @brief Creates a duration from one of the standard library.
    ///
    /// @param[in] value Any number of microseconds or of a coarser unit; a finer unit requires an explicit rounding.
    /// The largest value of duration_t makes an unset duration.
    ///
    explicit constexpr Duration(duration_t value)
        : value_(value) {}

    ///
    /// @brief Creates a duration from its parts, which can exceed the usual ranges: 90 minutes make one hour and a
    /// half.
    ///
    /// A negative part makes the whole duration negative, whatever the sign of the others.
    ///
    /// @param[in] hours Added to the other parts, as an absolute value.
    /// @param[in] minutes Added to the other parts, as an absolute value.
    /// @param[in] seconds Added to the other parts, as an absolute value.
    ///
    Duration(long hours, long minutes, long seconds);

    ///
    /// @brief Creates a duration of whole hours.
    ///
    /// @param[in] count The number of hours, possibly negative.
    /// @return The duration.
    ///
    static constexpr Duration of_hours(std::int64_t count) { return Duration(duration_t(count * us_per_hour)); }

    ///
    /// @brief Creates a duration of whole minutes.
    ///
    /// @param[in] count The number of minutes, possibly negative.
    /// @return The duration.
    ///
    static constexpr Duration of_minutes(std::int64_t count) { return Duration(duration_t(count * us_per_minute)); }

    ///
    /// @brief Creates a duration of whole seconds.
    ///
    /// @param[in] count The number of seconds, possibly negative.
    /// @return The duration.
    ///
    static constexpr Duration of_seconds(std::int64_t count) { return Duration(duration_t(count * us_per_second)); }

    ///
    /// @brief Reads a duration from a text such as `-01:02:03.000004`.
    ///
    /// The parts after the hours are optional, and the minutes and the seconds can go up to 65535. The digits of the
    /// fraction after the sixth, and any text that follows them, are ignored.
    ///
    /// @param[in] text The text, as `[-]H[:M[:S[.f]]]`.
    /// @return The duration.
    /// @throws std::exception if a part is missing or is not a number.
    ///
    static Duration from_simple_string(const std::string& text);

    ///
    /// @brief Tells whether the duration is unset, as the result of an operation on an unset Instant.
    ///
    /// @return true if the duration has no value; the functions that return its parts and totals are then meaningless.
    ///
    constexpr bool is_unset() const { return value_ == unset; }

    ///
    /// @brief Tells whether the duration is below zero.
    ///
    /// @return true if the duration is negative.
    ///
    constexpr bool is_negative() const { return value_ < duration_t::zero(); }

    ///
    /// @brief Returns the number of whole hours, without an upper limit.
    ///
    /// @return The hours, negative or zero in a negative duration.
    ///
    constexpr long hours() const { return static_cast<long>(value_.count() / us_per_hour); }

    ///
    /// @brief Returns the minutes that exceed the whole hours.
    ///
    /// @return A value from 0 to 59, or from -59 to 0 in a negative duration.
    ///
    constexpr int minutes() const { return static_cast<int>(value_.count() / us_per_minute % 60); }

    ///
    /// @brief Returns the seconds that exceed the whole minutes.
    ///
    /// @return A value from 0 to 59, or from -59 to 0 in a negative duration.
    ///
    constexpr int seconds() const { return static_cast<int>(value_.count() / us_per_second % 60); }

    ///
    /// @brief Returns the whole duration in seconds.
    ///
    /// @return The number of seconds, cut towards zero.
    ///
    constexpr std::int64_t total_seconds() const { return value_.count() / us_per_second; }

    ///
    /// @brief Returns the whole duration in milliseconds.
    ///
    /// @return The number of milliseconds, cut towards zero.
    ///
    constexpr std::int64_t total_milliseconds() const { return value_.count() / 1000; }

    ///
    /// @brief Returns the whole duration in microseconds.
    ///
    /// @return The number of microseconds.
    ///
    constexpr std::int64_t total_microseconds() const { return value_.count(); }

    ///
    /// @brief Returns the duration as one of the standard library.
    ///
    /// @return The duration; the largest value of duration_t if the duration is unset.
    ///
    constexpr duration_t as_chrono() const { return value_; }

    ///
    /// @name Sum and difference
    ///
    /// The result is unset when any of the operands is unset.
    ///
    /// @param[in] lhs The duration to start from.
    /// @param[in] rhs The duration to add or subtract.
    /// @return The sum or the difference.
    ///
    /// @{

    constexpr Duration& operator+=(Duration rhs) {
        value_ = is_unset() || rhs.is_unset() ? unset : value_ + rhs.value_;
        return *this;
    }
    constexpr Duration& operator-=(Duration rhs) {
        value_ = is_unset() || rhs.is_unset() ? unset : value_ - rhs.value_;
        return *this;
    }
    friend constexpr Duration operator+(Duration lhs, Duration rhs) { return lhs += rhs; }
    friend constexpr Duration operator-(Duration lhs, Duration rhs) { return lhs -= rhs; }

    /// @}

    ///
    /// @name Comparison
    ///
    /// Two unset durations are equal. An unset duration has no order: `<` and `>` never hold, `<=` and `>=` always do.
    ///
    /// @param[in] lhs The first duration.
    /// @param[in] rhs The second duration.
    /// @return true if the comparison holds.
    ///
    /// @{

    friend constexpr bool operator==(Duration lhs, Duration rhs) { return lhs.value_ == rhs.value_; }
    friend constexpr bool operator!=(Duration lhs, Duration rhs) { return !(lhs == rhs); }
    friend constexpr bool operator<(Duration lhs, Duration rhs) {
        return !lhs.is_unset() && !rhs.is_unset() && lhs.value_ < rhs.value_;
    }
    friend constexpr bool operator>(Duration lhs, Duration rhs) { return rhs < lhs; }
    friend constexpr bool operator<=(Duration lhs, Duration rhs) { return !(rhs < lhs); }
    friend constexpr bool operator>=(Duration lhs, Duration rhs) { return !(lhs < rhs); }

    /// @}

private:
    friend class Instant;

    ///
    /// @brief Creates a duration as the sum of its parts, each one as an absolute value.
    ///
    /// @param[in] hours The number of hours.
    /// @param[in] minutes The number of minutes.
    /// @param[in] seconds The number of seconds.
    /// @param[in] us The number of microseconds.
    /// @return The duration, which is negative if any of the parts is.
    ///
    static Duration from_parts(std::int64_t hours, std::int64_t minutes, std::int64_t seconds, std::int64_t us);

    static constexpr std::int64_t us_per_second = 1000000;            ///< Microseconds in one second.
    static constexpr std::int64_t us_per_minute = 60 * us_per_second; ///< Microseconds in one minute.
    static constexpr std::int64_t us_per_hour   = 60 * us_per_minute; ///< Microseconds in one hour.
    static constexpr duration_t unset           = duration_t::max();  ///< The value of an unset duration.

    duration_t value_{0}; ///< The length of time, in microseconds, or unset.
};

///
/// @brief A date of the Gregorian calendar, in the years 1400 to 9999; unset by default.
///
/// The arithmetic can leave the range of years, but the parts of such a date cannot be read. A search for a date that
/// never comes therefore ends with an error.
///
class Date {
public:
    ///
    /// @brief Creates an unset date.
    ///
    constexpr Date() = default;

    ///
    /// @brief Creates a date, which is required to exist.
    ///
    /// @param[in] year From 1400 to 9999.
    /// @param[in] month From 1 to 12.
    /// @param[in] day From 1 to the last day of the month.
    /// @throws std::out_of_range if the date does not exist, or is outside the range of years.
    ///
    Date(int year, int month, int day);

    ///
    /// @brief Returns the current date in UTC.
    ///
    /// @return The date.
    ///
    static Date utc_today();

    ///
    /// @brief Reads a date from a text such as `2012-Jul-16`.
    ///
    /// The month is a number, or an English name, short or full, in any case. The separator can be another character,
    /// such as `/`.
    ///
    /// @param[in] text The text, as year, month and day.
    /// @return The date, never unset.
    /// @throws std::out_of_range if the date does not exist, or is outside the range of years.
    /// @throws std::exception if the text is not a date; this includes the text of an unset date.
    ///
    static Date from_simple_string(const std::string& text);

    ///
    /// @brief Reads a date from a text such as `20120716`.
    ///
    /// The last part can be one digit short, and any text after the eighth character is ignored.
    ///
    /// @param[in] text The text, as `YYYYMMDD`.
    /// @return The date, never unset.
    /// @throws std::out_of_range if the date does not exist, or is outside the range of years.
    /// @throws std::exception if the text is not a date.
    ///
    static Date from_iso_string(const std::string& text);

    ///
    /// @brief Tells whether the date is unset.
    ///
    /// @return true if the date has no value.
    ///
    constexpr bool is_unset() const { return days_ == unset; }

    ///
    /// @brief Returns the year.
    ///
    /// @return From 1400 to 9999.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    int year() const;

    ///
    /// @brief Returns the month.
    ///
    /// @return From 1 to 12.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    int month() const;

    ///
    /// @brief Returns the day of the month.
    ///
    /// @return From 1 to 31.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    int day() const;

    ///
    /// @brief Returns the day of the week.
    ///
    /// @return From 0 for Sunday to 6 for Saturday.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    int day_of_week() const;

    ///
    /// @brief Returns the day of the year.
    ///
    /// @return From 1 to 366.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    int day_of_year() const;

    ///
    /// @brief Returns the Julian day number.
    ///
    /// @return The number of days, such as 2456125 for 16 July 2012.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    long julian_day() const;

    ///
    /// @brief Returns the last date of the same month.
    ///
    /// @return The date.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    Date end_of_month() const;

    ///
    /// @name Addition and subtraction of days
    ///
    /// An unset date stays unset. A result far outside the range of years is replaced by a nearer one, also outside it.
    ///
    /// @param[in] lhs The date to start from.
    /// @param[in] days The number of days, possibly negative.
    /// @return The date moved by the number of days.
    ///
    /// @{

    constexpr Date& operator+=(int days) {
        days_ = moved_by(days);
        return *this;
    }
    constexpr Date& operator-=(int days) {
        days_ = moved_by(-static_cast<std::int64_t>(days));
        return *this;
    }
    friend constexpr Date operator+(Date lhs, int days) { return lhs += days; }
    friend constexpr Date operator-(Date lhs, int days) { return lhs -= days; }

    /// @}

    ///
    /// @brief Returns the number of days between two dates, both of which are required to be set.
    ///
    /// @param[in] lhs The date to count to.
    /// @param[in] rhs The date to count from.
    /// @return The number of days, negative when @p lhs is the earlier date.
    ///
    friend constexpr long operator-(Date lhs, Date rhs) { return static_cast<long>(lhs.days_) - rhs.days_; }

    ///
    /// @name Comparison
    ///
    /// Two unset dates are equal, and an unset date is after every other date.
    ///
    /// @param[in] lhs The first date.
    /// @param[in] rhs The second date.
    /// @return true if the comparison holds.
    ///
    /// @{

    friend constexpr bool operator==(Date lhs, Date rhs) { return lhs.days_ == rhs.days_; }
    friend constexpr bool operator!=(Date lhs, Date rhs) { return !(lhs == rhs); }
    friend constexpr bool operator<(Date lhs, Date rhs) { return lhs.days_ < rhs.days_; }
    friend constexpr bool operator>(Date lhs, Date rhs) { return rhs < lhs; }
    friend constexpr bool operator<=(Date lhs, Date rhs) { return !(rhs < lhs); }
    friend constexpr bool operator>=(Date lhs, Date rhs) { return !(lhs < rhs); }

    /// @}

private:
    friend class Instant;

    static constexpr std::int32_t unset = std::numeric_limits<std::int32_t>::max(); ///< The value of an unset date.

    ///
    /// @brief Returns the value of the date moved by a number of days.
    ///
    /// The result is kept within a limit, so that it fits in 32 bits, and its microseconds in 64 bits. The years 1400
    /// to 9999 are well inside this limit.
    ///
    /// @param[in] days The number of days, possibly negative.
    /// @return The days since 1970-01-01; unset if the date is unset.
    ///
    constexpr std::int32_t moved_by(std::int64_t days) const {
        constexpr std::int64_t limit = 10000000;
        if (is_unset()) {
            return unset;
        }
        const std::int64_t sum = days_ + days;
        return static_cast<std::int32_t>(sum > limit ? limit : (sum < -limit ? -limit : sum));
    }

    ///
    /// @brief Returns the days since 1970-01-01, after a check of the date.
    ///
    /// @return The number of days, negative before 1970.
    /// @throws std::out_of_range if the date is unset, or outside the range of years.
    ///
    long days_in_range() const;

    std::int32_t days_{unset}; ///< The days since 1970-01-01, or unset.
};

///
/// @brief A point in time, as a date and a time of day, with a resolution of one microsecond; unset by default.
///
/// The type holds no time zone. ecFlow uses it for:
///  - the current time, in UTC;
///  - the calendar of a suite, which a clock attribute can shift or set;
///  - the dates and times written in definitions, such as those of a repeat.
///
/// An unset value stays unset when a duration is added or subtracted.
///
class Instant {
public:
    ///
    /// @brief The value as held: a count of microseconds since 1970 in 64 bits, on every platform.
    ///
    /// The largest value stands for an unset instant.
    ///
    using time_point_t = std::chrono::time_point<std::chrono::system_clock, Duration::duration_t>;

    ///
    /// @brief Creates an unset instant.
    ///
    constexpr Instant() = default;

    ///
    /// @brief Creates an instant from a time point of the standard library.
    ///
    /// The range of years is not checked: the functions of the result have a meaning only in the years 1400 to 9999.
    ///
    /// @param[in] value The time point, in UTC, in microseconds or a coarser unit. A finer unit requires an explicit
    /// rounding; this includes std::chrono::system_clock::now() with libstdc++. The largest value of time_point_t makes
    /// an unset instant.
    ///
    explicit constexpr Instant(time_point_t value)
        : value_(value) {}

    ///
    /// @brief Creates the instant of the midnight that starts a date.
    ///
    /// @param[in] date The date; the result is unset if the date is unset.
    ///
    explicit Instant(Date date);

    ///
    /// @brief Creates an instant from an offset to the midnight that starts a date.
    ///
    /// @param[in] date The date; the result is unset if the date is unset.
    /// @param[in] offset The offset, which can exceed one day or be negative; the result is unset if it is unset.
    ///
    Instant(Date date, Duration offset);

    ///
    /// @brief Returns the current time in UTC, in whole seconds.
    ///
    /// @return The instant.
    ///
    static Instant utc_now_seconds();

    ///
    /// @brief Returns the current time in UTC, in microseconds.
    ///
    /// @return The instant.
    ///
    static Instant utc_now_microseconds();

    ///
    /// @brief Reads an instant from a text such as `2012-Jul-16 16:19:35.000001`.
    ///
    /// @param[in] text A date as accepted by Date::from_simple_string, a space, and a time of day as accepted by
    /// Duration::from_simple_string.
    /// @return The instant, never unset.
    /// @throws std::out_of_range if a part is missing, the date does not exist, or it is outside the range of years.
    /// @throws std::exception if the text is not an instant; this includes the text of an unset instant.
    ///
    static Instant from_simple_string(const std::string& text);

    ///
    /// @brief Reads an instant from a text such as `20120716T161935`.
    ///
    /// @param[in] text The text, as `YYYYMMDDTHHMMSS`.
    /// @return The instant, never unset.
    /// @throws std::out_of_range if the date does not exist, or is outside the range of years.
    /// @throws std::exception if the text is not an instant; this includes the text of an unset instant.
    ///
    static Instant from_iso_string(const std::string& text);

    ///
    /// @brief Tells whether the instant is unset.
    ///
    /// @return true if the instant has no value.
    ///
    constexpr bool is_unset() const { return value_ == unset; }

    ///
    /// @brief Returns the instant as a time point of the standard library.
    ///
    /// @return The time point; the largest value of time_point_t if the instant is unset.
    ///
    constexpr time_point_t as_chrono() const { return value_; }

    ///
    /// @brief Returns the date.
    ///
    /// @return The date; unset if the instant is unset.
    ///
    Date date() const;

    ///
    /// @brief Returns the time elapsed since the midnight that starts the date.
    ///
    /// @return A duration from zero to less than one day; unset if the instant is unset.
    ///
    Duration time_of_day() const;

    ///
    /// @name Arithmetic
    ///
    /// The result is unset when any of the operands is unset.
    ///
    /// @param[in] lhs The instant to start from, or to count to.
    /// @param[in] rhs The duration to add or subtract, or the instant to count from.
    /// @return The instant moved by the duration, or the duration between two instants.
    ///
    /// @{

    constexpr Instant& operator+=(Duration rhs) {
        value_ = is_unset() || rhs.is_unset() ? unset : value_ + rhs.value_;
        return *this;
    }
    constexpr Instant& operator-=(Duration rhs) {
        value_ = is_unset() || rhs.is_unset() ? unset : value_ - rhs.value_;
        return *this;
    }
    friend constexpr Instant operator+(Instant lhs, Duration rhs) { return lhs += rhs; }
    friend constexpr Instant operator-(Instant lhs, Duration rhs) { return lhs -= rhs; }
    friend constexpr Duration operator-(Instant lhs, Instant rhs) { return difference(lhs, rhs); }

    /// @}

    ///
    /// @name Comparison
    ///
    /// Two unset instants are equal, and an unset instant is after every other one.
    ///
    /// @param[in] lhs The first instant.
    /// @param[in] rhs The second instant.
    /// @return true if the comparison holds.
    ///
    /// @{

    friend constexpr bool operator==(Instant lhs, Instant rhs) { return lhs.value_ == rhs.value_; }
    friend constexpr bool operator!=(Instant lhs, Instant rhs) { return !(lhs == rhs); }
    friend constexpr bool operator<(Instant lhs, Instant rhs) { return lhs.value_ < rhs.value_; }
    friend constexpr bool operator>(Instant lhs, Instant rhs) { return rhs < lhs; }
    friend constexpr bool operator<=(Instant lhs, Instant rhs) { return !(rhs < lhs); }
    friend constexpr bool operator>=(Instant lhs, Instant rhs) { return !(lhs < rhs); }

    /// @}

private:
    static constexpr time_point_t unset = time_point_t::max(); ///< The value of an unset instant.

    ///
    /// @brief Returns the duration between two instants.
    ///
    /// A member, because a friend function has no access to the private members of Duration.
    ///
    /// @param[in] lhs The instant to count to.
    /// @param[in] rhs The instant to count from.
    /// @return The duration, negative when @p lhs is the earlier instant; unset if any of the instants is unset.
    ///
    static constexpr Duration difference(Instant lhs, Instant rhs) {
        return Duration(lhs.is_unset() || rhs.is_unset() ? Duration::unset : lhs.value_ - rhs.value_);
    }

    ///
    /// @brief Returns the same instant, after a check of its date.
    ///
    /// @return The instant, never unset.
    /// @throws std::out_of_range if the instant is unset, or its date is outside the range of years.
    ///
    Instant in_range() const;

    time_point_t value_{unset}; ///< The time since 1970-01-01T00:00:00, in microseconds, or unset.
};

// The texts below are stored in checkpoints, exchanged between client and server, and read by scripts: they cannot
// change. The names of the months are in English, whatever the locale. An unset value is written `not-a-date-time`. A
// fraction of a second is written only when it is not zero, with six digits.

///
/// @brief Returns the text of a duration, as `[-]HH:MM:SS[.ffffff]`.
///
/// @param[in] value The duration, whose hours take more than two digits when needed.
/// @return The text.
///
std::string to_simple_string(Duration value);

///
/// @brief Returns the text of a date, as `YYYY-Mon-DD`.
///
/// @param[in] value The date, possibly unset.
/// @return The text.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::string to_simple_string(Date value);

///
/// @brief Returns the text of an instant, as `YYYY-Mon-DD HH:MM:SS[.ffffff]`.
///
/// @param[in] value The instant, possibly unset.
/// @return The text.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::string to_simple_string(Instant value);

///
/// @brief Returns the basic ISO text of a duration, as `[-]HHMMSS[.ffffff]`.
///
/// @param[in] value The duration, whose hours take more than two digits when needed.
/// @return The text.
///
std::string to_iso_string(Duration value);

///
/// @brief Returns the basic ISO text of a date, as `YYYYMMDD`.
///
/// @param[in] value The date, possibly unset.
/// @return The text.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::string to_iso_string(Date value);

///
/// @brief Returns the basic ISO text of an instant, as `YYYYMMDDTHHMMSS[.ffffff]`.
///
/// @param[in] value The instant, possibly unset.
/// @return The text.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::string to_iso_string(Instant value);

///
/// @brief Returns the extended ISO text of an instant, as `YYYY-MM-DDTHH:MM:SS[.ffffff]`.
///
/// @param[in] value The instant, possibly unset.
/// @return The text.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::string to_iso_extended_string(Instant value);

///
/// @brief Writes the same text as to_simple_string.
///
/// @param[in,out] os The stream to write to.
/// @param[in] value The duration.
/// @return The stream.
///
std::ostream& operator<<(std::ostream& os, Duration value);

///
/// @brief Writes the same text as to_simple_string.
///
/// @param[in,out] os The stream to write to.
/// @param[in] value The date, possibly unset.
/// @return The stream.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::ostream& operator<<(std::ostream& os, Date value);

///
/// @brief Writes the same text as to_simple_string.
///
/// @param[in,out] os The stream to write to.
/// @param[in] value The instant, possibly unset.
/// @return The stream.
/// @throws std::out_of_range if the date is outside the range of years.
///
std::ostream& operator<<(std::ostream& os, Instant value);

} // namespace ecf
