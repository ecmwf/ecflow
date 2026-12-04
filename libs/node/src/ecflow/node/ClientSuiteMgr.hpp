// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief The client may only want to view a small subset of the suites available
/// in a defs file. This class manages the client handles
///
/// Users are allowed to register interest in suite that have not yet been added
/// This will only work provided we have a definition
///
/// Only handle with value > 0 are valid. This is because sync() and news() command
/// take a client_handle. By reserving a client handle of zero, we can sync with the
/// full defs.
///
///
/// \note Change of suite order is handled by OrderMemento
///       and *NOT* by the ClientSuiteMgr, however whenever suites are
///       registered and added/deleted:
///       then:
///           defs_ptr create_defs(unsigned int client_handle) const;
///
///       Will return the suites in the same order as the defs
///

#include "ecflow/node/ClientSuites.hpp"
class DefsDelta;
class Defs;

class ClientSuiteMgr {
public:
    explicit ClientSuiteMgr(Defs*);

    // Disable copy (and move) semantics
    ClientSuiteMgr(const ClientSuiteMgr&)                  = delete;
    const ClientSuiteMgr& operator=(const ClientSuiteMgr&) = delete;
    ClientSuiteMgr(ClientSuiteMgr&&)                       = delete;
    ClientSuiteMgr& operator=(ClientSuiteMgr&&)            = delete;

    ~ClientSuiteMgr() = default;

    /// Create a client suite, and return the handle associated with the created object
    unsigned int
    create_client_suite(bool auto_add_new_suites, const std::vector<std::string>& suites, const std::string& user);

    /// These function can throw std::runtime_error if the handle cannot be found
    void remove_client_suite(unsigned int client_handle);
    void remove_client_suites(const std::string& user_to_drop);
    void add_suites(unsigned int client_handle, const std::vector<std::string>& suites);
    void remove_suites(unsigned int client_handle, const std::vector<std::string>& suites);
    void auto_add_new_suites(unsigned int client_handle, bool auto_add_new_suites);

    /// Return true if the input handle is valid
    bool valid_handle(unsigned int client_handle) const;

    /// returns true if the handle was created, or suites added or removed from it
    /// The handle change flag is reset when create_defs is called
    bool handle_changed(unsigned int client_handle) const;

    /// Collect all the state changes, so that only small subset is returned to client
    /// When nodes are added/deleted we use the modify_change_no_, in this case
    /// the whole defs is returned. Both integers are returned back to the client
    /// so that, the client then sends the integers back to server, so we can determine
    /// what is changed.
    void collateChanges(unsigned int client_handle, DefsDelta&) const;

    ///
    /// @brief Builds the definitions for a registered sync handle and clears its change flag.
    ///
    /// @param[in] client_handle The registered, nonzero handle.
    /// @param[in] server_defs The current server definitions.
    /// @return The server definitions if all suites are registered, or a filtered set with its own change numbers.
    /// @throws std::runtime_error If the handle is not registered.
    ///
    defs_ptr create_defs(unsigned int client_handle, const defs_ptr& server_defs) const;

    /// Used to determine the change, will throw if handle not found
    void max_change_no(unsigned int client_handle,
                       unsigned int& max_state_change_no,
                       unsigned int& max_modify_change_no) const;

    /// Accessor
    const std::vector<ecf::ClientSuites>& clientSuites() const { return clientSuites_; }

    /// returns the list of suites associated with a handle, Used by ecFlowview
    void suites(unsigned int client_handle, std::vector<std::string>& names) const;

    ///
    /// @brief Returns the suites of a handle that exist in the definitions, in their order.
    ///
    /// @param[in] client_handle The handle
    /// @return The suites; none when the handle does not exist.
    ///
    std::vector<suite_ptr> loaded_suites(unsigned int client_handle) const;

    /// A suite has been added to the definition.
    /// If the suite was previously registered *UPDATE* its suite_ptr
    /// Otherwise if any ClientSuites registered for automatic inclusion of new suite, add them in
    void suite_added_in_defs(const suite_ptr&);

    /// A suite has been updated in the definition.
    void suite_replaced_in_defs(const suite_ptr&);

    /// The suite has been deleted from the definition, reset the suite_ptr
    /// Deleted suites STAY registered, until explicitly dropped.
    void suite_deleted_in_defs(const suite_ptr&);

    /// Update suites to be in same order as Defs.
    void update_suite_order();

    /// remove all client Suites
    void clear() { clientSuites_.clear(); }

    /// Returns a string which has the max state change and modify numbers for each handle
    std::string dump_max_change_no() const;

    /// For debug dumps
    std::string dump() const;

private:
    ///
    /// @brief Resolves a registered sync handle.
    ///
    /// @param[in] client_handle The registered, nonzero handle.
    /// @param[in] operation The caller name for the missing-handle diagnostic.
    /// @return The registered suite selection.
    /// @throws std::runtime_error If the handle is not registered.
    ///
    const ecf::ClientSuites& require_sync_handle(unsigned int client_handle, const char* operation) const;

    std::vector<ecf::ClientSuites> clientSuites_;
    Defs* defs_;
};
