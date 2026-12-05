// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/server/BaseServer.hpp" // Must come before boost/serialization headers.

#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/base/Authorisation.hpp"
#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/PersonaEligibility.hpp"
#include "ecflow/core/os/Privileges.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/ExprDuplicate.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Operations.hpp"
#include "ecflow/node/PermissionsChange.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/server/ServerEnvironment.hpp"
#include "ecflow/service/Registry.hpp"

using boost::asio::ip::tcp;

using namespace ecf;

namespace {

// The privileges checked at start-up, replaced by unit tests only; those of the process when null
std::shared_ptr<ecf::os::Privileges> startup_privileges_;
std::shared_ptr<const ecf::os::AccountDatabase> startup_accounts_;

} // namespace

void BaseServer::set_startup_accounts_for_test(std::shared_ptr<const ecf::os::AccountDatabase> accounts) {
    startup_accounts_ = std::move(accounts);
}

void BaseServer::set_startup_privileges_for_test(std::shared_ptr<ecf::os::Privileges> privileges) {
    startup_privileges_ = std::move(privileges);
}

/// Constructor opens the acceptor and starts waiting for the first incoming connection.
BaseServer::BaseServer(boost::asio::io_context& io, ServerEnvironment& serverEnv)
    : io_(io),
      signals_(io),
      defs_(Defs::create()), // ECFLOW-182
      traverser_(this, io, serverEnv),
      checkPtSaver_(this, io, &serverEnv),
      serverState_(SState::HALTED),
      serverEnv_(serverEnv) {
    if (serverEnv_.debug()) {
        std::cout << "-->Server::server starting server on port " << serverEnv.port() << std::endl;
    }

    // Must be set before checkpt file is loaded.
    defs_->ecf_prune_node_log(serverEnv.ecf_prune_node_log());

    // With Personas enabled, the privileges are checked first: before listening, and before any thread is created
    // (A-CFG-0020)
    if (serverEnv.personas_enabled()) {
        ecf::os::SystemPrivileges system_privileges;
        ecf::os::Privileges& privileges = startup_privileges_ ? *startup_privileges_ : system_privileges;
        // The checks run once: they raise and clear capabilities. Their report is carried by the exception that stops
        // the start-up, and which the caller writes, once, to the standard error (R-CFG-0480)
        std::ostringstream report;
        if (!ecf::os::run_startup_checks(privileges, report)) {
            std::string reason = report.str();
            if (!reason.empty() && reason.back() == '\n') {
                reason.pop_back();
            }
            throw std::runtime_error("The server refuses to start. " + reason);
        }
        // The default Persona, checked once the privileges are known to be safe (R-CFG-1140, R-CFG-1150); each
        // command run as it looks it up again (D34)
        if (const auto& user = serverEnv.default_persona(); user) {
            static const ecf::os::SystemAccountDatabase system_accounts;
            const ecf::os::AccountDatabase& accounts = startup_accounts_ ? *startup_accounts_ : system_accounts;
            std::optional<std::string> refusal;
            try {
                refusal = ecf::os::check_default_persona(*user, accounts, privileges);
            }
            catch (const std::exception& e) {
                refusal = "The default Persona '" + *user + "' cannot be checked: " + e.what();
            }
            if (refusal) {
                throw std::runtime_error("The server refuses to start. " + *refusal);
            }
        }
        ecf::log(Log::MSG,
                 "Personas are enabled: commands run as their Personas" +
                     (serverEnv.default_persona() ? ", those of the nodes without a Persona as the default Persona " +
                                                        *serverEnv.default_persona()
                                                  : std::string()));
    }

    // System is configured once, before any command can be spawned
    System::Configuration system_configuration;
    system_configuration.log_commands     = serverEnv.log_commands();
    system_configuration.personas_enabled = serverEnv.personas_enabled();
    system_configuration.default_persona  = serverEnv.default_persona();
    system_configuration.accounts         = startup_accounts_;
    System::instance()->set_configuration(system_configuration);

    LogFlusher logFlusher;

    // Register to handle the signals.
    // Support for emergency check pointing during system session.
    signals_.add(SIGTERM);
    signals_.async_wait([this](boost::system::error_code /*ec*/, int /*signo*/) { sigterm_signal_handler(); });

    ecf::service::TheOneServer::set_server(this);

    // Update stats, this is returned via --stats command option
    stats().host_                    = serverEnv.hostPort().first;
    stats().port_                    = serverEnv.hostPort().second;
    stats().protocol_                = ecf::Enumerate<ecf::Protocol>::to_string(serverEnv.protocol()).value();
    stats().job_sub_interval_        = serverEnv.submitJobsInterval();
    stats().checkpt_interval_        = serverEnv.checkPtInterval();
    stats().checkpt_save_time_alarm_ = serverEnv.checkpt_save_time_alarm();
    stats().checkpt_mode_            = serverEnv.checkMode();
    stats().up_since_                = to_simple_string(Calendar::second_clock_time());
    stats().version_                 = Version::description();
    stats().status_                  = static_cast<int>(serverState_);
    stats().ECF_HOME_                = serverEnv.ecf_home();
    stats().ECF_CHECK_               = serverEnv.checkPtFilename();
    stats().ECF_LOG_                 = Log::instance()->path();
    stats().personas_                = serverEnv.personas_enabled();
    stats().default_persona_         = serverEnv.default_persona().value_or("");

    // Update log file:
    ecf::log(Log::MSG, "Server initial state is HALTED");

    // The defs_ *MUST* be updated with the server state
    // When we load from the check pt file we call update_defs_server_state();
    if (!load_check_pt_file_on_startup()) {

        // No check pt files loaded, update defs, with server state
        update_defs_server_state(); // works on def_
    }
    if (!apply_server_permissions()) {
        throw ServerEnvironmentException("Cannot start server: " + unconfigured_permissions_message());
    }
    log_permissions_summary();

    /// Setup globals used to detect incremental changes to the definition
    Ecf::set_server(true);
}

