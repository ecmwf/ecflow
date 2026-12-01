// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

namespace ecf::test::scaffold {

namespace detail {

///
/// @brief Replaces, at any depth of @p value, every "ptime" member holding a string with a fixed time.
///
/// @param[in,out] value The JSON value to change.
///
inline void pin_cereal_times(nlohmann::ordered_json& value) {
    if (value.is_object()) {
        for (auto& [key, member] : value.items()) {
            if (key == "ptime" && member.is_string()) {
                member = "2026-Nov-23 00:00:00";
            }
            else {
                pin_cereal_times(member);
            }
        }
    }
    else if (value.is_array()) {
        for (auto& element : value) {
            pin_cereal_times(element);
        }
    }
}

} // namespace detail

///
/// @brief Returns the canonical form of a cereal JSON document, for comparing serialisations across builds.
///
/// @details The canonical form is the value under the single root member of the document, laid out in a fixed way,
///          with the order of the members preserved. It leaves out what depends on the build rather than on the
///          serialised data: the name of the root member (the mangled name of the type, which depends on the
///          standard library) and the layout (indented in debug builds only). The times of the calendars ("ptime"),
///          which depend on the moment the data was created, are pinned to a fixed value.
///
/// @param[in] json The cereal JSON document.
/// @return The canonical form of @p json.
/// @throws nlohmann::json::parse_error if @p json is not valid JSON.
/// @throws std::runtime_error if the document does not hold exactly one root member.
///
inline std::string canonical_cereal(const std::string& json) {
    auto document = nlohmann::ordered_json::parse(json);
    if (!document.is_object() || document.size() != 1) {
        throw std::runtime_error("canonical_cereal: expected a document with a single root member");
    }
    auto value = document.begin().value();
    detail::pin_cereal_times(value);
    return value.dump(1);
}

} // namespace ecf::test::scaffold
