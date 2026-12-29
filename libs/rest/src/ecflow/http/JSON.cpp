// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/http/JSON.hpp"

#include <array>
#include <cstdio>
#include <limits>

#include "ecflow/core/Converter.hpp"

namespace ecf::http {

namespace {

///
/// @brief Writes a number with the 17 significant digits that identify it, e.g. 0.10000000000000001 for 0.1.
///
///
/// @param[in] value The number to write.
/// @return The number in decimal, or with an exponent when it is very large or very small, without trailing zeros.
///
std::string to_text(double value) {
    std::array<char, 32> buffer{}; // At most 24 characters: a sign, 17 digits, a decimal point, and an exponent
    std::snprintf(buffer.data(), buffer.size(), "%.*g", std::numeric_limits<double>::max_digits10, value);
    return buffer.data();
}

} // namespace

std::string json_type_to_string(const ojson& j) {
    switch (j.type()) {
        case ojson::value_t::null:
            return "null";
        case ojson::value_t::boolean:
            return (j.get<bool>()) ? "true" : "false";
        case ojson::value_t::string:
            return j.get<std::string>();
        case ojson::value_t::binary:
            return j.dump();
        case ojson::value_t::array:
        case ojson::value_t::object:
            return j.dump();
        case ojson::value_t::discarded:
            return "discarded";
        case ojson::value_t::number_integer:
            return ecf::convert_to<std::string>(j.get<int>());
        case ojson::value_t::number_unsigned:
            return ecf::convert_to<std::string>(j.get<unsigned int>());
        case ojson::value_t::number_float:
            return to_text(j.get<double>());
        default:
            return std::string();
    }
}

} // namespace ecf::http