BaseServer::~BaseServer() {
    if (serverEnv_.debug()) {
        std::cout << "<--BaseServer::~Baseserver exiting server on port " << serverEnv_.port() << std::endl;
    }

    // Defs destructor may get called after we have returned from main. See ECFLOW-1291
    // In this case the static memory used in ExprDuplicate will not be reclaimed. hence do it here:
    // Duplicate AST are held in a static map. Delete them, to avoid valgrind and ASAN from complaining
    ExprDuplicate reclaim_cloned_ast_memory;

    defs_.reset();

#ifdef DEBUG
    if (defs_.use_count() != 0) {
        std::cout << "Server::~server() defs_.use_count() = " << defs_.use_count()
                  << " something is still hold onto the defs, asserting\n";
    }
#endif
    assert(defs_.use_count() == 0);
}

void BaseServer::handle_terminate() {
    // if (serverEnv_.debug()) cout << boost::this_thread::get_id() << "   Server::handle_terminate() : cancelling
    // checkpt and traverser timers, and signals" << endl;
    if (serverEnv_.debug()) {
        std::cout << "   Server::handle_terminate() : cancelling checkpt and traverser timers, and signals"
                  << std::endl;
    }

    // Cancel signal
    signals_.clear();
    signals_.cancel();

    // Cancel async timers for check pointing and traversal
    traverser_.terminate();
    checkPtSaver_.terminate();
}

// ============================== other privates ===========================================

