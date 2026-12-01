// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <utility>

#include "ecflow/core/ErrorCode.hpp"

namespace ecf {

///
/// @brief Reports a request denied by the authorisation of the server, with the code PERMISSION_DENIED.
///
/// It derives from CodedError, and so from std::runtime_error, which clients raise for every other refused request.
///
class PermissionDenied : public CodedError {
public:
    ///
    /// @brief Constructs a denial.
    ///
    /// @param[in] description Client-facing diagnostic.
    /// @param[in] message Unformatted server diagnostic; empty for a locally constructed denial.
    /// @throws std::bad_alloc if storing the diagnostic fails.
    ///
    explicit PermissionDenied(const std::string& description, std::string message = {})
        : CodedError(description, static_cast<int>(ErrorCode::PERMISSION_DENIED), std::move(message)) {}
};

} // namespace ecf
