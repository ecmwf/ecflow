// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/os/Spawn.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <set>
#include <stdexcept>
#include <unistd.h>

#include <sys/wait.h>

#if defined(__linux__)
    #include <linux/capability.h>
    #include <sys/prctl.h>
    #include <sys/syscall.h>
#endif

namespace ecf::os {

namespace detail {

void sort_groups(gid_t* groups, std::size_t count) noexcept {
    // A heapsort, with no library call, so that the child of fork may use it: n log n at worst, in place
    auto sift_down = [groups](std::size_t root, std::size_t end) noexcept {
        while (2 * root + 1 < end) {
            std::size_t child = 2 * root + 1;
            if (child + 1 < end && groups[child] < groups[child + 1]) {
                ++child;
            }
            if (!(groups[root] < groups[child])) {
                return;
            }
            const gid_t swapped = groups[root];
            groups[root]        = groups[child];
            groups[child]       = swapped;
            root                = child;
        }
    };
    for (std::size_t start = count / 2; start-- > 0;) {
        sift_down(start, count);
    }
    for (std::size_t end = count; end-- > 1;) {
        const gid_t largest = groups[0];
        groups[0]           = groups[end];
        groups[end]         = largest;
        sift_down(0, end);
    }
}

bool groups_match(gid_t* observed, std::size_t count, const gid_t* expected, std::size_t expected_count) noexcept {
    if (count != expected_count) {
        return false;
    }
    // Compared as sets: sorted in place (the kernel sorts them already, by kernel gid, which a user namespace may map
    // out of order)
    sort_groups(observed, count);
    for (std::size_t i = 0; i < count; ++i) {
        if (observed[i] != expected[i]) {
            return false;
        }
    }
    return true;
}

} // namespace detail

std::string to_string(SetupStep step) {
    switch (step) {
        case SetupStep::Descriptors:
            return "arrange the descriptors";
        case SetupStep::Groups:
            return "set the groups";
        case SetupStep::GroupId:
            return "set the group id";
        case SetupStep::UserId:
            return "set the user id";
        case SetupStep::Capabilities:
            return "drop the capabilities";
        case SetupStep::NoNewPrivileges:
            return "forbid the gain of privileges";
        case SetupStep::Verification:
            return "verify the change of identity";
        case SetupStep::Execution:
            return "execute the shell";
    }
    return "set up the process";
}

std::string SetupError::message() const {
    std::string text = "could not " + to_string(step);
    if (error != 0) {
        text += ": ";
        text += std::strerror(error);
    }
    return text;
}

std::vector<std::string> persona_environment(const OsIdentity& persona, const char* const* server_environment) {
    const std::array<std::pair<std::string, std::string>, 4> replaced{
        {{"HOME", persona.home},
         {"USER", persona.user},
         {"LOGNAME", persona.user},
         {"SHELL", persona.shell.empty() ? std::string("/bin/sh") : persona.shell}}};

    std::vector<std::string> environment;
    std::set<std::string> present;
    for (const char* const* entry = server_environment; entry && *entry; ++entry) {
        const std::string variable = *entry;
        const std::string name     = variable.substr(0, variable.find('='));
        bool found                 = false;
        for (const auto& [replaced_name, value] : replaced) {
            if (name == replaced_name) {
                environment.push_back(name + "=" + value); // every entry of the name, so that any lookup finds it
                present.insert(name);
                found = true;
            }
        }
        if (!found) {
            environment.push_back(variable); // unchanged, a repeated name included
        }
    }
    for (const auto& [name, value] : replaced) {
        if (present.count(name) == 0) {
            environment.push_back(name + "=" + value);
        }
    }
    return environment;
}

namespace {

// The record written to the error pipe by a child whose set-up failed
struct ErrorRecord
{
    int step;
    int error;
};

// A pipe whose ends are numbered 3 or above and are closed on exec
struct Pipe
{
    Pipe() {
        std::array<int, 2> ends{};
#if defined(__linux__)
        // Close-on-exec from its creation, so that no other child of the process can inherit an end
        const int created = ::pipe2(ends.data(), O_CLOEXEC);
#else
        const int created = ::pipe(ends.data());
#endif
        if (created != 0) {
            throw std::runtime_error(std::string("could not create a pipe: ") + std::strerror(errno));
        }
        for (std::size_t i = 0; i < 2; ++i) {
            // Numbered 3 or above, so that arranging the standard streams in the child never overwrites them
            fd.at(i)  = ::fcntl(ends.at(i), F_DUPFD_CLOEXEC, 3);
            int saved = errno;
            ::close(ends.at(i));
            if (fd.at(i) < 0) {
                for (std::size_t j = i + 1; j < 2; ++j) {
                    ::close(ends.at(j));
                }
                close();
                throw std::runtime_error(std::string("could not create a pipe: ") + std::strerror(saved));
            }
        }
    }
    ~Pipe() { close(); }
    Pipe(const Pipe&)            = delete;
    Pipe& operator=(const Pipe&) = delete;