bool BaseServer::load_check_pt_file_on_startup() {
    LogToCout logToCout;
    bool checkpt_failed = false;
    std::string checkpt_error;
    if (restore_from_checkpt(serverEnv_.checkPtFilename(), checkpt_failed, &checkpt_error)) {
        return true;
    }
    if (checkpt_failed) {
        discard_failed_restore();
    }
    bool backup_checkpt_failed = false;
    std::string backup_checkpt_error;
    if (restore_from_checkpt(serverEnv_.oldCheckPtFilename(), backup_checkpt_failed, &backup_checkpt_error)) {
        if (checkpt_failed) {
            // The backup may carry older, wider permissions
            log(Log::WAR,
                "Started from the backup checkpoint " + serverEnv_.oldCheckPtFilename() + ", the checkpoint " +
                    serverEnv_.checkPtFilename() + " having been rejected (" + checkpt_error +
                    "); the backup may carry older Permissions attributes, granting more than those of the rejected "
                    "checkpoint");
        }
        return true;
    }

    if (checkpt_failed || backup_checkpt_failed) {
        std::string message = "Cannot start server: no usable checkpoint.\n";
        message += checkpt_failed ? "Failed to load ECF_CHECK '" + serverEnv_.checkPtFilename() + "': " + checkpt_error
                                  : "ECF_CHECK '" + serverEnv_.checkPtFilename() + "' is missing.";
        message += "\n";
        message += backup_checkpt_failed ? "Failed to load ECF_CHECKOLD '" + serverEnv_.oldCheckPtFilename() +
                                               "': " + backup_checkpt_error
                                         : "ECF_CHECKOLD '" + serverEnv_.oldCheckPtFilename() + "' is missing.";
        throw ServerEnvironmentException(message);
    }
    return false;
}

void BaseServer::loadCheckPtFile() {
    // if the check point file starts with an absolute file load that first
    // otherwise check in ECF_HOME then load it. Repeat for back up check point file
    // The server environment has already asserted that we can *NOT* have an empty check point file
    bool checkpt_failed = false;
    if (restore_from_checkpt(serverEnv_.checkPtFilename(), checkpt_failed)) {
        return;
    }
    if (checkpt_failed) {
        discard_failed_restore();
    }

    bool backup_checkpt_failed = false;
    if (restore_from_checkpt(serverEnv_.oldCheckPtFilename(), backup_checkpt_failed)) {
        if (checkpt_failed) {
            // The backup may carry older, wider permissions
            log(Log::WAR,
                "Restored from the backup checkpoint " + serverEnv_.oldCheckPtFilename() + ", the checkpoint " +
                    serverEnv_.checkPtFilename() +
                    " having been rejected; the backup may carry older Permissions attributes, granting more than "
                    "those of the rejected checkpoint");
        }
        return;
    }
    if (backup_checkpt_failed) {
        discard_failed_restore();
    }
    if (checkpt_failed || backup_checkpt_failed) {
        // The fresh definition still needs the current server settings
        update_defs_server_state();
    }
}

void BaseServer::discard_failed_restore() {
    // Failed parsing can leave user variables as well as nodes behind
    defs_ = Defs::create();
    defs_->ecf_prune_node_log(serverEnv_.ecf_prune_node_log());
}

bool BaseServer::restore_from_checkpt(const std::string& filename, bool& failed, std::string* diagnostic) {
    failed = false;
    if (diagnostic) {
        diagnostic->clear();
    }
    // cout << "BaseServer::restore_from_checkpt " << filename;
    if (fs::exists(filename)) {
        // cout << " file exists\n";

        std::string s = "Loading check point file ";
        s += filename;
        s += " port:";
        s += serverEnv_.the_port();
        log(Log::MSG, s);

        try {
            if (!fs::is_regular_file(filename)) {
                throw std::runtime_error("Checkpoint path is not a regular file");
            }
            defs_->restore(filename); // this can throw
            // Every Permissions attribute is checked, under the server attribute in force: invalid content is a
            // failure, never dropped
            try {
                ecf::PermissionsChange(*defs_).check_definitions(serverEnv_.permissions());
            }
            catch (const ecf::InvalidPermissions& e) {
                std::ifstream file(filename);
                const auto line = ecf::line_of_permissions(file, e.path());
                throw std::runtime_error(std::string("invalid Permissions attributes in ") + filename + ": " +
                                         e.what() +
                                         (line > 0 ? " (line number " + std::to_string(line) + ")" : std::string()));
            }
            defs_->handle_migration();  // handle any migration of checkpt file.
            update_defs_server_state(); // works on def_
            LOG(Log::MSG,
                "Loading of *DEFS* check point file SUCCEDED. Loaded " << defs_->suites().size() << " suites");

            // fast forward any time attributes, if suite clock is *ONLY* 1 hour behind real time
            // This may remove autocancelled nodes, may autoarchive, may set late attribute,
            // may expire time based attributes which will start jobs when server starts
            if (defs_->catch_up_to_real_time()) {
                log(Log::MSG,
                    "Suite time attributes updated to catch up with real time. Down time was less than 1 hour");
            }
            return true;
        }
        catch (std::exception& e) {
            failed = true;
            if (diagnostic) {
                *diagnostic = e.what();
            }
            LOG(Log::ERR, "Failed to load *DEFS* check point file " << filename << ", because: " << e.what());
        }
    }
    //   else {
    //      cout << " does *not* exist\n";
    //   }
    return false;
}

