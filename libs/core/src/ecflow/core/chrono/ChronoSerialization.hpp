// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>

#include <cereal/archives/json.hpp>
#include <cereal/details/traits.hpp>

#include "ecflow/core/chrono/Chrono.hpp"

//
// The functions that save and load dates and times as JSON. The names `duration`, `ptime` and `date`, and the texts,
// are part of the format of the checkpoints and of the protocol between client and server: they cannot change.
//

namespace cereal {

///
/// @brief Saves a duration as a text, in the field `duration`.
///
/// @tparam Archive The type of the archive, such as cereal::JSONOutputArchive.
/// @param[in,out] ar The archive to write to.
/// @param[in] value The duration.
///
template <class Archive, traits::EnableIf<traits::is_text_archive<Archive>::value> = traits::sfinae>
void save(Archive& ar, const ecf::Duration& value) {
    ar(cereal::make_nvp("duration", ecf::to_simple_string(value)));
}

///
/// @brief Loads a duration from the text written by save.
///
/// @tparam Archive The type of the archive, such as cereal::JSONInputArchive.
/// @param[in,out] ar The archive to read from.
/// @param[out] value The duration.
/// @throws std::exception if the text is not a duration; this includes the text of an unset value.
///
template <class Archive, traits::EnableIf<traits::is_text_archive<Archive>::value> = traits::sfinae>
void load(Archive& ar, ecf::Duration& value) {
    std::string text;
    ar(text);
    value = ecf::Duration::from_simple_string(text);
}

///
/// @brief Saves an instant as a text, in the field `ptime`.
///
/// @tparam Archive The type of the archive, such as cereal::JSONOutputArchive.
/// @param[in,out] ar The archive to write to.
/// @param[in] value The instant.
/// @throws std::out_of_range if the date is outside the range of years.
///
template <class Archive, traits::EnableIf<traits::is_text_archive<Archive>::value> = traits::sfinae>
void save(Archive& ar, const ecf::Instant& value) {
    ar(cereal::make_nvp("ptime", ecf::to_simple_string(value)));
}

///
/// @brief Loads an instant from the text written by save.
///
/// @tparam Archive The type of the archive, such as cereal::JSONInputArchive.
/// @param[in,out] ar The archive to read from.
/// @param[out] value The instant.
/// @throws std::exception if the text is not an instant; this includes the text of an unset value.
///
template <class Archive, traits::EnableIf<traits::is_text_archive<Archive>::value> = traits::sfinae>
void load(Archive& ar, ecf::Instant& value) {
    std::string text;
    ar(text);
    value = ecf::Instant::from_simple_string(text);
}

///
/// @brief Saves a date as a text, in the field `date`.
///
/// @tparam Archive The type of the archive, such as cereal::JSONOutputArchive.
/// @param[in,out] ar The archive to write to.
/// @param[in] value The date.
/// @throws std::out_of_range if the date is outside the range of years.
///
template <class Archive, traits::EnableIf<traits::is_text_archive<Archive>::value> = traits::sfinae>
void save(Archive& ar, const ecf::Date& value) {
    ar(cereal::make_nvp("date", ecf::to_simple_string(value)));
}

///
/// @brief Loads a date from the text written by save.
///
/// @tparam Archive The type of the archive, such as cereal::JSONInputArchive.
/// @param[in,out] ar The archive to read from.
/// @param[out] value The date.
/// @throws std::exception if the text is not a date; this includes the text of an unset value.
///
template <class Archive, traits::EnableIf<traits::is_text_archive<Archive>::value> = traits::sfinae>
void load(Archive& ar, ecf::Date& value) {
    std::string text;
    ar(text);
    value = ecf::Date::from_simple_string(text);
}

} // namespace cereal
