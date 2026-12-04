// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief Works with class Signal
///
/// When a child process terminates it does not disappear entirely.
/// Instead, it becomes a ‘zombie process’ which is no longer capable of executing,
/// but which still has a PID and an entry in the process table.
/// This is indicated by the state code Z in ps or top.
///
/// The presence of a moderate number of zombie processes is not particularly harmful,
/// but they add unnecessary clutter that can be confusing to the administrator.
/// In extreme cases they could exhaust the number of available process table slots.
///
/// For these reasons, well-behaved programs should ensure that zombie processes are removed in a timely manner.
/// The process of eliminating zombie processes is known as ‘reaping’.
/// The simplest method is to call wait, but this will block the parent process if the child has not yet terminated.
/// Alternatives are to use waitpid to poll or SIGCHLD to reap asynchronously.
/// The Class uses waitpid.
///

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <sys/types.h> // for pid_t

#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/Spawn.hpp"
#include "ecflow/node/NodeFwd.hpp"

namespace ecf {

class PersonaAttr;
struct Process;

///
/// @brief Identifies how close_descriptors_from() closed the descriptors.
///
enum class DescriptorClosing {
    CloseRange, ///< A single close_range system call closed them
    Loop        ///< Every descriptor number below the limit on open files was closed in turn
};

///
/// @brief Closes every descriptor numbered @p first or above.
///
/// @details Meant for the child of fork(), before exec, where only async-signal-safe calls are allowed; it makes no
/// other. On Linux, where the close_range system call is known at build time, a single call closes the descriptors,
/// whatever their number. Where it is not, and when the call fails at run time (for example, with ENOSYS on a kernel
/// older than 5.9), every descriptor number from @p first up to sysconf(_SC_OPEN_MAX) is closed in turn, whose cost
/// grows with that limit. Either way, no descriptor numbered @p first or above remains open.
///
/// @param first The lowest descriptor number to close.
/// @param allow_close_range When false, every descriptor number is closed in turn, even where close_range is
/// available; used to test that path.
/// @return The method that closed the descriptors.
///
DescriptorClosing close_descriptors_from(int first, bool allow_close_range = true);

/// Job submission in ECF is a two phase step.
/// phase 1: Spawn of ECF_JOB_CMD
/// phase 2: Invocation of ECF_JOB_CMD, this creates the *real* job which communicates with the server
/// For TEST     :ECF_JOB_CMD = "%ECF_JOB% 1> %ECF_JOBOUT% 2>&1
///     this collapses phase 1 and 2, to a single step
/// For Operation:ECF_JOB_CMD = ecf_submit %USER% %REMOTE_HOST% %ECFJOB% %ECFJOBOUT%'
///     This uses ecf_submit,This spawns the process to the different load levellers depending on OS, etc.
///   and hence involves at least 2 process.
/// This class handles phase 1, we capture the death of the child process
/// and hence this class will not in operations handle the death of the real job
/// created by ecf_submit.

class System {
private:
    System();

public:
    // Disable copy (and move) semantics
    System(const System&)            = delete;
    System& operator=(const System&) = delete;
    System(System&&)                 = delete;
    System& operator=(System&&)      = delete;

    ~System();

    static System* instance();

    /// Destroy the singleton. used in test only, to avoid valgrind issues
    static void destroy();

    ///
    /// @brief Holds the configuration of System, set by the server from its settings.
    ///
    /// Every member has a default that leaves the log as without the configuration, so that a user of libs/node other
    /// than the server is unaffected. A finer setting is added as a further member, with its own default, without
    /// changing set_configuration().
    ///
    struct Configuration
    {
        /// Whether the spawn, context and termination records of the spawned commands are written to the log, as
        /// `EXT` records; set by `/ecflow/server/log/commands/enabled` in `<host>.<port>.ecf.cfg`.
        bool log_commands = false;