void BaseServer::update_defs_server_state() {
    /// The Job submission interval, and host port are not persisted, on the DEFS
    /// Hence when restoring from a checkpoint file, Be sure to update server state

    // Do any *one* time setup on the defs

    // Set the server environment *ON* the defs, so that generate variables can be created.
    // gets the environment as read in by the server, and make available for defs
    // ECF_HOME .
    // ECF_CHECK ecf.check
    // ECF_CHECKOLD ecf.check.b
    std::vector<std::pair<std::string, std::string>> envVec;
    serverEnv_.variables(envVec);
    defs_->server_state().add_or_update_server_variables(envVec);
    defs_->server_state().set_persona_default(
        serverEnv_.personas_enabled() ? std::optional<std::string>(serverEnv_.default_persona().value_or(""))
                                      : std::nullopt);

    defs_->server_state().hostPort(serverEnv_.hostPort());
    defs_->server_state().set_state(serverState_);

    // let the defs store the job submission interval, & whether we want job generation.testing can disable this
    defs_->server_state().jobSubmissionInterval(serverEnv_.submitJobsInterval());
    defs_->server_state().jobGeneration(serverEnv_.jobGeneration());
    LOG_ASSERT(defs_->server_state().jobSubmissionInterval() != 0, "");

    // Since we have reloaded Defs, make sure clients, re-sync by resetting change and modify numbers on server
    defs_->set_state_change_no(Ecf::state_change_no());
    defs_->set_modify_change_no(Ecf::modify_change_no());

    /// System needs defs to handle process that have died, and need to flagged as aborted
    ecf::System::instance()->setDefs(defs_);
}

void BaseServer::set_server_state(SState::State ss) {
    serverState_    = ss;
    stats().status_ = static_cast<int>(serverState_);
    defs_->server_state().set_state(serverState_);
}

/// ======================================================================================
/// AbstractServer function.
/// ======================================================================================

std::pair<std::string, std::string> BaseServer::hostPort() const {
    return serverEnv_.hostPort();
}

void BaseServer::updateDefs(defs_ptr defs, bool force) {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::updateDefs: Loading new suites" << std::endl;
    }

    // After the absorb, input defs will be left with NO suites.
    defs_->absorb(defs.get(), force);

    defs_->set_most_significant_state();
    LOG_ASSERT(defs_->server_state().jobSubmissionInterval() != 0, "");

    if (serverState_ == SState::RUNNING) {
        ecf::visit_all(*defs_, BootstrapDefs{});
    }
}

void BaseServer::clear_defs() {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::clear_defs()" << std::endl;
    }

    defs_->clear();
}

