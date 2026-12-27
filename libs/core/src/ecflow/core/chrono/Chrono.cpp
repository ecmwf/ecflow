// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/chrono/Chrono.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ostream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "ecflow/core/Converter.hpp"

namespace ecf {

namespace {

constexpr int first_year = 1400; ///< The first year of a valid date.
constexpr int last_year  = 9999; ///< The last year of a valid date.

constexpr std::int64_t us_per_second = 1000000;                      ///< Microseconds in one second.
constexpr std::int64_t us_per_day    = 24 * 60 * 60 * us_per_second; ///< Microseconds in one day.

constexpr std::size_t fraction_digits = 6; ///< Digits in the fraction of a second.

const char* const unset_text = "not-a-date-time"; ///< The text of an unset duration, date or instant.

///
/// @brief The short names of the months, as written in the texts.
///
constexpr std::array<const char*, 12>
    month_names{"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

///
/// @brief The full names of the months, in lower case, as compared with the texts read.
///
/// The first three letters of each one are its short name.
///
constexpr std::array<const char*, 12> full_month_names{"january",
                                                       "february",
                                                       "march",
                                                       "april",
                                                       "may",
                                                       "june",
                                                       "july",
                                                       "august",
                                                       "september",
                                                       "october",
                                                       "november",
                                                       "december"};

//
// The conversion between a date and the number of days since 1970-01-01. The years are counted from March, so that the
// leap day is the last day of a year, and in eras of 400 years, which all have the same number of days. Reference:
// https://howardhinnant.github.io/date_algorithms.html
//

///
/// @brief The parts of a date, which are not checked.
///
struct YearMonthDay
{
    int year;  ///< The year, such as 2012.
    int month; ///< The month, from 1 to 12.
    int day;   ///< The day of the month, from 1.
};

constexpr long days_per_era          = 146097; ///< Days in one era of 400 years.
constexpr long days_from_era_to_1970 = 719468; ///< Days from 1 March of the year 0 to 1 January 1970.

///
/// @brief Returns the number of days from 1 January 1970 to a date.
///
/// @param[in] value The date, not before 1 March of the year 0.
/// @return The number of days, negative before 1970.
///
constexpr long to_days(YearMonthDay value) {
    const long year        = value.month <= 2 ? value.year - 1 : value.year; // never negative
    const long era         = year / 400;
    const long year_of_era = year % 400;
    const long month       = (value.month + 9) % 12; // from March
    const long day_of_year = (153 * month + 2) / 5 + value.day - 1;
    const long day_of_era  = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * days_per_era + day_of_era - days_from_era_to_1970;
}

///
/// @brief Returns the date at a number of days from 1 January 1970; the inverse of to_days.
///
/// @param[in] days The number of days, not before 1 March of the year 0.
/// @return The parts of the date.
///
constexpr YearMonthDay to_year_month_day(long days) {
    const long shifted     = days + days_from_era_to_1970; // never negative
    const long era         = shifted / days_per_era;
    const long day_of_era  = shifted % days_per_era;
    const long year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    const long day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const long month       = (5 * day_of_year + 2) / 153; // from March
    const long day         = day_of_year - (153 * month + 2) / 5 + 1;
    const long civil_month = month < 10 ? month + 3 : month - 9;
    const long year        = era * 400 + year_of_era + (civil_month <= 2 ? 1 : 0);
    return {static_cast<int>(year), static_cast<int>(civil_month), static_cast<int>(day)};
}

constexpr long first_day          = to_days({first_year, 1, 1});  ///< The first valid date, in days since 1970-01-01.
constexpr long last_day           = to_days({last_year, 12, 31}); ///< The last valid date, in days since 1970-01-01.
constexpr long julian_day_of_1970 = 2440588;                      ///< The Julian day number of 1970-01-01.

///
/// @brief Returns the last day of a month, in the Gregorian calendar.
///
/// @param[in] year The year, which matters for February only.
/// @param[in] month The month, from 1 to 12.
/// @return The day, from 28 to 31.
///
constexpr int last_day_of_month(int year, int month) {
    if (month == 2) {
        return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0 ? 29 : 28;
    }
    return month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
}

// The messages of the errors are part of those shown to the users

///
/// @brief Refuses a date outside the range of years.
///
/// @throws std::out_of_range always.
///
[[noreturn]] void refuse_year() {
    throw std::out_of_range("Year is out of valid range: 1400..9999");
}

//
// The reading of texts. The numbers are read by convert_to, which also accepts a sign.
//

///
/// @brief Splits a text into its parts.
///
/// @param[in] text The text.
/// @param[in] separators The characters that separate the parts; several of them in a row count as one.
/// @return The parts, none of them empty; no parts when the text has only separators.
///
std::vector<std::string> split(const std::string& text, const char* separators) {
    std::vector<std::string> parts;
    for (auto start = text.find_first_not_of(separators); start != std::string::npos;) {
        const auto end = text.find_first_of(separators, start);
        parts.push_back(text.substr(start, end - start));
        start = text.find_first_not_of(separators, end);
    }
    return parts;
}

///
/// @brief Splits a text at the first separator.
///
/// @param[in] text The text.
/// @param[in] separator The separator, whose first occurrence is in neither part.
/// @return The text before and the text after the separator; the second one is empty when there is no separator.
///
std::pair<std::string, std::string> split_in_two(const std::string& text, char separator) {
    const auto at = text.find(separator);
    return {text.substr(0, at), at == std::string::npos ? std::string() : text.substr(at + 1)};
}

///
/// @brief Reads a month.
///
/// @param[in] text A number, or an English name, short or full, in any case; not empty.
/// @return The number read, which is not checked, or the month with that name; 13 when no month has that name.
/// @throws std::exception if the text starts with a digit but is not a number.
///
int to_month(const std::string& text) {
    if (text.front() >= '0' && text.front() <= '9') {
        return convert_to<unsigned short>(text);
    }
    std::string name = text;
    std::transform(name.begin(), name.end(), name.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    for (std::size_t i = 0; i < full_month_names.size(); ++i) {
        const std::string full = full_month_names[i];
        if (name == full || name == full.substr(0, 3)) {
            return static_cast<int>(i) + 1;
        }
    }
    return 13; // refused by the constructor of Date
}

///
/// @brief Reads the digits after the decimal point of a second.
///
/// @param[in] digits The digits; those after the sixth are ignored.
/// @return The fraction, in microseconds.
/// @throws std::exception if the text is not a number.
///
std::int64_t to_microseconds(const std::string& digits) {
    auto value = convert_to<std::int64_t>(digits.substr(0, fraction_digits));
    for (auto i = digits.size(); i < fraction_digits; ++i) {
        value *= 10;
    }
    return value;
}

//
// The writing of texts
//

///
/// @brief Returns a number as text, with zeros on the left up to a width.
///
/// @param[in] value The number, not negative.
/// @param[in] width The least number of digits; a longer number is not cut.
/// @return The text.
///
std::string padded(std::int64_t value, std::size_t width) {
    std::string text = std::to_string(value);
    return text.size() < width ? std::string(width - text.size(), '0') + text : text;
}

///
/// @brief Returns the text of a duration, with a given separator between the hours, minutes and seconds.
///
/// @param[in] value The duration, possibly negative or unset.
/// @param[in] separator The separator, which can be empty.
/// @return The text; a fraction of a second is written only when it is not zero, with six digits.
///
std::string to_text(Duration value, const char* separator) {
    if (value.is_unset()) {
        return unset_text;
    }
    std::string text = value.is_negative() ? "-" : "";
    text += padded(std::abs(value.hours()), 2);
    text += separator + padded(std::abs(value.minutes()), 2);
    text += separator + padded(std::abs(value.seconds()), 2);
    if (const auto fraction = std::abs(value.total_microseconds() % us_per_second); fraction != 0) {
        text += '.' + padded(fraction, fraction_digits);
    }
    return text;
}

} // namespace

Duration Duration::from_parts(std::int64_t hours, std::int64_t minutes, std::int64_t seconds, std::int64_t us) {
    const std::int64_t total = std::abs(hours) * us_per_hour + std::abs(minutes) * us_per_minute +
                               std::abs(seconds) * us_per_second + std::abs(us);
    return Duration(duration_t(hours < 0 || minutes < 0 || seconds < 0 || us < 0 ? -total : total));
}

Duration::Duration(long hours, long minutes, long seconds)
    : Duration(from_parts(hours, minutes, seconds, 0)) {
}

Duration Duration::from_simple_string(const std::string& text) {
    const bool negative = text.at(0) == '-';
    const auto parts    = split(text, "-:,.");
    const long hours    = parts.empty() ? 0 : convert_to<int>(parts[0]);
    const long minutes  = parts.size() < 2 ? 0 : convert_to<unsigned short>(parts[1]);
    const long seconds  = parts.size() < 3 ? 0 : convert_to<unsigned short>(parts[2]);
    const auto us       = parts.size() < 4 ? 0 : to_microseconds(parts[3]);
    const auto value    = from_parts(hours, minutes, seconds, us);
    return negative ? Duration() - value : value;
}

Date::Date(int year, int month, int day) {
    if (year < first_year || year > last_year) {
        refuse_year();
    }
    if (month < 1 || month > 12) {
        throw std::out_of_range("Month number is out of range 1..12");
    }
    if (day < 1 || day > 31) {
        throw std::out_of_range("Day of month value is out of range 1..31");
    }
    if (day > last_day_of_month(year, month)) {
        throw std::out_of_range("Day of month is not valid for year");
    }
    days_ = static_cast<std::int32_t>(to_days({year, month, day}));
}

Date Date::utc_today() {
    return Instant::utc_now_seconds().date();
}

Date Date::from_simple_string(const std::string& text) {
    const auto parts = split(text, ",-. /");
    const int year   = parts.empty() ? 0 : convert_to<unsigned short>(parts[0]);
    const int month  = parts.size() < 2 ? 0 : to_month(parts[1]);
    const int day    = parts.size() < 3 ? 0 : convert_to<unsigned short>(parts[2]);
    return Date(year, month, day);
}

Date Date::from_iso_string(const std::string& text) {
    // The last part can be one digit short, as in the previous versions of ecFlow: 2012071 is 1 July 2012
    const auto part = [&text](std::size_t start, std::size_t length) {
        return text.size() + 1 < start + length ? 0 : int{convert_to<unsigned short>(text.substr(start, length))};
    };
    const int year  = part(0, 4);
    const int month = part(4, 2);
    const int day   = part(6, 2);
    return Date(year, month, day);
}

long Date::days_in_range() const {
    if (days_ < first_day || days_ > last_day) { // includes an unset date
        refuse_year();
    }
    return days_;
}

int Date::year() const {
    return to_year_month_day(days_in_range()).year;
}

int Date::month() const {
    return to_year_month_day(days_in_range()).month;
}

int Date::day() const {
    return to_year_month_day(days_in_range()).day;
}

int Date::day_of_week() const {
    return static_cast<int>((julian_day() + 1) % 7);
}

int Date::day_of_year() const {
    return static_cast<int>(days_in_range() - to_days({year(), 1, 1}) + 1);
}

long Date::julian_day() const {
    return days_in_range() + julian_day_of_1970;
}

Date Date::end_of_month() const {
    const auto [year, month, day] = to_year_month_day(days_in_range());
    return *this + (last_day_of_month(year, month) - day);
}

Instant::Instant(Date date)
    : Instant(date, Duration()) {
}

Instant::Instant(Date date, Duration offset)
    : value_(date.is_unset() || offset.is_unset()
                 ? unset
                 : time_point_t(Duration::duration_t(date.days_ * us_per_day) + offset.value_)) {
}

Instant Instant::utc_now_seconds() {
    const auto now = utc_now_microseconds();
    return now - Duration(now.value_.time_since_epoch() % std::chrono::seconds(1));
}

Instant Instant::utc_now_microseconds() {
    return Instant(std::chrono::time_point_cast<time_point_t::duration>(std::chrono::system_clock::now()));
}

Instant Instant::from_simple_string(const std::string& text) {
    const auto [date, time] = split_in_two(text, ' ');
    const auto day          = Date::from_simple_string(date);
    return Instant(day, Duration::from_simple_string(time)).in_range();
}

Instant Instant::from_iso_string(const std::string& text) {
    if (text.empty() || text.front() < '0' || text.front() > '9') {
        throw std::invalid_argument("Not a date and time: " + text);
    }
    const auto [date, time] = split_in_two(text, 'T');
    const auto day          = Date::from_iso_string(date);

    const bool negative      = time.at(0) == '-';
    const std::string digits = time.substr(negative ? 1 : 0);
    const long hours         = digits.empty() ? 0 : convert_to<int>(digits.substr(0, 2));
    const long minutes       = digits.size() < 3 ? 0 : convert_to<short>(digits.substr(2, 2));
    const long seconds       = digits.size() < 5 ? 0 : convert_to<short>(digits.substr(4, 2));
    const auto fraction      = digits.size() < 8 ? 0 : to_microseconds(digits.substr(7)); // after the point

    const auto offset = Duration::from_parts(hours, minutes, seconds, fraction);
    return Instant(day, negative ? Duration() - offset : offset).in_range();
}

Instant Instant::in_range() const {
    (void)date().days_in_range();
    return *this;
}

Date Instant::date() const {
    if (is_unset()) {
        return Date();
    }
    // Rounded down, so that the time of day is never negative
    const std::int64_t us   = value_.time_since_epoch().count();
    const std::int64_t days = us / us_per_day - (us % us_per_day < 0 ? 1 : 0);
    Date date;
    date.days_ = static_cast<std::int32_t>(days);
    return date;
}

Duration Instant::time_of_day() const {
    if (is_unset()) {
        return Duration(Duration::unset);
    }
    const std::int64_t rest = value_.time_since_epoch().count() % us_per_day;
    return Duration(Duration::duration_t(rest < 0 ? rest + us_per_day : rest));
}

std::string to_simple_string(Duration value) {
    return to_text(value, ":");
}

std::string to_simple_string(Date value) {
    if (value.is_unset()) {
        return unset_text;
    }
    const auto month = static_cast<std::size_t>(value.month());
    return padded(value.year(), 4) + '-' + month_names[month - 1] + '-' + padded(value.day(), 2);
}

std::string to_simple_string(Instant value) {
    if (value.is_unset()) {
        return unset_text;
    }
    return to_simple_string(value.date()) + ' ' + to_simple_string(value.time_of_day());
}

std::string to_iso_string(Duration value) {
    return to_text(value, "");
}

std::string to_iso_string(Date value) {
    if (value.is_unset()) {
        return unset_text;
    }
    return padded(value.year(), 4) + padded(value.month(), 2) + padded(value.day(), 2);
}

std::string to_iso_string(Instant value) {
    if (value.is_unset()) {
        return unset_text;
    }
    return to_iso_string(value.date()) + 'T' + to_iso_string(value.time_of_day());
}

std::string to_iso_extended_string(Instant value) {
    if (value.is_unset()) {
        return unset_text;
    }
    const Date date = value.date();
    return padded(date.year(), 4) + '-' + padded(date.month(), 2) + '-' + padded(date.day(), 2) + 'T' +
           to_simple_string(value.time_of_day());
}

std::ostream& operator<<(std::ostream& os, Duration value) {
    return os << to_simple_string(value);
}

std::ostream& operator<<(std::ostream& os, Date value) {
    return os << to_simple_string(value);
}

std::ostream& operator<<(std::ostream& os, Instant value) {
    return os << to_simple_string(value);
}

} // namespace ecf
