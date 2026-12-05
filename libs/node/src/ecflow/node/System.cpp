// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstring>
#include <unistd.h>

#include <sys/wait.h> // for waitpid

#if defined(__linux__)
    #include <sys/syscall.h> // for syscall, and __NR_close_range where the kernel headers define it
#endif

#ifndef O_WRONLY
    #include <fcntl.h>
#endif

#include <nlohmann/json.hpp>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/MaskCredentials.hpp"
#include "ecflow/core/os/PersonaEligibility.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Signal.hpp"
#include "ecflow/node/Submittable.hpp"
#include "ecflow/node/SuiteChanged.hpp"
#include "ecflow/node/System.hpp"

// #define DEBUG_FORK 1
// #define DEBUG_CATCH_CHILD 1
// #define DEBUG_TERMINATED_CHILD 1
// #define DEBUG_CHILD_ABORT 1

#ifdef DEBUG_FORK
    #include <iostream>
#endif

extern char** environ; // the environment of the server, given to the commands

namespace ecf {

// ===========================================================================
// Process
// ===========================================================================
struct Process
{
public:
    Process(const std::string& absPath,
            const std::string& cmdToSpawn,
            const std::string& cmdToLog,
            System::CmdType cmd_type,
            pid_t pid)
        : absNodePath_(absPath),
          cmd_(cmdToSpawn),
          logged_cmd_(cmdToLog),
          cmd_type_(cmd_type),
          pid_(pid) {}

    ///
    /// @brief Creates the entry of a child, marked as discarded or not.
    ///
    /// @param[in] absPath The path of the node of the command.
    /// @param[in] cmdToSpawn The command spawned.
    /// @param[in] cmdToLog The command as rendered for the log.
    /// @param[in] cmd_type The kind of command.
    /// @param[in] pid The process id of the child.
    /// @param[in] discarded Whether its termination is collected without being reported (a failed set-up).
    ///
    Process(const std::string& absPath,
            const std::string& cmdToSpawn,
            const std::string& cmdToLog,
            System::CmdType cmd_type,
            pid_t pid,
            bool discarded)
        : Process(absPath, cmdToSpawn, cmdToLog, cmd_type, pid) {
        discarded_ = discarded;
    }