bool BaseServer::checkPtDefs(ecf::CheckPt::Mode m, int check_pt_interval, int check_pt_save_time_alarm) {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::checkPtDefs() mode(" << m << ") check_pt_interval(" << check_pt_interval
                  << ") check_pt_save_time_alarm(" << check_pt_save_time_alarm << ")" << std::endl;
    }

    if (m == ecf::CheckPt::UNDEFINED && check_pt_interval == 0 && check_pt_save_time_alarm == 0) {
        return checkPtSaver_.explicitSave(); // will always save
    }
    else {
        if (m != ecf::CheckPt::UNDEFINED) {
            serverEnv_.set_check_mode(m);
            stats().checkpt_mode_ = serverEnv_.checkMode();
        }
        if (check_pt_interval > 0) {
            serverEnv_.set_checkpt_interval(check_pt_interval);
            stats().checkpt_interval_ = check_pt_interval;
        }
        if (check_pt_save_time_alarm > 0) {
            serverEnv_.set_checkpt_save_time_alarm(check_pt_save_time_alarm);
            stats().checkpt_save_time_alarm_ = check_pt_save_time_alarm;
        }
    }
    return true;
}

void BaseServer::restore_defs_from_checkpt() {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::restore_defs_from_checkpt()" << std::endl;
    }

    if (serverState_ != SState::HALTED) {
        throw std::runtime_error("Cannot restore from checkpt the server must be halted first");
    }

    if (!defs_->suites().empty()) {
        // suites must be deleted manually first
        throw std::runtime_error("Cannot restore from checkpt the server suites must be deleted first");
    }

    // The server attribute in force afterwards is that of the checkpoint, or else that of the configuration file
    defs_->server_state().clear_permissions();
    try {
        loadCheckPtFile();
    }
    catch (...) {
        // Whatever failed, the configured attribute stays in force
        (void)apply_server_permissions();
        throw;
    }
    if (!apply_server_permissions()) {
        // The server stays as configured: without a server attribute, and without the refused definitions
        discard_failed_restore();
        update_defs_server_state();
        (void)apply_server_permissions();
        throw std::runtime_error("Cannot restore from checkpt: " + unconfigured_permissions_message());
    }
    log_permissions_summary();
}

bool BaseServer::apply_server_permissions() {
    const auto* configured = serverEnv_.permissions();
    if (defs_->server_state().permissions()) {
        if (!configured) {
            return false;
        }
        permissions_source_ = "checkpoint";
        return true;
    }
    if (configured) {
        defs_->server_state().set_permissions(*configured);
        permissions_source_ = "configuration file";
    }
    else {
        permissions_source_ = "none";
    }
    return true;
}

std::string BaseServer::unconfigured_permissions_message() const {
    return "the checkpoint carries a server Permissions attribute, but the configuration file " +
           ecf::Host{}.prefix_host_and_port(serverEnv_.the_port(), Ecf::CONFIG_FILE()) +
           " sets none (/ecflow/server/permissions); remove the Permissions attributes from the checkpoint "
           "files, or configure a server attribute";
}

void BaseServer::log_permissions_summary() const {
    // At most this many sticky users are named
    constexpr std::size_t max_named = 10;

    const auto* server = defs_->server_state().permissions();
    std::vector<std::string> sticky;
    if (server) {
        for (const auto& entry : server->entries()) {
            if (entry.sticky) {
                sticky.push_back(entry.user);
            }
        }
    }
    std::string named;
    for (std::size_t i = 0; i < sticky.size() && i < max_named; ++i) {
        named += (i == 0 ? "" : ", ") + sticky[i];
    }
    if (sticky.size() > max_named) {
        named += ", ... (" + std::to_string(sticky.size() - max_named) + " more)";
    }

    // The mode in force, which the white list alone does not tell
    std::string mode = "unrestricted";
    switch (ecf::authorisation_mode(*this)) {
        case ecf::AuthorisationMode::Permissions:
            mode = serverEnv_.audit_only() ? "permissions (audit only)" : "permissions";
            break;
        case ecf::AuthorisationMode::WhiteList:
            mode = "whitelist";
            break;
        case ecf::AuthorisationMode::Unrestricted:
            break;
    }

    // Without a server attribute, no node carries one: the tree is not walked
    std::size_t nodes = 0;
    if (server) {
        for (const auto* node : ecf::get_all_nodes(static_cast<const Defs&>(*defs_))) {
            nodes += node->permissions() ? 1 : 0;
        }
    }

    for (const auto& line :
         std::vector<std::string>{"Permissions:",
                                  "  Mode = " + mode,
                                  "  Source = " + permissions_source_,
                                  "  Users = " + std::to_string(server ? server->entries().size() : 0),
                                  "  Sticky users = " + (sticky.empty() ? "none" : named),
                                  "  Nodes with permissions = " + std::to_string(nodes)}) {
        ecf::log(Log::MSG, line);
    }
}

