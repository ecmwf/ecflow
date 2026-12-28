// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace ecf::test::scaffold {

///
/// @brief Launches a child process for a test, and owns its exit status and captured output.
///
/// The object owns at most one child. Ownership moves with the object; a default-constructed or moved-from object
/// owns none.
///
/// @invariant The child is reaped at most once; its exit status is cached and returned by every later wait().
///
class Process {
public:
    ///
    /// @brief Creates an object that owns no child.
    ///
    Process();

    ///
    /// @brief Launches the given executable as an owned child, capturing its standard output and error.
    ///
    /// The output is read while the child runs and this object exists, so that the child never blocks on a full pipe,
    /// and is held in memory until read_stdout() and read_stderr() return it.
    ///
    /// The child inherits the environment, but no open file: it reads an empty standard input. It is started in the
    /// given working directory, which also resolves a relative path of the executable.
    ///
    /// @note Where the system cannot close a range of descriptors (macOS, and Linux before 5.9), a descriptor that
    /// other code opens without close-on-exec during the launch can stay open in the child. When the open descriptors
    /// cannot be listed either, so can one above the limit of the program.
    ///
    /// @param[in] executable Path of the program to run
    /// @param[in] args Command-line arguments, without the program name
    /// @param[in] cwd Working directory of the child
    /// @throws std::exception if the child cannot be launched.
    ///
    Process(const fs::path& executable, std::vector<std::string> args, fs::path cwd = fs::current_path());

    ///
    /// @brief Launches the given executable as an owned child, writing its standard output and error to a file.
    ///
    /// Use it for a long-lived child whose output is kept for diagnosis, rather than held in memory until the child
    /// exits.
    ///
    /// The child inherits the environment, but no open file: it reads an empty standard input. It is started in the
    /// given working directory, which also resolves a relative path of the executable.
    ///
    /// @note Where the system cannot close a range of descriptors (macOS, and Linux before 5.9), a descriptor that
    /// other code opens without close-on-exec during the launch can stay open in the child. When the open descriptors
    /// cannot be listed either, so can one above the limit of the program.
    ///
    /// @param[in] executable Path of the program to run
    /// @param[in] args Command-line arguments, without the program name
    /// @param[in] cwd Working directory of the child
    /// @param[in] output File receiving both the standard output and error, created or truncated at launch
    /// @throws std::exception if the output file cannot be opened, or the child cannot be launched.
    ///
    Process(const fs::path& executable, std::vector<std::string> args, fs::path cwd, const fs::path& output);

    Process(const Process& rhs)            = delete;
    Process& operator=(const Process& rhs) = delete;

    ///
    /// @brief Takes over the child owned by another object, which then owns none.
    ///
    /// @param[in,out] rhs Object whose child is taken over
    ///
    Process(Process&& rhs);

    ///
    /// @brief Takes over the child owned by another object, which then owns none.
    ///
    /// A child previously owned by this object is killed, if it still runs, and reaped.
    ///
    /// @param[in,out] rhs Object whose child is taken over
    /// @return This object.
    ///
    Process& operator=(Process&& rhs);

    ///
    /// @brief Returns the process id of the owned child.
    ///
    /// @return The process id, which stays reserved until the child is reaped.
    /// @throws std::logic_error if no child is owned (default-constructed or moved-from object).
    ///
    int pid() const;

    ///
    /// @brief Reaps the child once and returns its cached exit status on subsequent calls.
    ///
    /// Concurrent wait and termination requests share a single native waiter.
    ///
    /// @return The child's exit status.
    /// @throws std::logic_error if no child is owned (default-constructed or moved-from object).
    /// @throws std::exception if the native wait fails.
    ///
    int wait();

    ///
    /// @brief Terminates and reaps the owned child without throwing or reaping it twice.
    ///
    /// An already reaped child is left untouched. Concurrent wait requests receive the same exit status.
    ///
    /// @return Zero on success, or one if signalling or waiting fails.
    ///
    int terminate() noexcept;

    ///
    /// @brief Reports whether a child is owned and has not yet been reaped.
    ///
    /// @return False for a default-constructed or moved-from object, and once the child has been waited for.
    ///
    bool is_running() const;

    ///
    /// @brief Reports, without waiting for the child and without reaping it, whether the owned child has terminated.
    ///
    /// Unlike is_running(), which stays true until the child is reaped, this reports the exit as soon as it
    /// happens; the child is left unreaped, so that wait() still returns its exit status. The query only waits for the
    /// locked step of a concurrent call on the state of the child: the signal of terminate(), the recording of the exit
    /// status by wait(), or the query of is_running() or of another has_exited().
    ///
    /// @return True once the child has terminated, whether reaped or not, and for an object without a child.
    /// @throws std::system_error if the native query fails.
    ///
    bool has_exited() const;

    ///
    /// @brief Reads the standard output of the owned child until the child closes it.
    ///
    /// Requires an owned child; call it after wait() or terminate(), since it blocks while the child runs.
    ///
    /// @return The output not yet read; empty when the output is written to a file.
    ///
    std::string read_stdout() const;

    ///
    /// @brief Reads the standard error of the owned child until the child closes it.
    ///
    /// Requires an owned child; call it after wait() or terminate(), since it blocks while the child runs.
    ///
    /// @return The output not yet read; empty when the output is written to a file.
    ///
    std::string read_stderr() const;

    ///
    /// @brief Kills the owned child, if it still runs, and reaps it; its captured output not yet read is lost.
    ///
    ~Process();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ecf::test::scaffold
