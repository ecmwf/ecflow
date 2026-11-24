// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/os/PersonaEligibility.hpp"

#include <algorithm>
#include <vector>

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

std::optional<std::string>
check_default_persona(const std::string& user, const AccountDatabase& db, const Privileges& privileges) {
    auto identity = PersonaEligibility(db, privileges.user_ids().real).check(user);
    if (!identity.ok()) {
        return "The default Persona cannot be used: " + identity.reason();
    }
    const OsIdentity account         = identity.value();
    const GroupIds ids               = privileges.group_ids();
    std::vector<gid_t> server_groups = privileges.supplementary_groups();
    server_groups.push_back(ids.real);
    server_groups.push_back(ids.effective);
    std::vector<gid_t> account_groups = account.groups;
    account_groups.push_back(account.gid);
    for (const gid_t group : account_groups) {
        if (std::find(server_groups.begin(), server_groups.end(), group) != server_groups.end()) {
            return "The default Persona cannot be used: the account '" + user + "' is in the group " +
                   std::to_string(group) +
                   " of the server, through which its commands would reach the files of the server";
        }
    }
    return std::nullopt;
}

} // namespace ecf::os