        /// Whether the commands are run as their Personas. When set, every command is spawned by ecf::os::spawn(): as
        /// its Persona, resolved in the account database before the child is created, or, without a Persona, as the
        /// default Persona (default_persona), otherwise as the server account without privileges; a command that
        /// cannot be run so is never run. When unset, every command
        /// is spawned as before Personas existed, a command meant for a Persona being logged as run by the server
        /// account, without any lookup.
        bool personas_enabled = false;

        /// The default Persona, set by `/ecflow/server/persona/default`: with Personas enabled, the account under which
        /// the commands of a node without an effective Persona run, resolved and checked as any Persona; none runs them
        /// as the server account without privileges. A refused effective Persona never falls back to it.
        std::optional<std::string> default_persona;

        /// The account database in which Personas are resolved; the database of the operating system when null.
        std::shared_ptr<const ecf::os::AccountDatabase> accounts;
    };

    ///
    /// @brief Replaces parts of the spawn of commands, for unit tests only; nothing outside the C++ API sets them.
    ///
    struct TestSeams
    {
        /// Called with the process id of a child, after its creation and before its registration
        std::function<void(pid_t)> before_registration;
        /// Replaces ecf::os::spawn() on the path of Personas
        std::function<ecf::os::Spawned(const ecf::os::ChildPlan&)> spawner;
        /// Replaces ecf::os::run_capture() in capture()
        std::function<ecf::os::Captured(const ecf::os::ChildPlan&)> capturer;
        /// Called whenever the spawn used before Personas existed creates a child
        std::function<void()> on_existing_spawn;
    };

    ///
    /// @brief Sets the test seams, which apply to the commands spawned from then on; for unit tests only.
    ///
    /// @param[in] seams The seams; discarded with the instance by destroy().
    ///
    void set_test_seams(const TestSeams& seams) { seams_ = seams; }

    ///
    /// @brief Records the termination of a child, as the handler of SIGCHLD does once it has collected it; for unit
    ///        tests only, to deliver the termination of a process id given through TestSeams::spawner.
    ///
    /// @param[in] pid The process id of the child.
    /// @param[in] status Its wait status.
    ///
    static void deliver_termination(pid_t pid, int status);

    ///
    /// @brief Sets the configuration, which applies to the commands spawned from then on.
    ///
    /// @param[in] configuration The configuration; discarded with the instance by destroy().
    ///
    void set_configuration(const Configuration& configuration) { configuration_ = configuration; }

    ///
    /// @brief Returns the configuration.
    ///
    /// @return The configuration; the defaults of Configuration until set_configuration() is called.
    ///
    const Configuration& configuration() const { return configuration_; }

    /// Let the server set this. Typically only set once, however in test  can be many times
    /// Note:: In test the Defs file in the server can be cleared, i.e. for each new test
    ///        Hence we maintain a weak_ptr to the Defs.
    void setDefs(const defs_ptr& defs) { defs_ = defs; }

    // return true, if command can be spawned, else false.
    // For jobs, We cannot store reference to Task*, as future functionality like
    // auto-migrate, etc, means we may end up pointing to garbage.
    // so instead we will store absNodePath. For other commands this can be empty
    enum CmdType { ECF_JOB_CMD, ECF_KILL_CMD, ECF_STATUS_CMD };

    ///
    /// @brief The name and the value of each variable substituted to render a command, in the order of first use.
    ///
    using Context = std::vector<std::pair<std::string, std::string>>;