void BaseServer::nodeTreeStateChanged() {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::nodeTreeStateChanged()" << std::endl;
    }

    // will only actually save if configuration allows it
    checkPtSaver_.saveIfAllowed();
}

bool BaseServer::allowTaskCommunication() const {
    return (serverState_ != SState::HALTED) ? true : false;
}

void BaseServer::shutdown() {
    ///           User Request    Task Request   Job Scheduling   Check-pointing
    /// RUNNING      yes               yes              yes            yes
    /// SHUTDOWN     yes               yes              no             yes
    /// HALTED       yes               no               no             no
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::shutdown. Stop Scheduling new jobs only" << std::endl;
    }

    // Stop server from creating new jobs. Do not stop the checkPtSaver_ since
    // the jobs communication with server can still change state. Which we want
    // to check point.
    traverser_.stop();

    // Continue check pointing since, we allow tasks communication. This can change node
    // tree state. Which we *must* be able to checkpoint.
    // If we go from HALTED --> SHUTDOWN, then check pointing  needs to be enabled
    checkPtSaver_.start();

    // Stop all Mirror/Aviso attributes (i.e. background threads are stopped)
    ecf::visit_all(*defs_, ShutdownDefs{});

    // Will update defs as well to stop job scheduling
    set_server_state(SState::SHUTDOWN);
}

void BaseServer::halted() {
    ///           User Request    Task Request   Job Scheduling   Check-pointing
    /// RUNNING      yes               yes              yes            yes
    /// SHUTDOWN     yes               yes              no             yes
    /// HALTED       yes               no               no             no
    if (serverEnv_.debug()) {
        std::cout
            << "   BaseServer::halted. Stop Scheduling new jobs *and* block task communication. Stop check pointing. "
               "Only accept user request"
            << std::endl;
    }

    // Stop server from creating new jobs. i.e Job scheduling.
    traverser_.stop();

    // *** CRITICAL*** when the server is halted, we ***MUST NOT*** do any further check pointing
    // In a typical operational scenario where we have a home, and backup servers.
    // The checkpoint file is copied to the backup servers periodically (via a task)
    // hence we want to preserve the state of the last checkpoint.
    // Added after discussion with Axel.
    checkPtSaver_.stop();

    // Stop all Mirror/Aviso attributes (i.e. background threads are stopped)
    ecf::visit_all(*defs_, ShutdownDefs{});

    // Stop the task communication with server. Hence nodes can be stuck
    // in submitted/active states. Task based command will continue attempting,
    // communication with the server for up to ECF_TIMEOUT.
    // Will update defs as well to stop job scheduling
    set_server_state(SState::HALTED);
}

void BaseServer::restart() {
    ///           User Request    Task Request   Job Scheduling   Check-pointing
    /// RUNNING      yes               yes              yes            yes
    /// SHUTDOWN     yes               yes              no             yes
    /// HALTED       yes               no               no             no
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::restart" << std::endl;
    }

    // The server state *MUST* be set, *before* traverser_.start(), since that can kick off job traversal.
    // Job Scheduling can only be done under RUNNING state, hence must be before traverser_.start();
    //
    // If we placed set_server_state(SState::RUNNING); after we can miss time slots
    //    See:: SUP 571- Time dependency after halt/checkpoint
    set_server_state(SState::RUNNING);

    traverser_.start();
    checkPtSaver_.start();

    ecf::visit_all(*defs_, BootstrapDefs{});
}