    void close_write() { close_end(1); }
    void close() {
        close_end(0);
        close_end(1);
    }
    void close_end(std::size_t i) {
        if (fd.at(i) >= 0) {
            ::close(fd.at(i));
            fd.at(i) = -1;
        }
    }

    std::array<int, 2> fd{-1, -1};
};

// Everything the child needs, prepared in the parent
struct Prepared
{
    explicit Prepared(const ChildPlan& plan)
        : command(plan.command),
          environment(plan.environment),
          persona(plan.identity.has_value()),
          output(plan.output),
          fault(plan.fault),
          server_uid(::getuid()),
          server_gid(::getgid()) {
        argv = {const_cast<char*>("sh"), const_cast<char*>("-c"), command.data(), nullptr}; // as execl() today
        for (auto& variable : environment) {
            envp.push_back(variable.data());
        }
        envp.push_back(nullptr);
        if (persona) {
            uid    = plan.identity->uid;
            gid    = plan.identity->gid;
            groups = plan.identity->groups;
        }
        else {
            // The real ids of the server account, set as real, effective and saved ids
            uid = server_uid;
            gid = server_gid;
        }
#if defined(__linux__)
        // Listed even where close_range exists, so that the closing still has its fallback if the call fails
        open_max = detail::descriptor_bound("/proc/self/fd");
#else
        open_max = detail::descriptor_bound("/dev/fd");
#endif
        // For the verification: the kernel keeps the groups sorted, whatever the order given to setgroups
        expected_groups = groups;
        std::sort(expected_groups.begin(), expected_groups.end());
        observed_groups.resize(groups.size() + 1); // one more, to detect an extra group
    }

