// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstddef>
#include <grp.h>
#include <optional>
#include <pwd.h>
#include <string>
#include <unistd.h>
#include <vector>

#include <sys/types.h>

namespace ecf::os {

///
/// @brief A user account, as found in the OS account database.
///
struct Account
{
    std::string name;  ///< The user name.
    uid_t uid{};       ///< The user identifier.
    gid_t gid{};       ///< The primary group identifier.
    std::string home;  ///< The home directory.
    std::string shell; ///< The login shell.
};

///
/// @brief A fully resolved OS identity, under which the commands of a Persona are run.
///
/// @details Resolved in the server process, before the child of a command is created: the child only makes system
/// calls.
///
struct OsIdentity
{
    std::string user;          ///< The user name.
    uid_t uid{};               ///< The user identifier.
    gid_t gid{};               ///< The primary group identifier.
    std::vector<gid_t> groups; ///< All the groups of the user (primary and supplementary).
    std::string home;          ///< The home directory.
    std::string shell;         ///< The login shell.
};

///
/// @brief Looks up accounts and groups by name.
///
/// @details An interface, so that the rules using it can be tested with a fake database. Lookups are made in the
///          server process, never between fork and exec.
///
class AccountDatabase {
public:
    virtual ~AccountDatabase() = default;

    ///
    /// @brief Looks up a user account by name.
    ///
    /// @param[in] name The user name.
    /// @return The account, or no value when no such user exists.
    /// @throws std::runtime_error if the database cannot be queried.
    ///
    virtual std::optional<Account> find_user(const std::string& name) const = 0;

    ///
    /// @brief Returns all the groups of an account.
    ///
    /// @param[in] account The account.
    /// @return The primary group followed by the supplementary groups, without duplicates.
    /// @throws std::runtime_error if the database cannot be queried.
    ///
    virtual std::vector<gid_t> groups_of(const Account& account) const = 0;
};

///
/// @brief The type of the group identifiers taken by getgrouplist: int on macOS, gid_t elsewhere.
///
#if defined(__APPLE__)
using system_group_id_t = int;
#else
using system_group_id_t = gid_t;
#endif

///
/// @brief The functions of the system used for the lookups of SystemAccountDatabase; replaced by tests only, to
///        simulate failures.
///
struct SystemLookupFunctions
{
    int (*getpwnam_r)(const char*, passwd*, char*, std::size_t, passwd**)         = ::getpwnam_r;   ///< The user lookup
    int (*getgrouplist)(const char*, system_group_id_t, system_group_id_t*, int*) = ::getgrouplist; ///< The groups
};

///
/// @brief The account database of the operating system (getpwnam_r, getgrouplist).
///
class SystemAccountDatabase final : public AccountDatabase {
public:
    ///
    /// @brief The type of the group identifiers taken by getgrouplist.
    ///
    using group_id_t = system_group_id_t;

    ///
    /// @brief The functions of the system used for the lookups.
    ///
    using Functions = SystemLookupFunctions;

    ///
    /// @brief Creates the database of the system.
    ///
    /// @param[in] functions The functions of the system used for the lookups.
    ///
    explicit SystemAccountDatabase(Functions functions = Functions{})
        : functions_(functions) {}

    /// @copydoc AccountDatabase::find_user
    std::optional<Account> find_user(const std::string& name) const override;
    /// @copydoc AccountDatabase::groups_of
    std::vector<gid_t> groups_of(const Account& account) const override;

private:
    Functions functions_;
};

} // namespace ecf::os
