// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <memory>

#include <boost/asio.hpp>

#include "ecflow/base/AbstractServer.hpp"
#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/Privileges.hpp"
#include "ecflow/server/CheckPtSaver.hpp"
#include "ecflow/server/NodeTreeTraverser.hpp"
#include "ecflow/server/ServerEnvironment.hpp"

class ServerEnvironment;

///
/// \brief ecFlow Server, with implementation based on Boost.asio
///
/// The port numbers are divided into three ranges:
///  o the Well Known Ports, (require root permission)  0   -1023
///  o the Registered Ports,                            1024-49151
///  o Dynamic and/or Private Ports.                    49152-65535
///
/// The server listens on the Registered Ports, and on the Well Known Ports 80 and 443
/// (see ecf::cfg::checks::listening_port())
///

class BaseServer : public AbstractServer {
public:
    /// Constructor opens the acceptor and starts waiting for the first incoming
    /// connection.
    ///
    /// With Personas enabled (ServerEnvironment::personas_enabled()), the start-up checks of the privileges
    /// (ecf::os::run_startup_checks()) run first, before the server listens and creates any thread; a failure is
    /// reported on the standard error, and the constructor throws, so that the server exits with a non-zero status
    /// (R-CFG-0480, R-CFG-0490).
    ///
    /// @throws std::runtime_error if the start-up checks fail.
    ///
    explicit BaseServer(boost::asio::io_context& io, ServerEnvironment&);
    ~BaseServer() override;

    ///
    /// @brief Replaces the privileges checked at start-up by those given, for the servers constructed from then on;
    ///        for unit tests only, nothing outside the C++ API reaching it.
    ///
    /// @param[in] privileges The privileges; nullptr restores those of the process.
    ///
    static void set_startup_privileges_for_test(std::shared_ptr<ecf::os::Privileges> privileges);

    ///
    /// @brief Replaces the account database of the servers constructed from then on, in which the default Persona is
    ///        checked at start-up and every Persona is resolved; for unit tests only, nothing outside the C++ API
    ///        reaching it.
    ///
    /// @param[in] accounts The account database; nullptr restores that of the operating system.
    ///
    static void set_startup_accounts_for_test(std::shared_ptr<const ecf::os::AccountDatabase> accounts);

    void handle_terminate();

    ///
    /// @brief Restores the primary checkpoint or its backup before accepting requests.
    ///
    /// Selection:
    /// - A valid primary takes precedence over the backup.
    /// - A failed primary is discarded before attempting backup recovery.
    /// - Two absent files leave an empty definition.
    /// - Present but unusable files reject startup without overwriting either input.
    ///
    /// @return True if a checkpoint was restored, or false if both files are absent.
    /// @throws ServerEnvironmentException if neither checkpoint is usable after a restore failure.
    /// @throws std::filesystem::filesystem_error if filesystem inspection fails.
    ///
    bool load_check_pt_file_on_startup();

    ///
    /// @brief Restores the primary checkpoint or its backup into the running server.
    ///
    /// A failed primary is discarded before attempting backup recovery. When neither file can be restored, the
    /// server keeps an empty definition with the current server settings.
    ///
    /// @throws std::filesystem::filesystem_error if filesystem inspection fails.
    ///
    void loadCheckPtFile();

    ///
    /// @brief Replaces the definition left by a failed checkpoint restore with an empty one.
    ///
    void discard_failed_restore();

    ///
    /// @brief Attempts to restore a present regular checkpoint file and records its failure state and cause.
    ///
    /// @param[in] filename Selected checkpoint path
    /// @param[out] failed True for a present file that cannot be restored; false for an absent or restored file
    /// @param[out] diagnostic Optional failure diagnostic destination; cleared when no failure occurs
    /// @return True if the checkpoint was restored successfully.
    /// @throws std::filesystem::filesystem_error if initial filesystem inspection fails.
    ///
    bool restore_from_checkpt(const std::string& filename, bool& failed, std::string* diagnostic = nullptr);
    void update_defs_server_state();

    ///
    /// @brief Applies the server Permissions attribute to the definitions just restored or created.
    ///
    /// The attribute of a restored checkpoint overrides that of the configuration file; without one, the attribute
    /// of the configuration file applies.
    ///
    /// @return False when the definitions carry a server attribute while the configuration file has none, in which
    ///         case the definitions are left unchanged; true otherwise.
    ///
    bool apply_server_permissions();

    ///
    /// @brief Returns the diagnostic of definitions carrying a server attribute that the configuration file lacks.
    ///
    /// @return The diagnostic.
    ///
    std::string unconfigured_permissions_message() const;

    ///
    /// @brief Logs a bounded summary of the Permissions attributes in force, never the attributes themselves.
    ///
    void log_permissions_summary() const;

    void set_server_state(SState::State);

    /// AbstractServer functions
    SState::State state() const override { return serverState_; }
    std::pair<std::string, std::string> hostPort() const override;
    defs_ptr defs() const override { return defs_; }
    void updateDefs(defs_ptr, bool force) override;
    void clear_defs() override;
    bool checkPtDefs(ecf::CheckPt::Mode m         = ecf::CheckPt::UNDEFINED,
                     int check_pt_interval        = 0,
                     int check_pt_save_time_alarm = 0) override;
    void restore_defs_from_checkpt() override;
    void nodeTreeStateChanged() override;
    bool allowTaskCommunication() const override;
    void shutdown() override;
    void halted() override;
    void restart() override;

    bool reloadWhiteListFile(std::string& errorMsg) override;
    bool reloadPasswdFile(std::string& errorMsg) override;
    bool reloadCustomPasswdFile(std::string& errorMsg) override;

    ecf::AuthenticationService& authentication() override { return serverEnv_.authentication(); }
    const ecf::AuthenticationService& authentication() const override { return serverEnv_.authentication(); }

    ecf::AuthorisationService& authorisation() override { return serverEnv_.authorisation(); }
    const ecf::AuthorisationService& authorisation() const override { return serverEnv_.authorisation(); }

    bool audit_only() const override { return serverEnv_.audit_only(); }

    ecf::ServerLimits limits() const override { return serverEnv_.limits(); }

    bool lock(const std::string& user) override;
    void unlock() override;
    const std::string& lockedUser() const override;
    void traverse_node_tree_and_job_generate(const boost::posix_time::ptime& time_now,
                                             bool user_cmd_context) const override;
    int poll_interval() const override;
    void debug_server_on() override;
    void debug_server_off() override;
    bool debug() const override;

    // used in signal, for emergency check point during system session
    void sigterm_signal_handler();

    friend int run(BaseServer& server);

protected:
    /// The io_context used to perform asynchronous operations.
    boost::asio::io_context& io_;

    /// The signal_set is used to register for automatic check pointing
    boost::asio::signal_set signals_;

    defs_ptr defs_; // shared because is deleted in Test, and used in System::instance()
    NodeTreeTraverser traverser_;
    friend class NodeTreeTraverser;

    CheckPtSaver checkPtSaver_;
    friend class CheckPtSaver;

    SState::State serverState_;
    std::string permissions_source_{"none"};                  // where the server attribute in force comes from
    SState::State server_state_to_preserve_{SState::RUNNING}; // preserve state over plug cmd ECFLOW-1606

    ServerEnvironment& serverEnv_;
    std::string userWhoHasLock_;
};
