// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <string>
#include <utility>

namespace ecf::http {

class BasicAuth {
public:
    ///
    /// @brief Returns the credentials of an HTTP Basic authorisation (RFC 7617).
    ///
    /// The decoded token is split at its first colon: the user precedes it, and the password, which can be empty or
    /// hold colons, follows it.
    ///
    /// @param[in] token The credentials of the Authorization header, encoded in base64.
    /// @return The user and the encrypted password, or no value when the token is not valid base64, holds a control
    ///         character or no colon, names no user, or when PasswordEncryption::encrypt throws. Never throws.
    ///
    static std::optional<std::pair<std::string, std::string>> get_credentials(const std::string& token) noexcept;
};

} // namespace ecf::http
