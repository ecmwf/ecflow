// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/core/os/Privileges.hpp"

namespace ecf::test::scaffold {

///
/// @brief Privileges set by a test: by default those of an acceptable server (Linux, user ids 1000, the identity
///        capabilities permitted, a private executable with file capabilities), recording the changes requested.
///
class FakePrivileges : public ecf::os::Privileges {
public:
    bool on_linux                    = true;               ///< Whether the platform is Linux
    ecf::os::UserIds ids             = {1000, 1000, 1000}; ///< The user ids
    bool ids_fail                    = false;              ///< Whether the user ids cannot be read
    ecf::os::GroupIds gids           = {1000, 1000, 1000}; ///< The group ids
    bool gids_fail                   = false;              ///< Whether the group ids cannot be read
    std::vector<gid_t> supplementary = {1000};             ///< The supplementary groups
    bool forbidding_fails            = false;              ///< Whether setting no_new_privs throws
    bool forbidding_ignored          = false;              ///< Whether setting no_new_privs returns, leaving it unset
    bool permitted                   = true;               ///< Whether the identity capabilities are permitted
    bool inspection_fails            = false;              ///< Whether the executable cannot be inspected
    bool raising_fails               = false;              ///< Whether the raising throws
    bool clearing_fails              = false;              ///< Whether the clearing throws
    bool clearing_leaves_some        = false;              ///< Whether the clearing returns, leaving a capability
    bool sets_unreadable             = false; ///< Whether the inherited sets cannot be read after the clearing
    /// The attributes of the executable
    ecf::os::ExecutableAttributes attributes{"/opt/ecflow/bin/ecflow_server", 1000, 0100700, true, false};
    std::vector<std::string> calls; ///< The changes requested, in order: "raise", "clear", "forbid"

    /// @copydoc ecf::os::Privileges::is_linux
    [[nodiscard]] bool is_linux() const override { return on_linux; }

    /// @copydoc ecf::os::Privileges::user_ids
    [[nodiscard]] ecf::os::UserIds user_ids() const override {
        if (ids_fail) {
            throw std::runtime_error("FakePrivileges: the user ids cannot be read");
        }
        return ids;
    }

    /// @copydoc ecf::os::Privileges::group_ids
    [[nodiscard]] ecf::os::GroupIds group_ids() const override {
        if (gids_fail) {
            throw std::runtime_error("FakePrivileges: the group ids cannot be read");
        }
        return gids;
    }

    /// @copydoc ecf::os::Privileges::supplementary_groups
    [[nodiscard]] std::vector<gid_t> supplementary_groups() const override { return supplementary; }

    ///
    /// @brief Records the setting of no_new_privs, then throws when forbidding_fails is set; otherwise, sets it, unless
    ///        forbidding_ignored is set.
    ///
    /// @throws std::runtime_error when forbidding_fails is set.
    ///
    void forbid_privilege_gain() override {
        calls.emplace_back("forbid");
        if (forbidding_fails) {
            throw std::runtime_error("FakePrivileges: setting no_new_privs failed");
        }
        forbidden_ = !forbidding_ignored;
    }

    /// @copydoc ecf::os::Privileges::privilege_gain_forbidden
    [[nodiscard]] bool privilege_gain_forbidden() const override { return forbidden_; }

    /// @copydoc ecf::os::Privileges::identity_capabilities_permitted
    [[nodiscard]] bool identity_capabilities_permitted() const override { return permitted; }

    /// @copydoc ecf::os::Privileges::executable
    [[nodiscard]] ecf::os::ExecutableAttributes executable() const override {
        if (inspection_fails) {
            throw std::runtime_error("FakePrivileges: the executable cannot be inspected");
        }
        return attributes;
    }

    ///
    /// @brief Records the raising, then throws when raising_fails is set.
    ///
    /// @throws std::runtime_error when raising_fails is set.
    ///
    void raise_identity_capabilities() override {
        calls.emplace_back("raise");
        if (raising_fails) {
            throw std::runtime_error("FakePrivileges: the raising failed");
        }
    }

    ///
    /// @brief Records the clearing, then throws when clearing_fails is set; otherwise, the sets are left non-empty
    ///        when clearing_leaves_some is set, and empty when it is not.
    ///
    /// @throws std::runtime_error when clearing_fails is set.
    ///
    void clear_inherited_capabilities() override {
        calls.emplace_back("clear");
        if (clearing_fails) {
            throw std::runtime_error("FakePrivileges: the clearing failed");
        }
        cleared_ = !clearing_leaves_some;
    }

    ///
    /// @brief Tells whether the sets were cleared, never before the clearing.
    ///
    /// @return true once cleared, unless clearing_leaves_some is set.
    /// @throws std::runtime_error when sets_unreadable is set.
    ///
    [[nodiscard]] bool inherited_capabilities_empty() const override {
        if (sets_unreadable) {
            throw std::runtime_error("FakePrivileges: the inherited sets cannot be read");
        }
        return cleared_;
    }

private:
    bool cleared_   = false;
    bool forbidden_ = false;
};

} // namespace ecf::test::scaffold
