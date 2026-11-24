// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/os/PersonaEligibility.hpp"

namespace ecf::os {

Result<OsIdentity> PersonaEligibility::check(const std::string& user) const {
    auto account = db_.find_user(user);
    if (!account) {
        return Result<OsIdentity>::failure("The Persona '" + user + "' names an unknown account");
    }
    if (account->uid == 0) {
        return Result<OsIdentity>::failure("The Persona '" + user +
                                           "' names the superuser (user id 0), which cannot run commands as a Persona");
    }
    if (account->uid == server_uid_) {
        return Result<OsIdentity>::failure("The Persona '" + user +
                                           "' names the server account, which cannot run commands as a Persona");
    }
    return Result<OsIdentity>::success(
        OsIdentity{account->name, account->uid, account->gid, db_.groups_of(*account), account->home, account->shell});
}

} // namespace ecf::os
