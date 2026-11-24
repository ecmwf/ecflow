// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>

#include <sys/types.h>

#include "ecflow/core/Result.hpp"
#include "ecflow/core/os/AccountDatabase.hpp"

namespace ecf::os {

///
/// @brief Decides whether the account named by a Persona may run commands, and resolves its identity.
///
/// @details The account must exist, and be neither the superuser (user id 0) nor the account of the server (its user
///          id). The lookup is delegated to an AccountDatabase, queried by the server process only, before the child of
///          a command is created.
///
class PersonaEligibility {
public:
    ///
    /// @brief Creates the rules for a server running under the given account.
    ///
    /// @param[in] db The account database; must outlive this object.
    /// @param[in] server_uid The user identifier of the server account.
    ///
    PersonaEligibility(const AccountDatabase& db, uid_t server_uid)
        : db_(db),
          server_uid_(server_uid) {}

    ///
    /// @brief Checks that the account named by a Persona may run commands, and resolves its identity.
    ///
    /// @param[in] user The user name of the Persona.
    /// @return The resolved identity, with the primary and supplementary groups of the account; or the reason, naming
    ///         the user, why the account may not run commands.
    /// @throws std::runtime_error if the account database cannot be queried.
    ///
    Result<OsIdentity> check(const std::string& user) const;

private:
    const AccountDatabase& db_;
    uid_t server_uid_;
};

} // namespace ecf::os
