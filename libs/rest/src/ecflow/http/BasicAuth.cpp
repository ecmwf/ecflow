// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/http/BasicAuth.hpp"

#include <algorithm>

#include "ecflow/core/Base64.hpp"
#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/http/HttpServerException.hpp"

namespace ecf::http {

std::optional<std::pair<std::string, std::string>> BasicAuth::get_credentials(const std::string& token) noexcept {
    try {
        if (!validate_base64(token)) {
            return std::nullopt;
        }
        const std::string decoded = decode_base64(token);
        // RFC 7617 excludes control characters; a NUL would also cut the password short when it is encrypted
        if (std::any_of(decoded.begin(), decoded.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; })) {
            return std::nullopt;
        }
        const auto colon = decoded.find(':');
        if (colon == std::string::npos || colon == 0) {
            return std::nullopt;
        }
        std::string user     = decoded.substr(0, colon);
        std::string password = PasswordEncryption::encrypt(decoded.substr(colon + 1), user);
        return std::make_pair(std::move(user), std::move(password));
    }
    catch (const std::exception&) {
        return std::nullopt;
    }
}

} // namespace ecf::http
