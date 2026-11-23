// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/attribute/PersonaAttr.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "ecflow/core/Serialization.hpp"

namespace ecf {

namespace {

constexpr std::size_t max_name_length = 32;

bool is_portable_user_name(const std::string& name) noexcept {
    if (name.empty() || name.size() > max_name_length) {
        return false;
    }
    if (name.front() == '-') {
        return false;
    }
    // Explicit ASCII ranges, so that the validation does not depend on the locale of the process
    auto is_digit     = [](char c) { return c >= '0' && c <= '9'; };
    auto is_name_char = [&is_digit](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '.' || c == '_' || c == '-';
    };
    if (!std::all_of(name.begin(), name.end(), is_name_char)) {
        return false;
    }
    return !std::all_of(name.begin(), name.end(), is_digit);
}

} // namespace

PersonaAttr::PersonaAttr(std::string user)
    : user_(std::move(user)) {
}

PersonaAttr PersonaAttr::create(const std::string& user) {
    if (!is_portable_user_name(user)) {
        throw std::runtime_error("PersonaAttr::create: Invalid Persona '" + user +
                                 "': expected an account name of 1 to 32 letters, digits, '.', '_' or '-', not "
                                 "starting with '-', and not made of digits only");
    }
    return PersonaAttr{user};
}

bool PersonaAttr::is_valid(const std::string& user) noexcept {
    return is_portable_user_name(user);
}

std::string PersonaAttr::toString() const {
    std::string ret;
    write(ret);
    return ret;
}

void PersonaAttr::write(std::string& ret) const {
    ret += "persona ";
    ret += user_;
}

bool PersonaAttr::operator==(const PersonaAttr& rhs) const {
    return user_ == rhs.user_;
}

template <class Archive>
void PersonaAttr::serialize(Archive& ar) {
    ar(CEREAL_NVP(user_));
    if constexpr (Archive::is_loading::value) {
        if (!is_valid(user_)) {
            throw std::runtime_error("PersonaAttr::serialize: Invalid Persona '" + user_ + "' in archive");
        }
    }
}
CEREAL_TEMPLATE_SPECIALIZE(PersonaAttr);

} // namespace ecf
