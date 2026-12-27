// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <string>

#include "ecflow/core/chrono/Chrono.hpp"

//
// The dates, times and steps of `repeat datetime` and `repeat datetimelist`. Their texts and limits differ from those
// of the other dates and times of ecFlow, and are part of the definitions, the checkpoints and the protocol between
// client and server: they cannot change.
//

namespace ecf::repeat {

///
/// @brief The largest number of seconds, in either direction, that a date and time or a step can hold when it is saved.
///
/// Both are saved as a count of nanoseconds in 64 bits. A date and time is counted from 1970, so that it can be saved
/// from 16770921T001244 to 22620411T234716.
///
inline constexpr std::chrono::seconds largest_saved_seconds =
    std::chrono::duration_cast<std::chrono::seconds>(std::chrono::nanoseconds::max());

///
/// @brief Checks that a date and time can be saved.
///
/// @param[in] seconds The date and time, in seconds since 1970.
/// @param[in] context The start of the message of the error.
/// @throws std::runtime_error when the count of nanoseconds used by the saved form cannot hold the date and time
///
void require_savable(long seconds, const std::string& context);

///
/// @brief Creates a date and time from the seconds since 1970.
///
/// @param[in] seconds The number of seconds, negative before 1970.
/// @return The date and time.
///
constexpr Instant from_seconds(long seconds) {
    return Instant(Instant::time_point_t(std::chrono::seconds(seconds)));
}

///
/// @brief Returns the seconds since 1970.
///
/// @param[in] value The date and time, not unset.
/// @return The number of seconds, cut towards zero.
///
constexpr long to_seconds(Instant value) {
    return std::chrono::duration_cast<std::chrono::seconds>(value.as_chrono().time_since_epoch()).count();
}

///
/// @name Whole seconds
///
/// The repeats work in whole seconds, while the types hold microseconds.
///
/// @param[in] value The date and time or the step, not unset.
/// @return The same value without the fraction of a second, cut towards zero.
///
/// @{

constexpr Instant whole_seconds(Instant value) {
    return from_seconds(to_seconds(value));
}
constexpr Duration whole_seconds(Duration value) {
    return Duration::of_seconds(value.total_seconds());
}

/// @}

///
/// @brief Reads a date and time from a text such as `20120716T161935`.
///
/// The rest of the text is ignored. The time cannot be omitted, except with libc++.
///
/// @param[in] text The text, as `YYYYMMDDTHHMMSS`.
/// @return The date and time, never unset.
/// @throws std::runtime_error if the text is not a date and time, or the date does not exist.
///
Instant parse_instant(const std::string& text);

///
/// @brief Reads a step given as [+|-]H[:MM[:SS]].
///
/// The hours are any number of digits; the minutes and seconds are less than 60. A sign applies to the whole
/// step, and is accepted either:
///
///   - at the start of the text (e.g. -00:30:00 is minus 30 minutes); or
///   - on the first non-zero field after zero fields (e.g. 00:-30:00), as written by format().
///
/// @param[in] text The text.
/// @return The step, in whole seconds, never unset.
/// @throws std::runtime_error if the text is empty, has an empty or non-numeric field, more than three fields,
///         minutes or seconds of 60 or more, a sign anywhere else, or exceeds the range of Duration.
///
Duration parse_duration(const std::string& text);

///
/// @brief Returns the text of a date and time, as `YYYYMMDDTHHMMSS`.
///
/// @param[in] value The date and time, not unset, cut to whole seconds.
/// @return The text.
///
std::string format(Instant value);

///
/// @brief Returns the text of a step, as `HH:MM:SS`.
///
/// A negative step has the sign on its first non-zero field, and a negative field is not padded after the sign:
/// `-1:30:00`, `00:-30:00`.
///
/// @param[in] value The step, not unset, cut to whole seconds.
/// @return The text.
///
std::string format(Duration value);

} // namespace ecf::repeat