    std::string command;
    std::vector<std::string> environment;
    std::vector<char*> argv;
    std::vector<char*> envp;
    bool persona;
    int output; // the standard output of the command, or -1 for /dev/null
    std::optional<InjectedFault> fault;
    uid_t server_uid;
    gid_t server_gid;
    uid_t uid = 0;
    gid_t gid = 0;
    std::vector<gid_t> groups;
    std::vector<gid_t> expected_groups;         // the groups of the plan, sorted
    mutable std::vector<gid_t> observed_groups; // filled by the verification in the child, allocated here
    int open_max = -1;                          // above every open descriptor; -1 when they are unknown
};

// System calls of the child. On Linux, raw system calls: the libc wrappers of the identity calls synchronise all
// the threads of the process (setxid), which is not possible after fork. Where the kernel keeps the 16-bit calls of
// old ABIs under the plain names (i386, 32-bit ARM), the full-width calls carry the suffix 32, as libc uses them.

#if defined(__linux__)
    #if defined(SYS_setresuid32)
constexpr long sys_nr_setresuid = SYS_setresuid32;
constexpr long sys_nr_setresgid = SYS_setresgid32;
constexpr long sys_nr_setgroups = SYS_setgroups32;
constexpr long sys_nr_getresuid = SYS_getresuid32;
constexpr long sys_nr_getresgid = SYS_getresgid32;
constexpr long sys_nr_getgroups = SYS_getgroups32;
    #else
constexpr long sys_nr_setresuid = SYS_setresuid;
constexpr long sys_nr_setresgid = SYS_setresgid;
constexpr long sys_nr_setgroups = SYS_setgroups;
constexpr long sys_nr_getresuid = SYS_getresuid;
constexpr long sys_nr_getresgid = SYS_getresgid;
constexpr long sys_nr_getgroups = SYS_getgroups;
    #endif
#endif

int sys_setgroups(std::size_t count, const gid_t* groups) {
#if defined(__linux__)
    return static_cast<int>(::syscall(sys_nr_setgroups, count, groups));
#else
    return ::setgroups(static_cast<int>(count), groups);
#endif
}

int sys_setgid(gid_t gid) {
#if defined(__linux__)
    return static_cast<int>(::syscall(sys_nr_setresgid, gid, gid, gid));
#else
    return ::setgid(gid);
#endif
}

int sys_setuid(uid_t uid) {
#if defined(__linux__)
    return static_cast<int>(::syscall(sys_nr_setresuid, uid, uid, uid));
#else
    return ::setuid(uid);
#endif
}

[[noreturn]] void fail(int error_fd, SetupStep step, int error) {
    ErrorRecord record{static_cast<int>(step), error};
    ssize_t written;
    do {
        written = ::write(error_fd, &record, sizeof(record));
    } while (written < 0 && errno == EINTR);
    ::_exit(127);
}

// The fault seam (D31): fails before the step, or exits without a record
void enter(const Prepared& prepared, int error_fd, SetupStep step) {
    if (prepared.fault && prepared.fault->step == step && prepared.fault->stop) {
        ::raise(SIGSTOP); // stalls before the step, as a stopped child does; the step is then taken
        return;
    }
    if (prepared.fault && prepared.fault->step == step) {
        if (step == SetupStep::Descriptors && prepared.fault->call_error != 0) {
            return; // the opening of /dev/null fails, within the step
        }
        if (prepared.fault->silent) {
            ::_exit(127);
        }
        fail(error_fd, step, prepared.fault->call_error);
    }
}

// Closes every descriptor from first; false when this cannot be done (the descriptors open are unknown)
bool close_from(int first, int open_max) {
#if defined(__linux__) && defined(__NR_close_range)
    if (::syscall(__NR_close_range, static_cast<unsigned int>(first), ~0U, 0U) == 0) {
        return true;
    }
#endif
    if (open_max < 0) {
        return false;
    }
    for (int fd = first; fd < open_max; ++fd) {
        // EBADF: not open; EINTR: closed on Linux, unspecified elsewhere, where it is retried; anything else leaves
        // the descriptor open, and the set-up fails
        int closed;
        while ((closed = ::close(fd)) != 0 && errno == EINTR) {
#if defined(__linux__)
            closed = 0;
            break;
#endif
        }
        if (closed != 0 && errno != EBADF) {
            return false;
        }
    }
    return true;
}

// The child: makes only system calls on data prepared before fork, and never returns
[[noreturn]] void child(const Prepared& prepared, int error_fd) {
    // Standard streams: exactly as for the commands of today (System::sys): 2, then 1, then 0 closed and opened on
    // /dev/null, the descriptor opened closed again when it is not the one redirected, so that a caller lacking 0 or 1
    // gives the same result as today; the error pipe, numbered 3 or above, is never returned by these opens. Unlike
    // today, a failure to open /dev/null fails the set-up, rather than leaving the command without the stream
    enter(prepared, error_fd, SetupStep::Descriptors);
    const bool failing_open =
        prepared.fault && prepared.fault->step == SetupStep::Descriptors && prepared.fault->call_error != 0;
    for (const auto& [fd, flags] : {std::pair{2, O_WRONLY}, std::pair{1, O_WRONLY}, std::pair{0, O_RDONLY}}) {
        ::close(fd);
        int opened = -1;
        if (failing_open) {
            errno = prepared.fault->call_error; // the fault seam (D31): a genuine failure of the call
        }
        else {
            opened = ::open("/dev/null", flags);
        }
        if (opened < 0) {
            fail(error_fd, SetupStep::Descriptors, errno);
        }
        if (opened != fd) {
            ::close(opened);
        }
    }
    // With an output given by the caller (numbered 3 or above, so that the opens above never overwrote it): standard
    // input and standard error put on /dev/null explicitly, as the loop above leaves 2 closed for a caller lacking 0 or
    // 1, then the output on 1
    if (prepared.output >= 0) {
        const int null = ::open("/dev/null", O_RDWR);
        if (null < 0) {
            fail(error_fd, SetupStep::Descriptors, errno);
        }
        if ((null != 0 && ::dup2(null, 0) < 0) || (null != 2 && ::dup2(null, 2) < 0) ||
            ::dup2(prepared.output, 1) < 0) {
            fail(error_fd, SetupStep::Descriptors, errno);
        }
        if (null > 2) {
            ::close(null);
        }
    }
    // The error pipe moved to 3; nothing else kept
    if (error_fd != 3) {
        if (::dup2(error_fd, 3) < 0 || ::fcntl(3, F_SETFD, FD_CLOEXEC) < 0) {
            fail(error_fd, SetupStep::Descriptors, errno);
        }
        error_fd = 3;
    }
    if (!close_from(4, prepared.open_max)) {
        fail(error_fd, SetupStep::Descriptors, 0); // a descriptor of the server could remain: nothing runs
    }

    if (prepared.persona) {
        enter(prepared, error_fd, SetupStep::Groups);
        if (sys_setgroups(prepared.groups.size(), prepared.groups.data()) != 0) {
            fail(error_fd, SetupStep::Groups, errno);
        }
    }
    enter(prepared, error_fd, SetupStep::GroupId);
    if (sys_setgid(prepared.gid) != 0) {
        fail(error_fd, SetupStep::GroupId, errno);
    }
    enter(prepared, error_fd, SetupStep::UserId);
    if (sys_setuid(prepared.uid) != 0) {
        fail(error_fd, SetupStep::UserId, errno);
    }

    enter(prepared, error_fd, SetupStep::Capabilities);
#if defined(__linux__)
    // Every capability, in every set; ambient ones would otherwise survive the exec
    if (::syscall(SYS_prctl,
                  static_cast<unsigned long>(PR_CAP_AMBIENT),
                  static_cast<unsigned long>(PR_CAP_AMBIENT_CLEAR_ALL),
                  0UL,
                  0UL,
                  0UL) != 0) {
        fail(error_fd, SetupStep::Capabilities, errno);
    }
    __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
    std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> none{};
    if (::syscall(SYS_capset, &header, none.data()) != 0) {
        fail(error_fd, SetupStep::Capabilities, errno);
    }
#endif
    enter(prepared, error_fd, SetupStep::NoNewPrivileges);
#if defined(__linux__)
    if (::syscall(SYS_prctl, static_cast<unsigned long>(PR_SET_NO_NEW_PRIVS), 1UL, 0UL, 0UL, 0UL) != 0) {
        fail(error_fd, SetupStep::NoNewPrivileges, errno);
    }
#endif

    // The change must be exact and irreversible: the real, effective and saved ids, and the groups, are those planned;
    // the server identity cannot be taken back; no capability is left
    enter(prepared, error_fd, SetupStep::Verification);
#if defined(__linux__)
    {
        uid_t ruid = 0, euid = 0, suid = 0;
        gid_t rgid = 0, egid = 0, sgid = 0;
        if (::syscall(sys_nr_getresuid, &ruid, &euid, &suid) != 0 ||
            ::syscall(sys_nr_getresgid, &rgid, &egid, &sgid) != 0) {
            fail(error_fd, SetupStep::Verification, errno);
        }
        if (ruid != prepared.uid || euid != prepared.uid || suid != prepared.uid || rgid != prepared.gid ||
            egid != prepared.gid || sgid != prepared.gid) {
            fail(error_fd, SetupStep::Verification, 0);
        }
        if (prepared.persona) {
            auto& observed   = prepared.observed_groups; // allocated in the parent: nothing is allocated here
            const long count = ::syscall(sys_nr_getgroups, static_cast<int>(observed.size()), observed.data());
            if (count < 0) {
                fail(error_fd, SetupStep::Verification, errno);
            }
            if (!detail::groups_match(observed.data(),
                                      static_cast<std::size_t>(count),
                                      prepared.expected_groups.data(),
                                      prepared.expected_groups.size())) {
                fail(error_fd, SetupStep::Verification, 0);
            }
        }
    }
#endif
    if (prepared.persona && prepared.server_uid != prepared.uid && sys_setuid(prepared.server_uid) == 0) {
        fail(error_fd, SetupStep::Verification, 0);
    }
    if (prepared.persona && prepared.server_gid != prepared.gid && sys_setgid(prepared.server_gid) == 0) {
        fail(error_fd, SetupStep::Verification, 0);
    }
#if defined(__linux__)
    std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> left{};
    if (::syscall(SYS_capget, &header, left.data()) != 0) {
        fail(error_fd, SetupStep::Verification, errno);
    }
    for (const auto& set : left) {
        if (set.effective != 0 || set.permitted != 0 || set.inheritable != 0) {
            fail(error_fd, SetupStep::Verification, 0);
        }
    }
    if (::syscall(SYS_prctl,
                  static_cast<unsigned long>(PR_CAP_AMBIENT),
                  static_cast<unsigned long>(PR_CAP_AMBIENT_IS_SET),
                  static_cast<unsigned long>(CAP_SETUID),
                  0UL,
                  0UL) != 0 ||
        ::syscall(SYS_prctl,
                  static_cast<unsigned long>(PR_CAP_AMBIENT),
                  static_cast<unsigned long>(PR_CAP_AMBIENT_IS_SET),
                  static_cast<unsigned long>(CAP_SETGID),
                  0UL,
                  0UL) != 0) {
        fail(error_fd, SetupStep::Verification, 0);
    }
#endif

    enter(prepared, error_fd, SetupStep::Execution);
    ::execve("/bin/sh", prepared.argv.data(), prepared.envp.data());
    fail(error_fd, SetupStep::Execution, errno);
}

} // namespace

namespace detail {

int descriptor_bound(const char* listing) {
    long limit     = ::sysconf(_SC_OPEN_MAX);
    int bound      = limit > 0 ? static_cast<int>(limit) : 1024;
    DIR* directory = ::opendir(listing);
    if (directory == nullptr) {
        return -1;
    }
    bool complete = true;
    while (true) {
        errno               = 0;
        const dirent* entry = ::readdir(directory);
        if (entry == nullptr) {
            complete = errno == 0; // the end of the listing, or an error
            break;
        }
        char* end = nullptr;
        long fd   = std::strtol(entry->d_name, &end, 10);
        if (end != entry->d_name && *end == '\0' && fd >= bound) {
            bound = static_cast<int>(fd) + 1; // opened before the limit was lowered
        }
    }
    ::closedir(directory);
    return complete ? bound : -1;
}

std::optional<SetupError> await_exec(int error_fd, int& unreadable, std::chrono::milliseconds timeout) {
    unreadable = 0;
    ErrorRecord record{};
    std::size_t received = 0;
    const auto deadline  = std::chrono::steady_clock::now() + timeout;
    while (received < sizeof(record)) {
        // A bounded wait: a child stopped or stalled before exec never holds the caller (the server) longer
        const auto left =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        pollfd waiting{error_fd, POLLIN, 0};
        const int ready = ::poll(&waiting, 1, static_cast<int>(std::max<long long>(left.count(), 0)));
        if (ready < 0 && errno == EINTR) {
            continue;
        }
        if (ready == 0) {
            unreadable = ETIMEDOUT; // the outcome is unknown, as for an unreadable pipe
            return std::nullopt;
        }
        if (ready < 0) {
            unreadable = errno;
            return std::nullopt;
        }
        ssize_t n = ::read(error_fd, reinterpret_cast<char*>(&record) + received, sizeof(record) - received);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0) {
            // Whether the set-up failed is unknown; a child whose set-up failed exits without running the command,
            // whether or not its report is read, and the outcome follows from its wait status
            unreadable = errno;
            return std::nullopt;
        }
        if (n == 0) {
            break;
        }
        received += static_cast<std::size_t>(n);
    }
    if (received == 0) {
        return std::nullopt; // end of file: no failure of the set-up was reported
    }
    if (received < sizeof(record)) {
        return SetupError{SetupStep::Execution, EIO}; // a partial record: the child died while reporting
    }
    return SetupError{static_cast<SetupStep>(record.step), record.error};
}

} // namespace detail

