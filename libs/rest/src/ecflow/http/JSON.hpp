// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "nlohmann/json.hpp"

namespace ecf::http {

using ojson = nlohmann::ordered_json;

///
/// @brief Writes a JSON value as text.
///
/// An integer outside of the range of int, or of unsigned int when it is positive, is not preserved.
///
///
/// @param[in] j The JSON value.
/// @return The content of a string, without quotes; the decimal digits of an integer; any other number with up to 17
///         significant digits, and an exponent when it is very large or very small; "true", "false" or "null"; an array
///         or an object as JSON.
///
std::string json_type_to_string(const ojson& j);

} // namespace ecf::http