bool BaseServer::reloadPasswdFile(std::string& errorMsg) {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::reloadPasswdFile" << std::endl;
    }
    // The authentication in force is logged after each successful reload
    if (!authentication().reload_passwd_file(errorMsg)) {
        return false;
    }
    serverEnv_.log_authentication();
    return true;
}

bool BaseServer::reloadCustomPasswdFile(std::string& errorMsg) {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::reloadCustomPasswdFile " << std::endl;
    }
    // The authentication in force is logged after each successful reload
    if (!authentication().reload_custom_passwd_file(errorMsg)) {
        return false;
    }
    serverEnv_.log_authentication();
    return true;
}

void BaseServer::traverse_node_tree_and_job_generate(const boost::posix_time::ptime& time_now,
                                                     bool user_cmd_context) const {
    traverser_.traverse_node_tree_and_job_generate(time_now, user_cmd_context);
}

bool BaseServer::reloadWhiteListFile(std::string& errorMsg) {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::reloadWhiteListFile" << std::endl;
    }
    if (!serverEnv_.reloadWhiteListFile(errorMsg)) {
        return false;
    }
    log_permissions_summary();
    return true;
}

bool BaseServer::lock(const std::string& user) {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::lock " << user << std::endl;
    }

    if (userWhoHasLock_.empty()) {
        userWhoHasLock_           = user;
        stats().locked_by_user_   = user;
        server_state_to_preserve_ = state();
        shutdown();
        return true;
    }
    else if (userWhoHasLock_ == user && serverState_ == SState::SHUTDOWN) {
        // Same user attempting multiple locks
        return true;
    }
    return false;
}
void BaseServer::unlock() {
    if (serverEnv_.debug()) {
        std::cout << "   BaseServer::unlock " << userWhoHasLock_ << std::endl;
    }

    userWhoHasLock_.clear();
    stats().locked_by_user_.clear();

    switch (server_state_to_preserve_) {
        case SState::RUNNING:
            restart();
            break;
        case SState::SHUTDOWN:
            shutdown();
            break;
        case SState::HALTED:
            halted();
            break;
    }
}
const std::string& BaseServer::lockedUser() const {
    return userWhoHasLock_;
}

int BaseServer::poll_interval() const {
    return serverEnv_.submitJobsInterval();
}

void BaseServer::debug_server_on() {
    serverEnv_.set_debug(true);
    std::cout << "\nEnable DEBUG, start with DUMP of server environment:\n\n";
    std::cout << serverEnv_.dump() << std::endl;
}

void BaseServer::debug_server_off() {
    serverEnv_.set_debug(false);
}

bool BaseServer::debug() const {
    return serverEnv_.debug();
}

void BaseServer::sigterm_signal_handler() {
    if (io_.stopped()) {
        if (serverEnv_.debug()) {
            std::cout << "-->BaseServer::sigterm_signal_handler(): io_context has stopped returning " << std::endl;
        }
        return;
    }

    if (serverEnv_.debug()) {
        std::cout << "BaseServer::sigterm_signal_handler(): Received SIGTERM : starting check pointing" << std::endl;
    }
    ecf::log(Log::MSG, "BaseServer::sigterm_signal_handler(): Received SIGTERM : starting check pointing");

    defs_->flag().set(ecf::Flag::ECF_SIGTERM);
    checkPtDefs();

    ecf::log(Log::MSG, "BaseServer::sigterm_signal_handler(): finished check pointing");
    if (serverEnv_.debug()) {
        std::cout << "BaseServer::sigterm_signal_handler(): finished check pointing" << std::endl;
    }

    // We need re-wait each time signal handler is called
    signals_.async_wait([this](boost::system::error_code /*ec*/, int /*signo*/) { sigterm_signal_handler(); });
}