    ///
    /// @brief Spawns a command, without waiting for its termination.
    ///
    /// The command is logged as @p cmdToLog, never as @p cmdToSpawn, so that the log holds no credential the server
    /// can recognise: the caller renders @p cmdToLog with the value of every credential variable masked (see
    /// Node::SubstitutionRecord), and System masks it further with ecf::mask_credentials(), for the credentials
    /// written literally. A secret under any other name, in any other form, is logged as it is. @p cmdToLog is
    /// kept with the process, for the records written at its termination.
    ///
    /// When Configuration::log_commands is set, the spawn is followed by an `EXT` spawn record holding @p cmdToLog,
    /// with its line breaks written as `\n`, and an `EXT` context record holding @p context as a JSON object, e.g.
    /// `{"QUEUE":"nf","OPTS":"-q nf --x=1"}`, each value masked by ecf::mask_credentials(); each record is one line.
    /// A name given more than once keeps its position and its last value.
    ///
    /// @param[in] cmd_type The kind of command
    /// @param[in] cmdToSpawn The command, as rendered, run by `/bin/sh -c`
    /// @param[in] cmdToLog The command as rendered for the log, with the value of every credential variable masked
    /// @param[in] context The variables substituted to render the command, with the value of every credential
    /// variable masked
    /// @param[in] absPath The path of the node of the command
    /// @param[out] errorMsg Receives the reason of a failure to fork, or, with Personas enabled, the reason the command
    /// could not be run as its Persona, also logged as an error
    /// @param[in] persona The effective Persona of the node of the command, or nullptr when it has none
    /// @param[out] refusal Receives the reason for a Persona-enabled launch refusal without the rendered command,
    ///                     when provided; empty otherwise.
    /// @return True when the command was spawned.
    ///
    /// With Personas enabled (Configuration::personas_enabled), the account of the Persona is looked up and checked
    /// (ecf::os::PersonaEligibility) before the child is created, then the command is spawned by ecf::os::spawn(); a
    /// refusal, a failure to create the child or a failure of its set-up is reported, and the command is not run under
    /// any other account. A child whose set-up failed is registered with a mark, so that its termination is collected
    /// and never reported, even for a later command given the same process id. SIGCHLD is never unblocked here.
    ///
    bool spawn(CmdType cmd_type,
               const std::string& cmdToSpawn,
               const std::string& cmdToLog,
               const Context& context,
               const std::string& absPath,
               std::string& errorMsg,
               const PersonaAttr* persona = nullptr,
               std::string* refusal       = nullptr);

    ///
    /// @brief Runs a command of a node, reads its standard output, and waits for it; for ECF_FETCH and ECF_SCRIPT_CMD.
    ///
    /// @details Meant for the path of Personas (Configuration::personas_enabled): the command runs with the identity
    ///          that a job command of the node would have (its effective Persona, otherwise the default Persona,
    ///          otherwise the server account without privileges), set up by ecf::os::run_capture(), its standard input
    ///          and standard error on /dev/null. The child is collected here, by its process id, as pclose() does; it
    ///          is not registered. A refusal, a failed set-up and a failure to read the output are also logged as
    ///          errors; a command that ran and failed is reported to the caller only, as popen() reports it. The
    ///          output is split into lines as popen() and fgets() split it (ecf::os::lines_as_read_by_fgets(), with
    ///          LINE_MAX). With Personas disabled, it runs the command as the server account the same way, without any
    ///          lookup; the caller uses popen() instead.
    ///
    /// @param[in] what The kind of command, for the messages (e.g. "ECF_FETCH").
    /// @param[in] command The command, as rendered, run by `/bin/sh -c`.
    /// @param[in] absPath The path of the node of the command.
    /// @param[in] persona The effective Persona of the node, or nullptr when it has none.
    /// @param[out] lines Receives the lines of the standard output, without their line breaks.
    /// @param[out] errorMsg Receives the reason of a failure: a refused account, a failed set-up, an output that
    ///                      cannot be read, a command that exits with a non-zero status or is ended by a signal.
    /// @return True when the command ran and exited with status 0.
    ///
    bool capture(const std::string& what,
                 const std::string& command,
                 const std::string& absPath,
                 const PersonaAttr* persona,
                 std::vector<std::string>& lines,
                 std::string& errorMsg);

    ///
    /// @brief Returns whether Personas are enabled, without creating the instance.
    ///
    /// @return Configuration::personas_enabled of the instance, or false when there is none (a program other than the
    ///         server, which never configures System).
    ///
    static bool personas_enabled() { return instance_ != nullptr && instance_->configuration_.personas_enabled; }

