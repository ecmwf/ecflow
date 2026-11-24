// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <sys/types.h>

#include "ecflow/core/os/AccountDatabase.hpp"

namespace ecf::os {

///
/// @brief Identifies a step of the set-up of a child process, between fork and exec, in the order they are taken.
///
enum class SetupStep : int {
    Descriptors     = 1, ///< Putting the standard streams on /dev/null and closing every other descriptor
    Groups          = 2, ///< Setting the supplementary groups of the Persona (with a Persona only)
    GroupId         = 3, ///< Setting the real, effective and saved group ids
    UserId          = 4, ///< Setting the real, effective and saved user ids
    Capabilities    = 5, ///< Emptying the effective, permitted, inheritable and ambient capabilities (Linux)
    NoNewPrivileges = 6, ///< Setting no_new_privs, so that executing a program cannot grant privileges (Linux)
    Verification    = 7, ///< Checking the ids and groups taken, that the server identity cannot be taken back, and that
                         ///< no capability is left
    Execution = 8        ///< Executing the shell
};

///
/// @brief Returns a description of a step of the set-up, as reported to users (e.g. "set the user id").
///
/// @param[in] step The step.
/// @return The description.
///
std::string to_string(SetupStep step);

///
/// @brief Describes the failure of the set-up of a child process, before the command could run.
///
struct SetupError
{
    SetupStep step; ///< The step that failed
    int error;      ///< The errno of the failure; 0 when the step failed without a system error (a verification)

