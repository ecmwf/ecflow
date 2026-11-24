// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/core/os/AccountDatabase.hpp"

namespace ecf::test::scaffold {

///
/// @brief An in-memory account database, for tests that need several accounts without creating them.
///
class FakeAccountDatabase : public ecf::os::AccountDatabase {
public:
    ///
    /// @brief Adds a user account.
    ///
    /// @param[in] name The user name.
    /// @param[in] uid The user identifier.
    /// @param[in] gid The primary group identifier.
    /// @param[in] supplementary The supplementary group identifiers.
    /// @return This database, to chain calls.
    ///
    FakeAccountDatabase&
    add_user(const std::string& name, uid_t uid, gid_t gid, const std::vector<gid_t>& supplementary = {}) {
        users_[name]         = ecf::os::Account{name, uid, gid, "/home/" + name, "/bin/sh"};
        supplementary_[name] = supplementary;
        return *this;
    }

    ///
    /// @brief Makes the later lookups fail, as an unavailable database does.
    ///
    /// @param[in] users Whether the lookups of users fail, throwing std::runtime_error.
    /// @param[in] groups Whether the listings of groups fail, throwing std::runtime_error.
    /// @return This database, to chain calls.
    ///
    FakeAccountDatabase& fail_lookups(bool users, bool groups) {
        fail_users_  = users;
        fail_groups_ = groups;
        return *this;
    }

    /// @copydoc ecf::os::AccountDatabase::find_user
    std::optional<ecf::os::Account> find_user(const std::string& name) const override {
        if (fail_users_) {
            throw std::runtime_error("FakeAccountDatabase: the lookup of the user '" + name + "' failed");
        }
        auto found = users_.find(name);
        return found == users_.end() ? std::nullopt : std::optional<ecf::os::Account>(found->second);
    }

    /// @copydoc ecf::os::AccountDatabase::groups_of
    std::vector<gid_t> groups_of(const ecf::os::Account& account) const override {
        if (fail_groups_) {
            throw std::runtime_error("FakeAccountDatabase: the listing of the groups of '" + account.name + "' failed");
        }
        std::vector<gid_t> groups{account.gid};
        if (auto found = supplementary_.find(account.name); found != supplementary_.end()) {
            for (auto gid : found->second) {
                if (std::find(groups.begin(), groups.end(), gid) == groups.end()) {
                    groups.push_back(gid);
                }
            }
        }
        return groups;
    }

private:
    bool fail_users_  = false;
    bool fail_groups_ = false;
    std::map<std::string, ecf::os::Account> users_;
    std::map<std::string, std::vector<gid_t>> supplementary_;
};

} // namespace ecf::test::scaffold