    ///
    /// @brief Selects the Persona account for a command without consulting the account database.
    ///
    /// @param[in] persona The effective Persona of the node, or nullptr to use the configured default.
    /// @return A borrowed pointer to the selected name, or nullptr when no Persona applies. The pointer is valid
    ///         while the supplied Persona or the server configuration providing the name is unchanged.
    ///
    static const std::string* selected_persona_user(const PersonaAttr* persona);

    // Handle children that have stopped,aborted or terminated, etc.
    // The signal handler is kept as light as possible, since it is re-entrant.
    // So Signal handles stores the termination state which handled later
    // by processTerminatedChildren. Typically, when we un-block SIGCHILD
    void processTerminatedChildren();

    /// returns the number of active process.
    /// for debug only
    int process() const;

private:
    /// Install signals that can catch signal from child process termination
    static void catchChildProcessTermination();

    ///
    /// @brief Reports an unsuccessful command and updates its task or alias, when present.
    ///
    /// @param[in] process The command, including the Persona selected when it was spawned.
    /// @param[in] outcome The nonzero exit status or terminating signal as text.
    ///
    void died(const Process& process, const std::string& outcome);

    /// Does the real work of spawning children; returns 0 and the pid of the child on success
    int sys(CmdType,
            const std::string& cmdToSpawn,
            const std::string& cmdToLog,
            const std::string& absPath,
            pid_t& child_pid,
            std::string& errorMsg);

    static std::string cmd_type(CmdType);

    ///
    /// @brief Prepares the identity and the environment of a command, with Personas enabled.
    ///
    /// @param[in] persona The effective Persona of the node, or nullptr: the default Persona then applies, if any.
    /// @param[in,out] plan Receives the identity, when there is one, and the environment.
    /// @param[out] as Receives how the command runs, for the messages: " as Persona <user>", " as the default Persona
    ///                <user>" or " without a Persona".
    /// @param[out] reason Receives the reason the account may not run the command.
    /// @return True when the command may run.
    ///
    bool
    plan_identity(const PersonaAttr* persona, ecf::os::ChildPlan& plan, std::string& as, std::string& reason) const;

    ///
    /// @brief Spawns a command with Personas enabled, as its Persona or, without one, as the default Persona, otherwise
    ///        as the server account without privileges; see spawn().
    ///
    /// @param[in] cmd_type The kind of command.
    /// @param[in] cmdToSpawn The command, as rendered.
    /// @param[in] cmdToLog The command as rendered for the log.
    /// @param[in] absPath The path of the node of the command.
    /// @param[in] persona The effective Persona, or nullptr.
    /// @param[out] child_pid Receives the process id of the command, when it runs.
    /// @param[out] errorMsg Receives the reason the command does not run, without the rendered command.
    /// @return True when the command runs, or its outcome is unknown and follows from its wait status.
    ///
    bool spawn_with_personas(CmdType cmd_type,
                             const std::string& cmdToSpawn,
                             const std::string& cmdToLog,
                             const std::string& absPath,
                             const PersonaAttr* persona,
                             pid_t& child_pid,
                             std::string& errorMsg);

    ///
    /// @brief Registers a child of the existing spawn, so that its termination is collected.
    ///
    /// @param[in] cmd_type The kind of command.
    /// @param[in] cmdToSpawn The command spawned.
    /// @param[in] cmdToLog The command as rendered for the log.
    /// @param[in] absPath The path of the node of the command.
    /// @param[in] pid The process id of the child.
    /// @param[in] discarded Whether its termination is collected without being reported.
    ///
    void register_process(CmdType cmd_type,
                          const std::string& cmdToSpawn,
                          const std::string& cmdToLog,
                          const std::string& absPath,
                          pid_t pid,
                          bool discarded);

private:
    weak_defs_ptr defs_; // weak_ptr is an observer of a shared_ptr
    Configuration configuration_;
    TestSeams seams_;
    static System* instance_;
};

} // namespace ecf
