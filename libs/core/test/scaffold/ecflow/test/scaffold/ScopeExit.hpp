// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <type_traits>
#include <utility>

namespace ecf::test::scaffold {

///
/// @brief Runs an action when the enclosing scope ends, normally or because of an exception.
///
/// The object is given a name, so that it lives until the end of the scope:
/// @code
///   const ScopeExit restore([&] { std::cout.rdbuf(original); });
/// @endcode
///
/// Several objects in one scope run their actions in the reverse order of their creation.
///
/// @tparam Action The type of the action, callable without arguments.
/// @invariant The action runs exactly once.
///
template <typename Action>
class [[nodiscard]] ScopeExit {
public:
    static_assert(std::is_invocable_v<Action&>, "The action must be callable without arguments");

    ///
    /// @brief Stores the action to run at the end of the scope.
    ///
    /// @param[in] action The action, moved into the guard; what it captures by reference has to outlive the guard.
    ///
    explicit ScopeExit(Action action)
        : action_(std::move(action)) {}

    ScopeExit(const ScopeExit&)            = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;
    ScopeExit(ScopeExit&&)                 = delete;
    ScopeExit& operator=(ScopeExit&&)      = delete;

    ///
    /// @brief Runs the action; an exception that leaves the action terminates the program.
    ///
    ~ScopeExit() noexcept { action_(); }

private:
    Action action_;
};

} // namespace ecf::test::scaffold