    std::string absNodePath_;       // Path of the node of the command
    std::string cmd_;               // the command that was spawned
    std::string logged_cmd_;        // the command as rendered for the log, with its credentials masked
    System::CmdType cmd_type_;      // Type of command
    sig_atomic_t have_status_{0};   // Nonzero if this process has stopped or terminated.  */
    pid_t pid_;                     // The process ID of this child.
    int status_{0};                 // The status of this child; 0 if running,
                                    // otherwise a status value from waitpid
    bool discarded_{false};         ///< Whether the set-up of the child failed: its termination is collected, never
                                    ///< reported, on any task (D26)
    std::string persona_;           ///< Diagnostic wording for the Persona selected before spawning, if any.
    bool setup_unconfirmed_{false}; ///< Whether reading the result of the child set-up failed.
    weak_node_ptr target_;          ///< The node instance of a Persona-enabled command at launch.
    std::optional<unsigned int> attempt_; ///< Its generation at launch, when it had a task or alias.
};
std::vector<Process> processVec_;

/* Nonzero means some child's status has changed
   so look at process_list for the details.  */
volatile int process_status_change_ = 0;

// ===========================================================================
// System
// ===========================================================================
System* System::instance_ = nullptr;

System* System::instance() {
    if (instance_ == nullptr) {

        // Block SIGCHLD so that we control, when child process termination is handled
        ecf::Signal::block_sigchild();

        // install signal handler, that will catch Child process termination
        // The install function can be called asynchronously, and hence deserves
        // special consideration. Currently we temporarily unblock pending
        // SIGCHLD signals at the end of Job generation, and then block them again.
        // During the brief moment between unblock/block we expect
        // the handler to be called.
        catchChildProcessTermination();

        instance_ = new System();
    }
    return instance_;
}

void System::destroy() {
    delete instance_;
    instance_ = nullptr;
}

System::System()  = default;
System::~System() = default;

namespace {

// The text with its line breaks written as \n, so that it is written as a single record of the log
std::string on_one_line(const std::string& text) {
    std::string line;
    line.reserve(text.size());
    for (char c : text) {
        if (c == '\n') {
            line += "\\n";
        }
        else if (c == '\r') {
            line += "\\r";
        }
        else {
            line += c;
        }
    }
    return line;
}

// The variables as a JSON object, in the order given, so that the boundaries of each name and value are explicit;
// each value is masked by the fixed rules, line breaks are escaped, and bytes that are not UTF-8 are replaced
std::string as_json(const System::Context& context) {
    auto object = nlohmann::ordered_json::object();
    for (const auto& [name, value] : context) {
        object[name] = mask_credentials(value);
    }
    return object.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

// The prefix of every record of a spawned command, e.g. "ECF_JOB_CMD spawn pid(48213) path(/s/f/t)"
std::string record_prefix(const std::string& cmd_type, const char* event, pid_t pid, const std::string& absPath) {
    return cmd_type + " " + event + " pid(" + std::to_string(pid) + ") path(" + absPath + ")";
}

} // namespace

bool System::spawn(System::CmdType cmd_type,
                   const std::string& cmdToSpawn,
                   const std::string& cmdToLog,
                   const Context& context,
                   const std::string& absPath,
                   std::string& errorMsg,
                   const PersonaAttr* persona,
                   std::string* refusal) {
#ifdef DEBUG_FORK
    LogToCout logToCoutAsWell;
    LOG(Log::DBG, "  System::spawn path(" << absPath << ") cmd(" << cmdToSpawn << ") cmd_type(" << cmd_type << ")\n");
#endif

    std::string msg;
    pid_t child_pid = 0;
    if (refusal) {
        refusal->clear();
    }
    if (configuration_.personas_enabled) {
        // Never falls back to the spawn below: a command that cannot be run as configured is not run (R-EXE-0680)
        if (!spawn_with_personas(cmd_type, cmdToSpawn, cmdToLog, absPath, persona, child_pid, errorMsg)) {
            if (refusal) {
                *refusal = errorMsg;
            }
            errorMsg += " [ " + mask_credentials(cmdToLog) + " ]";
            ecf::log(Log::ERR, errorMsg);
            return false;
        }
    }
    else if (persona) {
        // Personas disabled: the command runs as the server account, without any lookup (R-EXE-0790)
        LOG(Log::WAR,
            System::cmd_type(cmd_type) << " of " << absPath << " runs as the server account, not as its Persona "
                                       << persona->user() << " (Personas are disabled)");
    }
    if (!configuration_.personas_enabled && sys(cmd_type, cmdToSpawn, cmdToLog, absPath, child_pid, msg)) {
        std::ostringstream ss;
        // The command is reported as rendered for the log, so that no credential reaches the log or the client
        ss << "Child process creation failed( " << msg << ") for command " << mask_credentials(cmdToLog);
        if (!absPath.empty()) {
            ss << " at path(" << absPath << ")";
        }
        errorMsg = ss.str();
#ifdef DEBUG_FORK
        LOG(Log::DBG, "  System::spawn returning false\n");
#endif
        return false;
    }

    if (configuration_.log_commands) {
        // The command and the context are masked as rendered by the caller, and further by the fixed rules, for the
        // credentials written literally
        const auto prefix = record_prefix(System::cmd_type(cmd_type), "spawn", child_pid, absPath);
        LOG(Log::EXT, prefix << " cmd[ " << on_one_line(mask_credentials(cmdToLog)) << " ]");

        LOG(Log::EXT,
            record_prefix(System::cmd_type(cmd_type), "context", child_pid, absPath) << " " << as_json(context));
    }
    return true;
}

int System::sys(System::CmdType cmd_type,
                const std::string& cmdToSpawn,
                const std::string& cmdToLog,
                const std::string& absPath,
                pid_t& spawned_pid,
                std::string& errorMsg) {
#ifdef DEBUG_FORK
    LogToCout logToCoutAsWell;
    LOG(Log::DBG, "  System::sys path(" << absPath << ")  cmd(" << cmdToSpawn << ")  cmd_type(" << cmd_type << ")\n");
#endif
    /**************************************************************************
     ?  Execute the command (cmdToSpawn) and return, DO NOT WAIT for the termination
     |  of the children.
     |  The stdin, stdout and stderr are closed (or redirected to /dev/null)
     =  PID in case of success or 0 in case of errors.
     ************************************o*************************************/
    pid_t child_pid = fork();

    if (child_pid == 0) { /* The child */

        close(2);
        if (auto f = open("/dev/null", O_WRONLY); f != 2) {
            close(f);
        }

        close(1);
        if (auto f = open("/dev/null", O_WRONLY); f != 1) {
            close(f);
        }

        close(0);
        if (auto f = open("/dev/null", O_RDONLY); f != 0) {
            close(f);
        }

        // Close every other descriptor inherited from the server, in particular its sockets: a child, or a job
        // left running, that holds the listening socket would keep the server from binding its port again after
        // a restart (i.e. the classic "Address in use")
        close_descriptors_from(3);

        execl("/bin/sh", "sh", "-c", cmdToSpawn.c_str(), (char*)nullptr);
        /*
         *  Maybe the file protection failed (no executable bit set)
         *  or the shell could not be found. Look at man execve(2).
         */
        _exit(127);
    }

    if (child_pid == -1) {
        errorMsg = MESSAGE("fork() error(" << strerror(errno) << ")");
        return 1;
    }

    if (seams_.on_existing_spawn) {
        seams_.on_existing_spawn();
    }
    register_process(cmd_type, cmdToSpawn, cmdToLog, absPath, child_pid, false);
    spawned_pid = child_pid;

#ifdef DEBUG_FORK
    // LogToCout logToCoutAsWell;
    LOG(Log::DBG, "   submit: Path(" << absPath << ") child_pid(" << child_pid << ") cmd(" << cmdToSpawn << ")");
#endif
    return 0;
}

void System::register_process(CmdType cmd_type,
                              const std::string& cmdToSpawn,
                              const std::string& cmdToLog,
                              const std::string& absPath,
                              pid_t pid,
                              bool discarded) {
    if (seams_.before_registration) {
        seams_.before_registration(pid);
    }
    // Store the process pid, so that we can wait for it; SIGCHLD is blocked until then, so that no termination is lost
    processVec_.emplace_back(absPath, cmdToSpawn, cmdToLog, cmd_type, pid, discarded);
}

bool System::spawn_with_personas(CmdType cmd_type,
                                 const std::string& cmdToSpawn,
                                 const std::string& cmdToLog,
                                 const std::string& absPath,
                                 const PersonaAttr* persona,
                                 pid_t& child_pid,
                                 std::string& errorMsg) {
    static_assert(ECF_JOB_CMD == 0 && ECF_KILL_CMD == 1 && ECF_STATUS_CMD == 2);
    node_ptr target;
    std::optional<unsigned int> attempt;
    if (const auto defs = defs_.lock(); defs && !absPath.empty()) {
        target = defs->findAbsNode(absPath);
        if (auto* task = target ? target->isSubmittable() : nullptr) {
            attempt = ++task->command_attempts_[cmd_type];
        }
    }

    ecf::os::ChildPlan plan;
    plan.command = cmdToSpawn;
    std::string as;
    std::string reason;
    if (!plan_identity(persona, plan, as, reason)) {
        errorMsg = "Could not run " + System::cmd_type(cmd_type) + " of " + absPath + as + ": " + reason;
        return false;
    }
    const std::string what = System::cmd_type(cmd_type) + " of " + absPath + as;

    // The entry is built, and room made for it, before the child exists: once the child may run, its registration
    // allocates nothing and cannot fail, so that its termination is always collected (D26)
    if (processVec_.size() == processVec_.capacity()) {
        processVec_.reserve(std::max<std::size_t>(16, 2 * processVec_.capacity())); // geometrically, as push_back does
    }
    Process entry(absPath, cmdToSpawn, cmdToLog, cmd_type, -1, false);
    entry.persona_ = as;
    entry.target_  = target;
    entry.attempt_ = attempt;

    ecf::os::Spawned spawned;
    try {
        spawned = seams_.spawner ? seams_.spawner(plan) : ecf::os::spawn(plan);
    }
    catch (const std::exception& e) {
        errorMsg = "Could not run " + what + ": " + e.what(); // nothing was created
        return false;
    }

    // Every child is registered, so that it is collected; one whose set-up failed is discarded on collection (D26)
    entry.pid_               = spawned.pid;
    entry.discarded_         = spawned.error.has_value();
    entry.setup_unconfirmed_ = spawned.unreadable != 0;
    if (seams_.before_registration) {
        seams_.before_registration(spawned.pid);
    }
    processVec_.push_back(std::move(entry)); // within the capacity reserved: no allocation
    if (spawned.error) {
        errorMsg = "Could not run " + what + ": " + spawned.error->message();
        return false;
    }
    if (spawned.unreadable != 0) {
        LOG(Log::WAR,
            "The set-up of " << what << " could not be confirmed (" << std::strerror(spawned.unreadable)
                             << "): the command may run, and its outcome follows from its exit status");
    }
    child_pid = spawned.pid;
    return true;
}

const std::string* System::selected_persona_user(const PersonaAttr* persona) {
    if (!personas_enabled()) {
        return nullptr;
    }
    if (persona) {
        return &persona->user();
    }
    const auto& default_persona = instance_->configuration_.default_persona;
    return default_persona ? &*default_persona : nullptr;
}

bool System::plan_identity(const PersonaAttr* persona,
                           ecf::os::ChildPlan& plan,
                           std::string& as,
                           std::string& reason) const {
    // The effective Persona, otherwise the default one; a refused effective Persona is never replaced by the default
    // (R-EXE-1190)
    const auto* user = selected_persona_user(persona);
    as               = " without a Persona";
    if (user) {
        as = persona ? " as Persona " : " as the default Persona ";
        as += *user;
    }
    try {
        if (user) {
            // Resolved here, in the server, before the child is created (R-EXE-0580)
            static const ecf::os::SystemAccountDatabase system_accounts;
            const ecf::os::AccountDatabase& accounts =
                configuration_.accounts ? *configuration_.accounts : system_accounts;
            auto identity = ecf::os::PersonaEligibility(accounts, ::getuid()).check(*user);
            if (!identity.ok()) {
                reason = identity.reason();
                return false;
            }
            // Taken once: the value of a Result that is not const is moved out
            plan.identity    = identity.value();
            plan.environment = ecf::os::persona_environment(*plan.identity, environ);
        }
        else {
            for (char** entry = environ; entry && *entry; ++entry) {
                plan.environment.emplace_back(*entry);
            }
        }
    }
    catch (const std::exception& e) {
        reason = e.what(); // the account database cannot be queried
        return false;
    }
    return true;
}

bool System::capture(const std::string& what,
                     const std::string& command,
                     const std::string& absPath,
                     const PersonaAttr* persona,
                     std::vector<std::string>& lines,
                     std::string& errorMsg) {
    ecf::os::ChildPlan plan;
    plan.command = command;
    std::string as;
    std::string reason;
    std::string ran = what + " of " + absPath;
    // The command itself is not quoted: as for popen() today, it is given by the caller, which reports it
    if (configuration_.personas_enabled && !plan_identity(persona, plan, as, reason)) {
        errorMsg = "Could not run " + ran + as + ": " + reason;
        ecf::log(Log::ERR, errorMsg);
        return false;
    }
    if (!configuration_.personas_enabled) {
        for (char** entry = environ; entry && *entry; ++entry) {
            plan.environment.emplace_back(*entry);
        }
    }
    ran += as;

    ecf::os::Captured captured;
    try {
        captured = seams_.capturer ? seams_.capturer(plan) : ecf::os::run_capture(plan);
    }
    catch (const std::exception& e) {
        errorMsg = "Could not run " + ran + ": " + e.what();
        ecf::log(Log::ERR, errorMsg);
        return false;
    }
    if (captured.error) {
        errorMsg = "Could not run " + ran + ": " + captured.error->message();
        ecf::log(Log::ERR, errorMsg);
        return false;
    }
    if (captured.unreadable != 0) {
        // As for the other commands: the outcome follows from the wait status (D26)
        LOG(Log::WAR,
            "The set-up of " << ran << " could not be confirmed (" << std::strerror(captured.unreadable)
                             << "): the command may run, and its outcome follows from its exit status");
    }
    if (captured.read_error != 0) {
        errorMsg = "Could not read the output of " + ran + ": " + std::strerror(captured.read_error);
        ecf::log(Log::ERR, errorMsg);
        return false;
    }
    if (WIFEXITED(captured.status) && WEXITSTATUS(captured.status) == 0) {
        // As popen() and fgets() read it while Personas are disabled (R-EXE-1210)
        lines = ecf::os::lines_as_read_by_fgets(captured.output, LINE_MAX);
        return true;
    }
    // A command that ran and failed is reported to the caller, as popen() reports it, without an error in the log
    if (WIFEXITED(captured.status)) {
        errorMsg = ran + " exited with status " + std::to_string(WEXITSTATUS(captured.status));
    }
    else if (WIFSIGNALED(captured.status)) {
        errorMsg = ran + " was ended by signal " + std::to_string(WTERMSIG(captured.status));
    }
    else {
        errorMsg = ran + " ended with the wait status " + std::to_string(captured.status);
    }
    return false;
}

DescriptorClosing close_descriptors_from(int first, [[maybe_unused]] bool allow_close_range) {
#if defined(__linux__) && defined(__NR_close_range)
    // The glibc wrapper, close_range(), appears only in glibc 2.34, and not in musl, while the number of the system
    // call is defined by the kernel headers of every supported Linux platform
    if (allow_close_range &&
        ::syscall(__NR_close_range, static_cast<unsigned int>(first), ~0U, static_cast<unsigned int>(0)) == 0) {
        return DescriptorClosing::CloseRange;
    }
#endif
    int fd_limit = sysconf(_SC_OPEN_MAX);
    for (int i = first; i < fd_limit; i++) {
        close(i);
    }
    return DescriptorClosing::Loop;
}

// Records the termination of a collected child in its entry; called by the handler of SIGCHLD, so that it neither
// allocates nor frees memory. Only an entry still waiting for its status matches: an entry whose status is recorded
// but not yet processed belongs to an earlier child, and a later child may have been given the same process id
static void record_termination(pid_t child_pid, int status) {
    for (auto& process : processVec_) {
        if (process.pid_ == child_pid && process.have_status_ == 0) {
            // Indicate that the status field has data to look at. We do this only after storing it.
            process.status_      = status;
            process.have_status_ = 1;
            // The program checks this flag from time to time, to see if there is any news in processVec_
            process_status_change_++;
            break;
        }
    }
}

void System::deliver_termination(pid_t pid, int status) {
    record_termination(pid, status);
}

static void catch_child(int sig)
/**************************************************************************
?  Catch the death of the child process
|  This function can be called asynchronously hence it could interfere
   with the rest of program. Hence this function does not allocate or
   free memory. We simply store the status, for later processing
************************************o*************************************/
{
#ifdef DEBUG_CATCH_CHILD
    std::cout << "   catch_child (process death) sig = " << sig << endl;
#endif

    int saved_errno = errno; // save error number since waitpid can change this
    int status;
    pid_t child_pid;

    // waitpid returns:
    //  - on success, returns the process ID of the child whose state has changed
    //  - if WNOHANG was specified and one or more child(ren) specified by pid exist,
    //    but have *NOT* yet changed state, then *0* is returned
    //    *** hence we MUST check for 0, other wise we will end up in an infinite loop **
    //  - returns -1 on error
    while ((child_pid = waitpid(-1, &status, WNOHANG)) != -1 && child_pid != 0) {
        record_termination(child_pid, status);
    }

    // restore error number
    errno = saved_errno;
}

void System::processTerminatedChildren() {
#ifdef DEBUG_TERMINATED_CHILD
    std::cout << "System::processTerminatedChildren() process_status_change_ = " << process_status_change_
              << "   processVec_.size() = " << processVec_.size() << endl;
    LogToCout logToCoutAsWell;
#endif
    if (process_status_change_ == 0) {
        return;
    }

    // Must be the first thing we do.
    process_status_change_ = 0;

    // Each entry is either removed, the loop continuing from the entry that follows it, or kept and passed
    for (auto i = processVec_.begin(); i != processVec_.end();) {

        if ((*i).have_status_ && (*i).discarded_) {
            // A child whose set-up failed, reported when it was spawned: its termination is never reported (D26)
            if (WIFEXITED((*i).status_) || WIFSIGNALED((*i).status_)) {
                i = processVec_.erase(i);
                continue;
            }
            else {
                (*i).have_status_ = 0;
            }
        }
        else if ((*i).have_status_) {

#ifdef DEBUG_TERMINATED_CHILD
            std::cout << "System::processTerminatedChildren(): " << System::cmd_type((*i).cmd_type_) << " path("
                      << (*i).absNodePath_ << ") pid(" << (*i).pid_ << ") has status(stopped or terminated)" << endl;
#endif
            // exit status is one of mutually exclusive [ WIFEXITED | WIFSIGNALED | WIFSTOPPED | WIFCONTINUED ]
            if (WIFEXITED((*i).status_)) {

                if (configuration_.log_commands) {
                    // Stamped with the time at which the server handles the termination
                    LOG(Log::EXT,
                        record_prefix(System::cmd_type((*i).cmd_type_), "exit", (*i).pid_, (*i).absNodePath_)
                            << " status(" << WEXITSTATUS((*i).status_) << ")");
                }

                // *Normal* termination via exit; every record of the process, and the abort reason derived from it,
                // holds the command as rendered for the log, so that no credential is written
                if (WEXITSTATUS((*i).status_)) {
                    // exit is non zero.
                    died(*i, "exited with status " + std::to_string(WEXITSTATUS((*i).status_)));
                }
                else {
                    // exit(0) child terminated normally
#ifdef DEBUG_TERMINATED_CHILD
                    LOG(Log::DBG,
                        System::cmd_type((*i).cmd_type_)
                            << " PID(" << (*i).pid_ << ") exited normally [ " << (*i).cmd_ << " ]");
#endif
                }

                // remove the process since it has terminated
                i = processVec_.erase(i);
                continue;
            }
            else if (WIFSIGNALED((*i).status_)) {

                if (configuration_.log_commands) {
                    // Stamped with the time at which the server handles the termination
                    LOG(Log::EXT,
                        record_prefix(System::cmd_type((*i).cmd_type_), "signal", (*i).pid_, (*i).absNodePath_)
                            << " signal(" << WTERMSIG((*i).status_) << ")");
                }

                // *abnormal* child process terminated by a signal
                died(*i, "died of signal " + std::to_string(WTERMSIG((*i).status_)));

                // remove the process since it has terminated
                i = processVec_.erase(i);
                continue;
            }
            else if (WIFSTOPPED((*i).status_)) {

                LOG(Log::WAR,
                    System::cmd_type((*i).cmd_type_) << " PID(" << (*i).pid_ << ") STOPPED? [ " << (*i).absNodePath_
                                                     << " ] [ " << mask_credentials((*i).logged_cmd_) << " ]");
                (*i).have_status_ = 0; // its next status is recorded in turn
            }
            else {

                // Can only be WIFCONTINUED. (XSI extension to POSIX)
                LOG(Log::WAR,
                    System::cmd_type((*i).cmd_type_) << " PID(" << (*i).pid_ << ") CONTINUED? [ " << (*i).absNodePath_
                                                     << " ] [ " << mask_credentials((*i).logged_cmd_) << " ]");
                (*i).have_status_ = 0; // its next status is recorded in turn
            }
        }
        else {
#ifdef DEBUG_TERMINATED_CHILD
            LOG(Log::DBG,
                System::cmd_type((*i).cmd_type_)
                    << " stray PID(" << (*i).pid_ << ") (ignored) [ " << (*i).cmd_ << " ]");
#endif
        }
        ++i;
    }

#ifdef DEBUG_TERMINATED_CHILD
    std::cout << "System::processTerminatedChildren() process size = " << processVec_.size() << endl;
#endif
}

int System::process() const {
    return static_cast<int>(processVec_.size());
}

// ============================================================================
// See: Advanced programming in the UNIX environment: Page 328
// Note: with sigaction the handle stays installed, until changed
//       this is different to the signal(..) which on some system needs
//       to be reinstalled at start/end of SignalFunction.
// ============================================================================
using SignalFunction = void (*)(int);
SignalFunction signal_(int signo, SignalFunction func) {
    struct sigaction act, oact;
    act.sa_handler = func;
    sigemptyset(&act.sa_mask);
    act.sa_flags = 0;
    if (signo == SIGALRM) {
#ifdef SA_INTERRUPT
        act.sa_flags |= SA_INTERRUPT;
#endif
    }
    else {
        // We intentionally try to set the SA_RESTART flag for all signals other than SIGALRM
        // so that any system call interrupted by these other signals in automatically restarted
#ifdef SA_RESTART
        act.sa_flags |= SA_RESTART;
#endif
    }

    if (sigaction(signo, &act, &oact) < 0) {
        return (SIG_ERR);
    }

    // Return the old handler
    return oact.sa_handler;
}

void System::catchChildProcessTermination() {
    // Call our local version (which uses sigaction) rather than the out date signal(..)
    signal_(SIGCHLD, catch_child);
}

void System::died(const Process& process, const std::string& outcome) {
    const auto& absNodePath = process.absNodePath_;
    const auto command      = cmd_type(process.cmd_type_);
    std::string subject     = command + process.persona_;
    // A signal or the launcher's exit code can arrive before the child switches to its selected identity.
    const bool may_not_have_run =
        process.setup_unconfirmed_ || WIFSIGNALED(process.status_) || WEXITSTATUS(process.status_) == 127;
    if (may_not_have_run && !process.persona_.empty()) {
        subject = command + " (intended to run" + process.persona_ + ")";
    }
    const std::string reason = MESSAGE(subject << " PID(" << process.pid_ << ") path(" << absNodePath << ") " << outcome
                                               << " [ " << mask_credentials(process.logged_cmd_) << " ]");
#ifdef DEBUG_CHILD_ABORT
    std::cout << "System::died path = '" << absNodePath << "'" << endl;
#endif

    /// always write to log, before returning
    ecf::log(Log::ERR, reason);

    /// If the Path is empty, then this could be something *OTHER THAN* job submission
    /// Typically testing, do not assert
    if (absNodePath.empty()) {
        return;
    }

    defs_ptr defs = defs_.lock();
    if (!defs.get()) {
        LOG_ASSERT(defs.get(), "System::died, defs not defined ???");
        return;
    }

    node_ptr node = defs->findAbsNode(absNodePath);
    if (!node.get()) {
#ifdef DEBUG_CHILD_ABORT
        std::cout << "System::died " << absNodePath << " could not be found in defs \n";
#endif
        return;
    }

    Submittable* submittable = node->isSubmittable();
    if (!submittable) {
#ifdef DEBUG_CHILD_ABORT
        std::cout << "System::died " << absNodePath << " path is NOT a Task or Alias \n";
#endif
        return;
    }

    // Keep historical exits in the log without attaching them to a replacement node, a new run or a later command.
    if (!process.persona_.empty() &&
        (process.target_.lock() != node || process.attempt_ != submittable->command_attempts_[process.cmd_type_])) {
        return;
    }

    // This function can get called at any time.
    // AND out of context of any command, hence we must handle case where Suite handles are used.
    // Otherwise the view will not know about aborted states.
    // ECFLOW-104 aborted state for a task following an error at submission
    SuiteChanged1 changed(submittable->suite());

    // Only failure of the JOB command should cause SUBMITTABLE to abort.
    // i.e Badly formed status and kill commands should not abort a running job
    const std::string detail = process.persona_.empty() ? std::string{} : subject + " " + outcome;
    switch (process.cmd_type_) {
        case System::ECF_JOB_CMD: {
            if (submittable->state() == NState::COMPLETE || submittable->state() == NState::ACTIVE) {
                submittable->set_command_failure(ecf::Flag::JOBCMD_FAILED, detail);
                // ABNORMAL flow
                // Occasionally TRIMURTI can time out and fail, even when the job is active or complete.(i.e for super
                // fast jobs) queued->submitted->active->complete  See: ECFLOW-1589 In this case we should *AVOID*
                // setting node to aborted.
                std::string str = "System::died: ECF_JOB_CMD *failed*, but state is ";
                str += NState::toString(submittable->state());
                str += "(";
                str += absNodePath;
                str += ") setting zombie flag";
                ecf::log(Log::ERR, str);
                submittable->get_flag().set(ecf::Flag::ZOMBIE);
#ifdef DEBUG_CHILD_ABORT
                std::cout << str << "\n";
#endif
                return;
            }

#ifdef DEBUG_CHILD_ABORT
            std::cout << "System::died aborting task " << absNodePath << "\n";
#endif
            // NORMAL flow   :  queued->submitted->abort  : for failing ECF_JOB_CMD
            //
            // Set state aborted since the job terminated abnormally, and provide a reason
            submittable->set_command_failure(ecf::Flag::JOBCMD_FAILED, {});
            submittable->aborted(reason);
            break;
        }
        case System::ECF_KILL_CMD:
            submittable->set_command_failure(ecf::Flag::KILLCMD_FAILED, detail);
            break;
        case System::ECF_STATUS_CMD:
            submittable->set_command_failure(ecf::Flag::STATUSCMD_FAILED, detail);
            break;
    };
}

std::string System::cmd_type(System::CmdType cmd_type) {
    switch (cmd_type) {
        case System::ECF_JOB_CMD:
            return "ECF_JOB_CMD";
        case System::ECF_KILL_CMD:
            return "ECF_KILL_CMD";
        case System::ECF_STATUS_CMD:
            return "ECF_STATUS_CMD";
        default:
            assert(false);
    }
    return "ECF_JOB_CMD";
}

} // namespace ecf