Spawned spawn(const ChildPlan& plan) {
    const Prepared prepared(plan);
    Pipe errors;
    const pid_t pid = ::fork();
    if (pid < 0) {
        throw std::runtime_error(std::string("could not fork: ") + std::strerror(errno));
    }
    if (pid == 0) {
        child(prepared, errors.fd.at(1));
    }
    errors.close_write();

    Spawned spawned;
    spawned.pid   = pid; // never collected here (D26): the caller collects every child
    spawned.error = detail::await_exec(errors.fd.at(0), spawned.unreadable, plan.setup_timeout);
    return spawned;
}

Captured run_capture(const ChildPlan& plan) {
    Pipe output;
    ChildPlan planned     = plan;
    planned.output        = output.fd.at(1);
    const Spawned spawned = spawn(planned);
    output.close_write(); // only the child writes: the end of the output is the end of the command, or of its children

    // The child is collected here whatever happens, an exception unwinding included; the pipe is closed first, so that
    // a child still writing ends (EPIPE or SIGPIPE) rather than blocking
    struct Collector
    {
        Collector(Pipe& output_pipe, pid_t child_pid)
            : pipe(output_pipe),
              pid(child_pid) {}

        Pipe& pipe;
        pid_t pid;
        bool collected = false;

        int wait() {
            pipe.close();
            collected  = true;
            int status = 0;
            pid_t result;
            while ((result = ::waitpid(pid, &status, 0)) < 0 && errno == EINTR) {}
            if (result != pid) {
                throw std::runtime_error(std::string("could not collect the command: ") + std::strerror(errno));
            }
            return status;
        }

        Collector(const Collector&)            = delete;
        Collector& operator=(const Collector&) = delete;
        ~Collector() {
            if (!collected) {
                try {
                    (void)wait();
                }
                catch (...) { // NOLINT(bugprone-empty-catch): nothing more can be done while unwinding
                }
            }
        }
    } collector(output, spawned.pid);

    Captured captured;
    captured.error      = spawned.error;
    captured.unreadable = spawned.unreadable;
    // Read to the end whatever the set-up reported, so that a child never blocks on a full pipe while it is waited
    // for; after a failed set-up, the command never ran and nothing is kept
    std::array<char, 4096> buffer{};
    while (true) {
        ssize_t n = 0;
        if (plan.read_fault && captured.output.size() >= plan.read_fault->after) {
            // The fault seam (D31): this read fails, as a genuine failure of read() does, or the capture throws
            if (plan.read_fault->throws) {
                throw std::runtime_error("the injected failure of the capture");
            }
            errno = plan.read_fault->error;
            n     = -1;
        }
        else {
            n = ::read(output.fd.at(0), buffer.data(), buffer.size());
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0) {
            captured.read_error = errno; // the output is incomplete, and discarded below
            break;
        }
        if (n == 0) {
            break;
        }
        captured.output.append(buffer.data(), static_cast<std::size_t>(n));
    }
    if (captured.error || captured.read_error != 0) {
        captured.output.clear();
    }
    captured.status = collector.wait();
    return captured;
}

std::vector<std::string> lines_as_read_by_fgets(const std::string& output, std::size_t size) {
    std::vector<std::string> lines;
    const std::size_t most = size > 1 ? size - 1 : 1; // the characters that one call of fgets() reads at most
    std::size_t start      = 0;
    while (start < output.size()) {
        // One call of fgets(): up to the line break, or to its limit; the search bounded by the chunk, so that a long
        // line is scanned once
        const std::size_t limit = std::min(output.size(), start + most);
        const auto first        = output.begin() + static_cast<std::ptrdiff_t>(start);
        const auto last         = output.begin() + static_cast<std::ptrdiff_t>(limit);
        const auto found        = std::find(first, last, '\n');
        const std::size_t end   = found != last ? static_cast<std::size_t>(found - output.begin()) + 1 : limit;
        // As the reader of the server makes a string of the buffer of fgets(): up to its first NUL character, then
        // without its line break
        std::string line(output, start, end - start);
        if (const auto nul = line.find('\0'); nul != std::string::npos) {
            line.erase(nul);
        }
        if (!line.empty() && line.back() == '\n') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
        start = end;
    }
    return lines;
}

} // namespace ecf::os
