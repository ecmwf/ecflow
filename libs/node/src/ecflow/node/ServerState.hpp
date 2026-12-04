// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/attribute/Variable.hpp"
#include "ecflow/core/SState.hpp"
#include "ecflow/node/NodeFwd.hpp"

/// This class stores the server state, so that it is accessible by the node tree
///
/// The server variables could have been added/deleted or changed, hence these
/// variables are serialised, also:  it has proved useful i.e for
///    a/ Client to visualise the server environment during a call like -group="get; show state"
///    b/ Allows the test code to update environment. i.e., use ECF_CLIENT
////      allows us to replace smsinit, smscomplete,etc, with the ECF client exe
//
// Note The default state here is RUNNING while in the server the default state is HALTED
// By choosing RUNNING, it allows the Defs related test, to run without explicitly setting the state
class ServerState {
public:
    using state_change_no_t          = uint64_t;
    using variable_state_change_no_t = uint64_t;

    ServerState();
    explicit ServerState(const std::string& port); // used in test to init server variables
    ServerState(const ServerState& other)            = default;
    ServerState& operator=(const ServerState& other) = default;

    /// Check pointing, SAVES server variables, since they are visualised by client like ecflow_ui
    /// HOWEVER PrintStyle::MIGRATE does not save the server variables, since they should
    /// not take part in migration. However the testing compares migration files with check point files
    /// This would always fail. Hence we do not compare server variables.
    /// This does not compare server variables
    bool operator==(const ServerState& rhs) const;
    bool operator!=(const ServerState& rhs) const { return !operator==(rhs); }

    /// This does compare server variables. Used in testing
    bool compare(const ServerState& rhs) const;

    void sort_variables();

    /// The server variables are automatically added by the server on start-up, or, when a checkpoint file is reloaded.
    ///
    /// These variables should NOT be modified, as they are required during:
    ///  - the creation of Jobs;
    ///  - the creation of generated variables.
    ///
    /// On the other hand, user variables can be freely added, deleted and modified.
    /// Notice that user variables will override server variables of the same name.

    void add_or_update_server_variable(const std::string&, const std::string&);
    void add_or_update_server_variables(const NameValueVec& env);
    void delete_server_variable(const std::string&); // should only be used by test
    void set_server_variables(const std::vector<Variable>& e);
    const std::vector<Variable>& server_variables() const { return server_variables_; }

    void add_or_update_user_variables(const NameValueVec& env);
    void add_or_update_user_variables(const std::vector<Variable>& env);
    void add_or_update_user_variables(const std::string&, const std::string&);
    void delete_user_variable(const std::string&);

    void set_user_variables(const std::vector<Variable>& e);
    const std::vector<Variable>& user_variables() const { return user_variables_; }
    bool find_user_variable(const std::string& name, std::string& value) const;

    // Search user variables, and then server variables
    const std::string& find_variable(const std::string& name) const;
    const Variable& findVariable(const std::string& name) const;
    bool variable_exists(const std::string& name) const;

    /// find all %VAR% and replaces with variable values, returns false on the
    /// first variable that cannot be found, cmd will be left half processed.
    /// Will search for ECF_MICRO, if not found assumes % as the micro char
    bool variableSubstitution(std::string& cmd) const;

    // These functions/data are used to during job generation
    void jobSubmissionInterval(int s) { jobSubmissionInterval_ = s; }
    int jobSubmissionInterval() const { return jobSubmissionInterval_; }
    bool jobGeneration() const { return jobGeneration_; } // testing may disable job generation
    void jobGeneration(bool f) { jobGeneration_ = f; }

    ///
    /// @brief Returns the server Permissions attribute.
    ///
    /// @return The attribute, or nullptr when the server has none; valid until the attribute changes.
    ///
    const ecf::Permissions* permissions() const { return permissions_ ? &*permissions_ : nullptr; }

    ///
    /// @brief Sets the server Permissions attribute, replacing any previous one.
    ///
    /// @param permissions The attribute.
    ///
    void set_permissions(const ecf::Permissions& permissions);

    ///
    /// @brief Removes the server Permissions attribute.
    ///
    void clear_permissions();

    ///
    /// @brief Records the server's runtime Persona configuration for clients of this definition.
    ///
    /// @param[in] default_user Absent when Personas are disabled, empty when enabled without a default,
    ///                         or the name of the default account.
    ///
    void set_persona_default(std::optional<std::string> default_user) { persona_default_ = std::move(default_user); }

    ///
    /// @brief Returns the server's runtime Persona configuration.
    ///
    /// @return No value when Personas are disabled or unknown, an empty string when enabled without a default,
    ///         or the name of the default account.
    ///
    const std::optional<std::string>& persona_default() const { return persona_default_; }

    void set_state(SState::State s);
    SState::State get_state() const { return server_state_; }
    static SState::State default_state() { return SState::RUNNING; }

    // set by the server hence no need persist
    void hostPort(const std::pair<std::string, std::string>& hostPort) { hostPort_ = hostPort; }
    std::pair<std::string, std::string> hostPort() const { return hostPort_; }

    /// Currently only SState::State server_state_ recorded
    state_change_no_t state_change_no() const { return state_change_no_; }
    variable_state_change_no_t variable_state_change_no() const { return variable_state_change_no_; }

    /// determines why the node is not running.
    bool why(std::vector<std::string>& theReasonWhy) const; // return true if why found

    /// Used in test
    static void setup_default_server_variables(std::vector<Variable>& server_variables, const std::string& port);

private:
    void setup_default_env(const std::string& port);

private:
    int jobSubmissionInterval_{60};                          // NOT persisted, since set in the server
    state_change_no_t state_change_no_{0};                   // *not* persisted, only used on server side
    variable_state_change_no_t variable_state_change_no_{0}; // *not* persisted, only used on server side

    SState::State server_state_;
    std::vector<Variable> server_variables_;
    std::vector<Variable> user_variables_;

    std::pair<std::string, std::string> hostPort_; // NOT persisted, set by server hence no need to persist
    bool jobGeneration_{true};                     // NOT persisted, since set in the server
    std::optional<ecf::Permissions> permissions_;  // persisted last, in the state styles and with cereal
    std::optional<std::string> persona_default_;   // sent in a full sync; set from runtime configuration on the server

private:
    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};
