// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include <sys/types.h>

namespace ecf::os {

///
/// @brief The real, effective and saved user ids of a process.
///
struct UserIds
{
    uid_t real;      ///< The real user id
    uid_t effective; ///< The effective user id, that of the server account
    uid_t saved;     ///< The saved user id
};

///
/// @brief The real, effective and saved group ids of a process.
///
struct GroupIds
{
    gid_t real;      ///< The real group id
    gid_t effective; ///< The effective group id
    gid_t saved;     ///< The saved group id
};

///
/// @brief What the start-up checks need to know about the executable of the server.
///
struct ExecutableAttributes
{
    std::string path;               ///< The path inspected, as reported to users
    uid_t owner            = 0;     ///< The owner of the file
    mode_t mode            = 0;     ///< The mode bits of the file, including the set-user-ID and set-group-ID bits
    bool file_capabilities = false; ///< Whether the file carries file capabilities (Linux)
    bool extended_acl      = false; ///< Whether the file carries an extended access control list
};

///
/// @brief The privileges of the server process, behind an interface so that the start-up checks can be tested
///        without them (D24).
///
/// @details On Linux, a server runs commands as their Personas with the capabilities CAP_SETUID and CAP_SETGID; other
///          platforms are refused.
///
class Privileges {
public:
    virtual ~Privileges() = default;

    ///
    /// @brief Tells whether the platform is Linux, the only one on which Personas can be enabled.
    ///
    /// @return true on Linux.
    ///
    [[nodiscard]] virtual bool is_linux() const = 0;

    ///
    /// @brief Returns the real, effective and saved user ids of the process.
    ///
    /// @return The user ids.
    /// @throws std::runtime_error if they cannot be read (Linux).
    ///
    [[nodiscard]] virtual UserIds user_ids() const = 0;

    ///
    /// @brief Returns the real, effective and saved group ids of the process.
    ///
    /// @return The group ids.
    /// @throws std::runtime_error if they cannot be read (Linux).
    ///
    [[nodiscard]] virtual GroupIds group_ids() const = 0;

    ///
    /// @brief Returns the supplementary groups of the process.
    ///
    /// @return The supplementary group ids, in no particular order.
    /// @throws std::runtime_error if they cannot be read.
    ///
    [[nodiscard]] virtual std::vector<gid_t> supplementary_groups() const = 0;

    ///
    /// @brief Tells whether CAP_SETUID and CAP_SETGID are both in the permitted capability set of the process.
    ///
    /// @return true when both are permitted; always false where capabilities do not exist.
    ///
    [[nodiscard]] virtual bool identity_capabilities_permitted() const = 0;

    ///
    /// @brief Returns the attributes of the executable of the process.
    ///
    /// @return The attributes.
    /// @throws std::runtime_error if the executable cannot be inspected.
    ///
    [[nodiscard]] virtual ExecutableAttributes executable() const = 0;

    ///
    /// @brief Raises CAP_SETUID and CAP_SETGID to the effective capability set of the process.
    ///
    /// @throws std::runtime_error if they cannot be raised.
    ///
    virtual void raise_identity_capabilities() = 0;

    ///
    /// @brief Clears the ambient and inheritable capability sets of the process, so that no command it executes as
    ///        itself inherits a capability.
    ///
    /// @throws std::runtime_error if they cannot be cleared.
    ///
    virtual void clear_inherited_capabilities() = 0;

    ///
    /// @brief Tells whether the ambient and inheritable capability sets of the process are both empty.
    ///
    /// @details Every capability known to the running kernel is checked, whatever the headers of the build know.
    ///
    /// @return true when both are empty; false when either holds a capability.
    /// @throws std::runtime_error if they cannot be read.
    ///
    [[nodiscard]] virtual bool inherited_capabilities_empty() const = 0;

    ///
    /// @brief Sets no_new_privs on the process, so that nothing it executes, a helper run through popen included, can
    ///        gain a privilege by exec (file capabilities, set-user-ID); the process keeps its own capabilities.
    ///
    /// @throws std::runtime_error if it cannot be set.
    ///
    virtual void forbid_privilege_gain() = 0;

