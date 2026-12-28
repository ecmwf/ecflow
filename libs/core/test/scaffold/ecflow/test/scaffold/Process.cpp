// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "Process.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <mutex>
#include <optional>
#include <poll.h>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <utility>

#include <sys/resource.h>
#include <sys/wait.h>

#if defined(__linux__)
    #include <sys/syscall.h>
#endif

///
/// @brief The environment of this program, which every child inherits.
///
/// POSIX defines it without requiring a header to declare it; macOS has none that does.
///
extern char** environ;

namespace ecf::test::scaffold {

namespace {

///
/// @brief Reports whether the information of waitid(2) describes the end of a child.
///
/// A child that is traced is also reported when it stops, which is not its end.
///
///
/// @param[in] info The information that waitid(2) provided
/// @return True when the child exited, or was killed by a signal.
///
bool reports_exit(const siginfo_t& info) {
    return info.si_code == CLD_EXITED || info.si_code == CLD_KILLED || info.si_code == CLD_DUMPED;
}

///
/// @brief Blocks until a child has ended, and leaves it unreaped, so that its process id stays reserved.
///
///
/// @param[in] process_id The process id of the child
/// @throws std::system_error if the child cannot be waited for, for example because it was reaped already.
///
void wait_for_exit_without_reaping(int process_id) {
    while (true) {
        siginfo_t info{};
        if (::waitid(P_PID, static_cast<id_t>(process_id), &info, WEXITED | WNOWAIT) == -1) {
            if (errno == EINTR) {
                continue;
            }
            throw std::system_error(errno, std::generic_category(), "waitid(2) failed");
        }
        if (reports_exit(info)) {
            return;
        }
        // The stop of a traced child stays reported, for its tracer, until the child continues
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

///
/// @brief Reads a pipe continuously on a background thread, so that the writing child never blocks on a full pipe.
///
/// A child blocks as soon as it writes more than the pipe holds, which on Linux can be as little as 8 KiB once the
/// user's pipes exceed fs.pipe-user-pages-soft. Reading only after the child has exited would then never end.
///
/// @invariant The thread is the only reader of the pipe; it stops at the end of the stream, or on destruction.
///
class PipeDrain {
public:
    ///
    /// @brief Starts reading a pipe.
    ///
    ///
    /// @param[in] fd The read end of the pipe; it is not owned, and has to stay open while this object exists
    /// @throws std::system_error if the thread cannot be started.
    ///
    explicit PipeDrain(int fd)
        : fd_{fd},
          reader_{[this] { run(); }} {}

    PipeDrain(const PipeDrain&)            = delete;
    PipeDrain& operator=(const PipeDrain&) = delete;

    ///
    /// @brief Stops the thread, even when a writer keeps the pipe open; the data not yet taken is lost.
    ///
    ~PipeDrain() {
        stop_ = true;
        reader_.join();
    }

    ///
    /// @brief Waits until every writer has closed the pipe, and returns the data read.
    ///
    ///
    /// @return The data not yet taken; a second call returns an empty text.
    ///
    std::string take() {
        std::unique_lock<std::mutex> lock(mutex_);
        closed_.wait(lock, [this] { return eof_; });
        return std::exchange(buffer_, {});
    }

private:
    ///
    /// @brief Runs on the thread: reads until the end of the stream, and then wakes the callers of take().
    ///
    /// Never throws, as an exception escaping the thread would terminate the test program.
    ///
    void run() {
        try {
            read_until_end(true);
        }
        catch (...) {
            // An exception escaping the thread would terminate the test program (e.g. std::bad_alloc while storing
            // the output): the output stored so far is kept, and the rest is read and discarded, so that the child
            // still never blocks on the pipe
            try {
                read_until_end(false);
            }
            catch (...) {
            }
        }
        {
            std::scoped_lock lock(mutex_);
            eof_ = true;
        }
        closed_.notify_all();
    }

    ///
    /// @brief Reads the pipe until the end of the stream, an error, or the destruction of this object.
    ///
    ///
    /// @param[in] store Whether the data is kept for take(), or discarded
    /// @throws std::bad_alloc if the data cannot be stored; the data stored before is kept.
    ///
    void read_until_end(bool store) {
        std::array<char, 65536> chunk{};
        while (!stop_) {
            pollfd request{fd_, POLLIN, 0};
            // A bounded poll, so that destruction stops the thread even while a writer keeps the pipe open
            int ready = ::poll(&request, 1, 100);
            if (ready == 0 || (ready < 0 && errno == EINTR)) {
                continue;
            }
            if (ready < 0) {
                break;
            }
            ssize_t count = ::read(fd_, chunk.data(), chunk.size());
            if (count > 0) {
                if (store) {
                    std::scoped_lock lock(mutex_);
                    buffer_.append(chunk.data(), static_cast<std::size_t>(count));
                }
                continue;
            }
            if (count < 0 && (errno == EINTR || errno == EAGAIN)) {
                continue;
            }
            break; // End of the stream, or an error
        }
    }

    int fd_;                         ///< The read end of the pipe, not owned
    std::atomic<bool> stop_{false};  ///< Set on destruction, for the thread to stop
    std::mutex mutex_;               ///< Protects eof_ and buffer_
    std::condition_variable closed_; ///< Notified once eof_ is set
    bool eof_{false};                ///< Whether the thread has finished reading
    std::string buffer_;             ///< The data read and not yet taken
    std::thread reader_;             ///< Declared last, so that it starts once every other member is ready
};

///
/// @brief Owns a file descriptor, and closes it on destruction.
///
///
/// @invariant A descriptor is owned by at most one object; the value -1 stands for none.
///
class Descriptor {
public:
    ///
    /// @brief Creates an object that owns no descriptor.
    ///
    Descriptor() = default;

    ///
    /// @brief Takes the ownership of a descriptor.
    ///
    ///
    /// @param[in] fd The open descriptor, or -1 for none
    ///
    explicit Descriptor(int fd)
        : fd_{fd} {}

    ///
    /// @brief Takes over the descriptor of another object, which then owns none.
    ///
    ///
    /// @param[in,out] rhs The object whose descriptor is taken over
    ///
    Descriptor(Descriptor&& rhs) noexcept
        : fd_{std::exchange(rhs.fd_, -1)} {}

    ///
    /// @brief Exchanges the descriptors of the two objects.
    ///
    /// The descriptor owned before is closed when @p rhs is destroyed: at once, when a temporary object is assigned.
    ///
    ///
    /// @param[in,out] rhs The object whose descriptor is taken over
    /// @return This object.
    ///
    Descriptor& operator=(Descriptor&& rhs) noexcept {
        std::swap(fd_, rhs.fd_);
        return *this;
    }

    ///
    /// @brief Closes the descriptor, if any.
    ///
    ~Descriptor() {
        if (fd_ != -1) {
            ::close(fd_);
        }
    }

    ///
    /// @brief Provides the descriptor, which stays owned by this object.
    ///
    ///
    /// @return The descriptor, or -1 for none.
    ///
    int get() const { return fd_; }

private:
    int fd_{-1}; ///< The owned descriptor, or -1 for none
};

///
/// @brief Reports the failure of the system call just made.
///
/// The errno is read before the exception is built, as that can allocate memory, and thereby change it.
///
///
/// @param[in] what The description of the failure
/// @throws std::system_error always, with the current errno.
///
[[noreturn]] void throw_errno(const char* what) {
    const int error = errno;
    throw std::system_error(error, std::generic_category(), what);
}

///
/// @brief Moves a descriptor to a number that is not one of the standard streams (0 to 2), and closes it on exec.
///
/// The child replaces its standard streams, and would otherwise overwrite a descriptor that it still needs. A new
/// descriptor gets such a number when this program runs with a standard stream closed.
///
///
/// @param[in] fd The open descriptor; it is closed, also on failure
/// @return The new descriptor, numbered 3 or above.
/// @throws std::system_error if no descriptor is available.
///
Descriptor above_standard_streams(int fd) {
    const Descriptor original{fd};
    const int moved = ::fcntl(fd, F_DUPFD_CLOEXEC, 3);
    if (moved == -1) {
        throw_errno("fcntl(2) failed");
    }
    return Descriptor{moved};
}

///
/// @brief Owns the two ends of a pipe.
///
///
/// @invariant Both ends are numbered 3 or above, and are closed on exec.
///
struct Pipe
{
    ///
    /// @brief Creates the pipe.
    ///
    /// Without pipe2(2), a child that another thread starts meanwhile can inherit the ends, unless launch_mutex is
    /// held.
    ///
    ///
    /// @throws std::system_error if the pipe cannot be created, or no descriptor is available.
    ///
    Pipe() {
        std::array<int, 2> ends{};
#if defined(__linux__)
        const int created = ::pipe2(ends.data(), O_CLOEXEC);
#else
        const int created = ::pipe(ends.data());
#endif
        if (created == -1) {
            throw_errno("pipe(2) failed");
        }
        Descriptor pending{ends[1]};
        read  = above_standard_streams(ends[0]);
        write = Descriptor{::fcntl(pending.get(), F_DUPFD_CLOEXEC, 3)};
        if (write.get() == -1) {
            throw_errno("fcntl(2) failed");
        }
    }

    Descriptor read;  ///< The end to read from
    Descriptor write; ///< The end to write to
};

///
/// @brief Opens a file, closed on exec, on a descriptor numbered 3 or above.
///
///
/// @param[in] path The path of the file
/// @param[in] flags The flags of open(2), to which O_CLOEXEC is added; a file created is readable by all, and writable
///            by its owner
/// @return The descriptor.
/// @throws std::system_error if the file cannot be opened, with its path in the message, or no descriptor is available.
///
Descriptor open_file(const std::string& path, int flags) {
    const int fd = ::open(path.c_str(), flags | O_CLOEXEC, 0644);
    if (fd == -1) {
        const int error = errno;
        throw std::system_error(error, std::generic_category(), "open(2) failed for " + path);
    }
    return above_standard_streams(fd);
}

///
/// @brief Provides a bound for the descriptors of this program, for when the open ones cannot be listed.
///
/// It is the hard limit, because descriptors above the soft limit stay open when that one is lowered.
///
///
/// @return The hard limit on the number of descriptors, but at most 2^20, which is also given when the limit is
///         unknown.
///
int descriptor_limit() {
    constexpr rlim_t largest = 1 << 20;
    rlimit limit{};
    if (::getrlimit(RLIMIT_NOFILE, &limit) == -1) {
        return static_cast<int>(largest);
    }
    return static_cast<int>(std::min(limit.rlim_max, largest));
}

///
/// @brief Provides the highest descriptor that the child closes one by one.
///
///
/// @return The highest descriptor open now, plus 1024 for those that other threads open before the child is started; or
///         descriptor_limit(), when the open descriptors cannot be listed.
///
int descriptor_bound() {
    DIR* directory = ::opendir("/dev/fd");
#if defined(__linux__)
    if (directory == nullptr) {
        directory = ::opendir("/proc/self/fd"); // The former is a link to it, which a container can lack
    }
#endif
    if (directory == nullptr) {
        return descriptor_limit();
    }
    int highest = 0;
    errno       = 0;
    while (const dirent* entry = ::readdir(directory)) {
        highest = std::max(highest, std::atoi(entry->d_name));
        errno   = 0;
    }
    const bool complete = errno == 0;
    ::closedir(directory);
    return complete ? highest + 1024 : descriptor_limit();
}

///
/// @brief Holds everything the child needs, prepared before fork(2).
///
/// Afterwards, the child may only make async-signal-safe calls, because another thread of the test program can hold a
/// lock (e.g. that of the memory allocator) at the time of the fork.
///
///
/// @invariant Every descriptor is numbered 3 or above. The pointers refer to data of the caller of fork(2).
///
struct ChildSetup
{
    const char* executable; ///< Path of the program to run
    char* const* argv;      ///< Arguments, starting with the name of the program and ending with a null pointer
    const char* cwd;        ///< Working directory, entered before the program is run
    int input;              ///< Becomes the standard input
    int output;             ///< Becomes the standard output
    int error;              ///< Becomes the standard error; it can be the same as output
    int failure;            ///< Write end of the pipe on which the errno of a failed step is reported
    int bound;              ///< Highest descriptor to close, where a range of descriptors cannot be closed at once
};

///
/// @brief Closes every descriptor from the given one; the failures are ignored.
///
/// Makes only async-signal-safe calls, as it runs in the child between fork(2) and execve(2).
///
///
/// @param[in] first The lowest descriptor to close
/// @param[in] bound The highest one to close, used only where the system cannot close all of them at once (macOS, and
///            Linux before 5.9)
///
void close_from(int first, int bound) {
#if defined(__linux__) && defined(__NR_close_range)
    if (::syscall(__NR_close_range, static_cast<unsigned>(first), ~0U, 0U) == 0) {
        return;
    }
#endif
    for (int fd = first; fd <= bound; ++fd) {
        ::close(fd);
    }
}

///
/// @brief Turns the child, just forked, into the program to run.
///
/// Connects the standard streams, closes every other descriptor, enters the working directory, and runs the executable.
/// When a step fails, its errno is written to the failure pipe, and the child exits with status 127. When every step
/// succeeds, that pipe is closed by execve(2), without any data.
///
/// Every descriptor of the setup is numbered 3 or above, thus none is overwritten before it is used. The descriptors
/// are closed before the change of directory, as that can block (e.g. on an unresponsive network file system), and the
/// child would meanwhile keep open what another thread of the test program had open at the time of the fork.
///
///
/// @param[in] setup What the child needs; only async-signal-safe calls are made
///
[[noreturn]] void run_child(const ChildSetup& setup) {
    int failure = setup.failure;
    if (::dup2(setup.input, STDIN_FILENO) != -1 && ::dup2(setup.output, STDOUT_FILENO) != -1 &&
        ::dup2(setup.error, STDERR_FILENO) != -1 && (failure == 3 || ::dup2(failure, 3) != -1) &&
        ::fcntl(3, F_SETFD, FD_CLOEXEC) != -1) {
        failure = 3;
        close_from(4, setup.bound);
        if (::chdir(setup.cwd) != -1) {
            ::execve(setup.executable, setup.argv, environ);
        }
    }
    const int error = errno;
    while (::write(failure, &error, sizeof(error)) == -1 && errno == EINTR) {}
    ::_exit(127);
}

///
/// @brief Owns a started child until it is reaped: a child not reaped before is killed and reaped on destruction.
///
/// @invariant The child is reaped at most once.
///
class OwnedChild {
public:
    ///
    /// @brief Takes the ownership of a child.
    ///
    ///
    /// @param[in] process_id The process id of a child of this program, not yet reaped
    ///
    explicit OwnedChild(pid_t process_id)
        : process_id_{process_id} {}

    ///
    /// @brief Takes over the child of another object, which then owns none.
    ///
    ///
    /// @param[in,out] rhs The object whose child is taken over
    ///
    OwnedChild(OwnedChild&& rhs) noexcept
        : process_id_{std::exchange(rhs.process_id_, -1)} {}
    OwnedChild& operator=(OwnedChild&&) = delete;

    ///
    /// @brief Kills the child, if it still runs, and reaps it; does nothing when no child is owned.
    ///
    ~OwnedChild() {
        if (process_id_ == -1) {
            return;
        }
        // Signalled only when it is still a child of this program: once reaped elsewhere, its process id is free
        int status = 0;
        pid_t ret  = 0;
        do {
            ret = ::waitpid(process_id_, &status, WNOHANG);
        } while (ret == -1 && errno == EINTR);
        if (ret == 0 || (ret == process_id_ && WIFSTOPPED(status))) {
            ::kill(process_id_, SIGKILL);
            reap();
        }
    }

    ///
    /// @brief Provides the process id of the child.
    ///
    ///
    /// @return The process id, or -1 once the child is reaped or taken over by another object.
    ///
    pid_t process_id() const { return process_id_; }

    ///
    /// @brief Waits for the end of the child, and reaps it.
    ///
    ///
    /// @return The raw status of waitpid(2); none if the child cannot be waited for, with the reason in errno.
    ///
    std::optional<int> reap() noexcept {
        int status = 0;
        pid_t ret  = 0;
        do {
            ret = ::waitpid(process_id_, &status, 0);
            // The stop of a child traced by this program is reported as well, and is not its end
        } while ((ret == -1 && errno == EINTR) || (ret != -1 && WIFSTOPPED(status)));
        if (ret == -1) {
            return std::nullopt;
        }
        process_id_ = -1;
        return status;
    }

private:
    pid_t process_id_; ///< The process id of the child, or -1 for none
};

///
/// @brief Serialises the launches, from the creation of the pipes of a child until this program has closed the ends
///        that the child writes to.
///
/// A child started by another thread in between would inherit those ends, and the output of the first child would then
/// not end before that other child does.
///
std::mutex launch_mutex;

///
/// @brief Starts a child, and returns once it runs the executable.
///
///
/// @param[in] executable The path of the program to run; a relative one is resolved in @p cwd
/// @param[in] args The command-line arguments, without the name of the program
/// @param[in] cwd The working directory of the child
/// @param[in] output The descriptor receiving the standard output; this program closes it once the child exists
/// @param[in] error The descriptor receiving the standard error, closed likewise; without one, @p output receives both
/// @param[in,out] launch The lock of launch_mutex, held by the caller. It is released as soon as the child exists, so
///                that a child that is slow to start (e.g. in a working directory on a slow file system) does not delay
///                the others; it stays held when the launch fails before
/// @return The child, running the executable.
/// @throws std::system_error if the child cannot be created, or cannot run the executable, for the reason given by its
///         errno; no child is left behind.
///
OwnedChild start(const std::string& executable,
                 const std::vector<std::string>& args,
                 const std::string& cwd,
                 Descriptor output,
                 Descriptor error,
                 std::unique_lock<std::mutex>& launch) {
    std::vector<char*> argv{const_cast<char*>(executable.c_str())};
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    const auto input = open_file("/dev/null", O_RDONLY);
    Pipe failure;

    const ChildSetup setup{executable.c_str(),
                           argv.data(),
                           cwd.c_str(),
                           input.get(),
                           output.get(),
                           error.get() == -1 ? output.get() : error.get(),
                           failure.write.get(),
                           descriptor_bound()};

    const pid_t process_id = ::fork();
    if (process_id == -1) {
        throw_errno("fork(2) failed");
    }
    if (process_id == 0) {
        run_child(setup);
    }
    OwnedChild child{process_id};

    output        = Descriptor{};
    error         = Descriptor{};
    failure.write = Descriptor{};
    launch.unlock();

    // The pipe closes without any data once the executable runs
    int child_error = 0;
    ssize_t count   = 0;
    do {
        count = ::read(failure.read.get(), &child_error, sizeof(child_error));
    } while (count == -1 && errno == EINTR);
    if (count != 0) {
        const int reason = count == -1 ? errno : child_error;
        throw std::system_error(reason, std::generic_category(), "Unable to launch " + executable + " in " + cwd);
    }
    return child;
}

} // namespace

///
/// @brief Holds the identity, the captured output and the cached exit status of a child.
///
/// @invariant exit_status is set exactly once, under status_mutex; wait_mutex serialises the native waits.
///
struct Process::Impl
{
    ///
    /// @brief Launches the child, and starts reading its output unless a file receives it.
    ///
    ///
    /// @param[in] executable The path of the program to run; a relative one is resolved in @p cwd
    /// @param[in] args The command-line arguments, without the name of the program
    /// @param[in] cwd The working directory of the child
    /// @param[in] output The file receiving both the standard output and error, created or truncated; without one, the
    ///            two are read in the background, and kept separately
    /// @throws std::system_error if the file cannot be opened, or the child cannot be launched.
    ///
    Impl(const std::string& executable,
         const std::vector<std::string>& args,
         const fs::path& cwd,
         const std::optional<fs::path>& output) {
        // A single file description serves both outputs, so that they share one offset and never overwrite each other
        auto file = output ? open_file(output->string(), O_WRONLY | O_CREAT | O_TRUNC) : Descriptor{};

        std::unique_lock<std::mutex> launch(launch_mutex);
        if (output) {
            child_.emplace(start(executable, args, cwd.string(), std::move(file), Descriptor{}, launch));
        }
        else {
            Pipe out;
            Pipe err;
            child_.emplace(start(executable, args, cwd.string(), std::move(out.write), std::move(err.write), launch));
            out_ = std::move(out.read);
            err_ = std::move(err.read);
            out_drain_.emplace(out_.get());
            err_drain_.emplace(err_.get());
        }
        process_id = child_->process_id();
    }

    ///
    /// @brief Waits for the end of the child, and reaps it.
    ///
    /// Call it with status_mutex held, and only while exit_status is empty.
    ///
    ///
    /// @return The exit status, or the number of the signal that killed the child.
    /// @throws std::system_error if the child cannot be waited for.
    ///
    int wait_native() {
        const auto status = child_->reap();
        if (!status) {
            throw_errno("waitpid(2) failed");
        }
        return WIFSIGNALED(*status) ? WTERMSIG(*status) : WEXITSTATUS(*status);
    }

    ///
    /// @brief Waits until the child closes its standard output, and returns it.
    ///
    ///
    /// @return The output not yet returned; empty when a file receives it.
    ///
    std::string read_stdout() { return out_drain_ ? out_drain_->take() : std::string{}; }

    ///
    /// @brief Waits until the child closes its standard error, and returns it.
    ///
    ///
    /// @return The output not yet returned; empty when a file receives it.
    ///
    std::string read_stderr() { return err_drain_ ? err_drain_->take() : std::string{}; }

    int process_id{0};     ///< The process id of the child, kept after the child is reaped
    std::mutex wait_mutex; ///< Held during a wait, so that a single thread waits for the child

    ///
    /// @brief Protects exit_status, and the use of the process id.
    ///
    /// The child is reaped only with this lock held. While it is held and exit_status is empty, the process id thus
    /// still belongs to the child, and can be signalled or queried.
    ///
    std::mutex status_mutex;
    std::optional<int> exit_status; ///< The result of wait_native(); empty until the child is reaped

private:
    std::optional<OwnedChild> child_; ///< The child; always set once the object is constructed
    Descriptor out_;                  ///< Read end of the pipe of the standard output; none when a file receives it
    Descriptor err_;                  ///< Read end of the pipe of the standard error; none when a file receives it

    std::optional<PipeDrain> out_drain_; ///< Reads out_; declared after it, to stop before the pipe closes
    std::optional<PipeDrain> err_drain_; ///< Reads err_; declared after it, to stop before the pipe closes
};

Process::Process()
    : impl_{nullptr} {
}

Process::Process(Process&& rhs)
    : impl_{std::move(rhs.impl_)} {
    rhs.impl_ = nullptr;
}

Process::Process(const fs::path& executable, std::vector<std::string> args, fs::path cwd)
    : impl_{std::make_unique<Impl>(executable.c_str(), args, cwd, std::nullopt)} {
}

Process::Process(const fs::path& executable, std::vector<std::string> args, fs::path cwd, const fs::path& output)
    : impl_{std::make_unique<Impl>(executable.c_str(), args, cwd, output)} {
}

Process& Process::operator=(Process&& rhs) {
    if (this != &rhs) {
        impl_     = std::move(rhs.impl_);
        rhs.impl_ = nullptr;
    }
    return *this;
}

Process::~Process() = default;

int Process::pid() const {
    if (!impl_) {
        throw std::logic_error("Process::pid() requires an owned child process");
    }
    return impl_->process_id;
}

int Process::wait() {
    if (!impl_) {
        throw std::logic_error("Process::wait() requires an owned child process");
    }
    std::lock_guard<std::mutex> waiter(impl_->wait_mutex);
    {
        std::lock_guard<std::mutex> status(impl_->status_mutex);
        if (impl_->exit_status) {
            return *impl_->exit_status;
        }
    }

    wait_for_exit_without_reaping(impl_->process_id);

    // Reap and record under the status lock: terminate() signals under the same lock, and therefore only ever
    // signals a child that is still running or not yet reaped, whose process id cannot have been reused
    std::lock_guard<std::mutex> status(impl_->status_mutex);
    impl_->exit_status = impl_->wait_native();
    return *impl_->exit_status;
}

int Process::terminate() noexcept {
    if (!impl_) {
        return 0;
    }
    try {
        {
            std::lock_guard<std::mutex> status(impl_->status_mutex);
            if (impl_->exit_status) {
                return 0;
            }
            // Signal only: the single waiter below (or an existing asynchronous waiter) owns reaping.
            if (::kill(impl_->process_id, SIGKILL) != 0 && errno != ESRCH) {
                return 1;
            }
        }
        wait();
        return 0;
    }
    catch (...) {
        return 1;
    }
}

bool Process::is_running() const {
    if (!impl_) {
        return false;
    }
    std::lock_guard<std::mutex> status(impl_->status_mutex);
    return !impl_->exit_status;
}

bool Process::has_exited() const {
    if (!impl_) {
        return true;
    }
    // Query under the status lock: the child is only ever reaped under the same lock, so its process id cannot have
    // been reused by another process while it is queried
    std::lock_guard<std::mutex> status(impl_->status_mutex);
    if (impl_->exit_status) {
        return true;
    }
    siginfo_t info{};
    int ret = 0;
    do {
        ret = ::waitid(P_PID, static_cast<id_t>(impl_->process_id), &info, WEXITED | WNOHANG | WNOWAIT);
    } while (ret == -1 && errno == EINTR);
    if (ret == -1) {
        throw std::system_error(errno, std::generic_category(), "waitid(2) failed");
    }
    // With WNOHANG, a child that has not changed state leaves the information zeroed; a traced child can also report a
    // trap, which is not an exit
    if (info.si_pid == 0) {
        return false;
    }
    return reports_exit(info);
}

std::string Process::read_stdout() const {
    return impl_->read_stdout();
}

std::string Process::read_stderr() const {
    return impl_->read_stderr();
}

} // namespace ecf::test::scaffold