    ///
    /// @brief Returns the failure as reported to users, e.g. "could not set the user id: Operation not permitted".
    ///
    /// @return The description of the failure.
    ///
    [[nodiscard]] std::string message() const;
};

///
/// @brief Builds the environment of a command run as a Persona.
///
/// @details The environment is that of the server, as given to the commands while Personas are disabled, with every
///          entry of HOME, USER, LOGNAME and SHELL replaced, in place, by the value taken from the account of the
///          Persona (added at the end when the server has none). SHELL is /bin/sh when the account names no shell.
///          Every other entry is passed unchanged, in its order, a repeated name included.
///
/// @param[in] persona The identity of the Persona.
/// @param[in] server_environment The environment of the server, as `NAME=value` strings ending with nullptr.
/// @return The environment, as `NAME=value` strings.
///
std::vector<std::string> persona_environment(const OsIdentity& persona, const char* const* server_environment);

///
/// @brief Makes the set-up of a child fail at a given step; for unit tests only (D31).
///
/// @details Nothing outside the C++ API can set it: no setting, variable or option reaches it.
///
struct InjectedFault
{
    SetupStep step;      ///< The step at which the set-up fails, before the step is taken
    bool silent = false; ///< Whether the child exits without writing a record, as a child dying silently does
    /// The errno reported by the failure, 0 by default. At SetupStep::Descriptors, a non-zero errno makes the step
    /// taken, its opening of /dev/null failing with it, as a genuine failure does; at the other steps, the step fails
    /// before it is taken, reporting it
    int call_error = 0;
    /// Whether the child stops itself (SIGSTOP) before the step, then takes it once continued, as a stalled child does
    bool stop = false;
};

///
/// @brief Describes a command to run in a child process, and the identity it runs with.
///
/// @details Everything is prepared in the parent: between fork and exec, the child only makes system calls, with no
///          allocation, lock or account lookup.
///
struct ChildPlan
{
    std::string command;                  ///< The command, run by `/bin/sh -c`
    std::vector<std::string> environment; ///< The whole environment of the command, as `NAME=value`
    std::optional<OsIdentity> identity;   ///< The Persona; none runs the command as the server account
    std::optional<InjectedFault> fault;   ///< For unit tests only: the step at which the set-up fails
    /// The bound of the wait for the set-up of the child; beyond it, the outcome is unknown (Spawned::unreadable)
    std::chrono::milliseconds setup_timeout{10000};
    /// For unit tests only, in run_capture(): the first read of the output once at least the given number of bytes
    /// have been read fails with this errno, through the handling of a genuine failure of read()
    struct ReadFault
    {
        std::size_t after = 0;     ///< The bytes read before the failure
        int error         = 0;     ///< The errno of the failure
        bool throws       = false; ///< Whether the capture throws there instead, as a failure to keep the output does
    };
    std::optional<ReadFault> read_fault;
    /// A descriptor, numbered 3 or above, given to the command as its standard output instead of /dev/null; -1 for
    /// /dev/null. It is closed in the child once duplicated; the caller keeps it open across the call, and closes it
    int output = -1;
};

///
/// @brief The outcome of spawn().
///
struct Spawned
{
    pid_t pid = -1;                  ///< The process id of the child, whatever the outcome; never collected by spawn()
    std::optional<SetupError> error; ///< The failure of the set-up, if any: the command did not run
    /// The errno of a failure to read the error pipe, ETIMEDOUT when the set-up did not end within the bound, or 0.
    /// Whether the set-up failed is then unknown, the command may run, and the outcome follows from the wait status of
    /// the child, as for an end of file without a record; the child is never signalled.
    int unreadable = 0;
};

///
/// @brief Spawns a command as planned, without waiting for its termination.
///
/// @details In the child, in this order:
///          - the standard streams are put on /dev/null as for the commands of today: 2, then 1, then 0 are each closed
///            and opened on /dev/null, the descriptor opened being closed again when it is not the one redirected (so
///            that, as today, a caller lacking 0 gives the command 1 and 2 closed, and one lacking 1 gives it 2
///            closed); unlike today, /dev/null failing to open fails the set-up, rather than leaving the command
///            without the stream; every other descriptor is closed, but the error pipe;
///          - with a Persona: its supplementary groups, then its real, effective and saved group ids, then its real,
///            effective and saved user ids are set; without a Persona: the real, effective and saved group ids and
///            user ids of the server account are set (its real ids, so that the command cannot adopt another id held
///            by the server);
///          - on Linux, the effective, permitted, inheritable and ambient capabilities are emptied, and no_new_privs is
///            set;
///          - it is checked, on Linux, that the real, effective and saved user and group ids, and with a Persona its
///            groups, are those planned; with a Persona, that the server identity cannot be taken back; on Linux, that
///            no capability is left;
///          - `/bin/sh -c <command>` is executed with the environment of the plan.
///
///          The working directory, the signal mask and the signal dispositions are those of the caller, as for the
///          commands of today. A failure at any step is reported through a close-on-exec pipe, and the child exits
///          before the command could run, whether or not the report is read. The function returns once the command
///          runs, or the set-up failed, or at the end of ChildPlan::setup_timeout, so that a child stopped or stalled
///          before exec never holds the caller; it never collects the child, whose process id it always returns (D26).
///          An end of file on the pipe without a record only means that no failure of the set-up was reported, and a
///          pipe that cannot be read, or the end of the bound (Spawned::unreadable), that the outcome is unknown: the
///          outcome then follows from the wait status. The child is never signalled: once it runs as a Persona, the
///          server could not.
///
/// @param[in] plan The command and its identity.
/// @return The process id of the child, and the failure of the set-up, if any.
/// @throws std::runtime_error if the pipe or the fork cannot be created; nothing runs then.
///
Spawned spawn(const ChildPlan& plan);

///
/// @brief The outcome of run_capture().
///
struct Captured
{
    std::optional<SetupError> error; ///< The failure of the set-up, if any: the command did not run
    int status = -1;                 ///< The wait status of the child, as given by waitpid(); -1 if not collected
    std::string output;              ///< The standard output of the command, as written; empty after a failure
    int read_error = 0;              ///< The errno of a failure to read the output, which is then incomplete; or 0
    int unreadable = 0;              ///< As Spawned::unreadable: the set-up could not be confirmed; or 0
};

///
/// @brief Runs a command as planned, reads its standard output, and waits for it.
///
/// @details The set-up is that of spawn(), the standard output of the command being a pipe read here
///          (ChildPlan::output of @p plan is ignored); its standard input and standard error are /dev/null, whatever
///          the descriptors of the caller. The output is read until its end, then the child is collected by its
///          process id, as pclose() does; the wait is not bounded, as for pclose(). A failure to read the output is
///          reported (Captured::read_error), the output discarded and the pipe closed, so that the child, writing to
///          it, ends; the child is collected all the same. After a failed set-up, the command never ran, and no output
///          is kept.
///
/// @param[in] plan The command and its identity.
/// @return The output of the command, its wait status, or the failure of the set-up or of the reading.
/// @throws std::runtime_error if a pipe or the fork cannot be created, nothing running then; or if the child cannot
///         be collected. An exception once the child exists (the output cannot be kept, for one) leaves the child
///         collected, the pipe closed first.
///
Captured run_capture(const ChildPlan& plan);

///
/// @brief Splits an output into lines as a loop of fgets() over it would, each line without its line break.
///
/// @details fgets(buffer, size, stream) reads at most size - 1 characters, stopping after a line break: a longer line
///          gives several lines, and a line of exactly size - 1 characters followed by its line break gives it, then an
///          empty line. A last line without a line break is kept. This is how the output of ECF_FETCH and
///          ECF_SCRIPT_CMD is read through popen() while Personas are disabled, with LINE_MAX as the size. As that
///          reader makes a string of each buffer, a line ends at its first NUL character, if any.
///
/// @param[in] output The output.
/// @param[in] size The size given to fgets(); at least 2.
/// @return The lines.
///
std::vector<std::string> lines_as_read_by_fgets(const std::string& output, std::size_t size);

namespace detail {

///
/// @brief Sorts group ids in place, as the child of fork may: without allocation, lock or library call, in n log n.
///
/// @param[in,out] groups The group ids.
/// @param[in] count Their number.
///
void sort_groups(gid_t* groups, std::size_t count) noexcept;

///
/// @brief Tells whether the groups read in the child are those planned, as sets, as the child of fork may: without
///        allocation, lock or library call.
///
/// @param[in,out] observed The groups read; sorted in place.
/// @param[in] count Their number.
/// @param[in] expected The groups planned, sorted.
/// @param[in] expected_count Their number.
/// @return true when both hold the same groups.
///
bool groups_match(gid_t* observed, std::size_t count, const gid_t* expected, std::size_t expected_count) noexcept;

///
/// @brief Returns a bound above every descriptor listed in a directory of descriptors, and the limit on open files.
///
/// @param[in] listing The directory listing the open descriptors (/proc/self/fd on Linux, /dev/fd on macOS).
/// @return The bound, or -1 if the listing cannot be read completely: the descriptors open are then unknown.
///
int descriptor_bound(const char* listing);

///
/// @brief Reads the error pipe of a child until end of file (no failure reported) or a record (the set-up failed).
///
/// @details A partial record, written by a child dying while reporting its failure, is a failure of the execution. A
///          pipe that cannot be read is no failure of the set-up: its errno is returned, the outcome being unknown.
///
/// @param[in] error_fd The read end of the error pipe.
/// @param[out] unreadable Receives the errno of a failure to read the pipe, ETIMEDOUT at the end of the bound, or 0.
/// @param[in] timeout The bound of the wait.
/// @return The failure of the set-up, if any.
///
std::optional<SetupError> await_exec(int error_fd, int& unreadable, std::chrono::milliseconds timeout);

} // namespace detail

} // namespace ecf::os