    ///
    /// @brief Tells whether no_new_privs is set on the process.
    ///
    /// @return true when it is set.
    /// @throws std::runtime_error if it cannot be read.
    ///
    [[nodiscard]] virtual bool privilege_gain_forbidden() const = 0;
};

///
/// @brief The privileges of the current process.
///
class SystemPrivileges final : public Privileges {
public:
    /// @copydoc Privileges::is_linux
    [[nodiscard]] bool is_linux() const override;
    /// @copydoc Privileges::user_ids
    [[nodiscard]] UserIds user_ids() const override;
    /// @copydoc Privileges::group_ids
    [[nodiscard]] GroupIds group_ids() const override;
    /// @copydoc Privileges::identity_capabilities_permitted
    [[nodiscard]] bool identity_capabilities_permitted() const override;
    /// @copydoc Privileges::supplementary_groups
    [[nodiscard]] std::vector<gid_t> supplementary_groups() const override;
    /// @copydoc Privileges::executable
    [[nodiscard]] ExecutableAttributes executable() const override;
    /// @copydoc Privileges::raise_identity_capabilities
    void raise_identity_capabilities() override;
    /// @copydoc Privileges::clear_inherited_capabilities
    void clear_inherited_capabilities() override;
    /// @copydoc Privileges::inherited_capabilities_empty
    [[nodiscard]] bool inherited_capabilities_empty() const override;
    /// @copydoc Privileges::forbid_privilege_gain
    void forbid_privilege_gain() override;
    /// @copydoc Privileges::privilege_gain_forbidden
    [[nodiscard]] bool privilege_gain_forbidden() const override;
};

///
/// @brief Checks that an executable cannot give the privileges of the server to another account.
///
/// @details Refused, in this order: an executable with the set-user-ID or set-group-ID bit (R-CFG-0440); one belonging
///          to an account other than root and the server account, whatever its capabilities and bits (R-CFG-0450); one
///          carrying file capabilities whose mode bits let its group or others execute it, or that carries an
///          extended access control list (R-CFG-0430). An executable owned or writable by the server account is left
///          to the deployment (K2).
///
/// @param[in] executable The attributes of the executable.
/// @param[in] server_uid The user id of the server account.
/// @return The reason the executable is refused, or no value when it is accepted.
///
[[nodiscard]] std::optional<std::string> check_executable(const ExecutableAttributes& executable, uid_t server_uid);

///
/// @brief Runs the start-up checks of a server enabling Personas, before it listens and creates any thread.
///
/// @details In this order: the platform is Linux (R-CFG-0390); none of the real, effective and saved user ids is 0
///          (R-CFG-0400), and they are equal, so that the server account is one account; the real, effective and saved
///          group ids are equal, and not 0; CAP_SETUID and CAP_SETGID are permitted (R-CFG-0410); the executable is
///          accepted by check_executable() (R-CFG-0430 to R-CFG-0450); then the two capabilities are raised to the
///          effective set (R-CFG-0420), the ambient and inheritable sets are cleared (R-CFG-0460) and found empty
///          (R-CFG-0470), and no_new_privs is set and found set, so that no helper the server executes as itself can
///          regain a capability through a file capability (decided at CP2). The first failure stops the checks.
///
/// @param[in,out] privileges The privileges of the server.
/// @return The reason of the first failure, naming the check, or no value when every check passed.
///
[[nodiscard]] std::optional<std::string> check_startup_privileges(Privileges& privileges);

///
/// @brief Runs the start-up checks, and reports a failure on a stream, the standard error of the server (R-CFG-0480).
///
/// @param[in,out] privileges The privileges of the server.
/// @param[out] error Receives the reason of a failure, on one line.
/// @return true when every check passed; false when the server must exit with a non-zero status (R-CFG-0490).
///
bool run_startup_checks(Privileges& privileges, std::ostream& error);

} // namespace ecf::os
