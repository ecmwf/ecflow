// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#include "ecflow/test/scaffold/UnitTest.hpp"

#if defined(__linux__)
    #include <sys/syscall.h>
#endif

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/node/Signal.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf;
using ecf::test::scaffold::WithTestEnvironmentVariable;

namespace {

///
/// @brief Descriptors of every kind, opened in the test process, and closed when the fixture is destroyed.
///
/// The descriptors are those that a child spawned by the server must not inherit: the ends of a pipe, a file,
/// a pair of connected sockets, a listening socket, a descriptor marked close-on-exec, and descriptors moved to
/// high numbers, up to the one just below the soft limit on open files.
///
struct InheritableDescriptors
{
    InheritableDescriptors() {
        // A file or socket left by an interrupted run would make open or bind fail
        fs::remove(opened_.file);
        if (!opened_.socket.empty()) {
            fs::remove(opened_.socket);
        }

        int pipe_ends[2];
        ECF_REQUIRE(::pipe(pipe_ends) == 0);
        add(pipe_ends[0], true);
        add(pipe_ends[1], true);

        add(::open(opened_.file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600), true);

        int pair[2];
        ECF_REQUIRE(::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
        add(pair[0], true);
        add(pair[1], true);

        int listener = ::socket(AF_UNIX, SOCK_STREAM, 0);
        ECF_REQUIRE(listener >= 0);
        sockaddr_un address{};
        address.sun_family     = AF_UNIX;
        socklen_t address_size = sizeof(address);
#if defined(__linux__)
        // The listening socket is bound in the abstract namespace: its name occupies no file, so the address
        // depends on neither the length of the temporary directory of the system nor the file system that holds
        // it. An interactive session on Atos sets a temporary directory long enough that a path under it leaves
        // no room in the 108 bytes of sun_path, and the file system that holds it may carry no socket file.
        const std::string name = socket_name();
        ECF_REQUIRE(name.size() + 1 <= sizeof(address.sun_path));
        address.sun_path[0] = '\0';
        std::memcpy(address.sun_path + 1, name.c_str(), name.size());
        address_size = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + name.size());
        ECF_REQUIREM(::bind(listener, reinterpret_cast<sockaddr*>(&address), address_size) == 0,
                     {"Could not bind the abstract socket ", name, ": ", std::strerror(errno)});
#else
        ECF_REQUIRE(opened_.socket.size() < sizeof(address.sun_path));
        std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", opened_.socket.c_str());
        ECF_REQUIREM(::bind(listener, reinterpret_cast<sockaddr*>(&address), address_size) == 0,
                     {"Could not bind ", opened_.socket, ": ", std::strerror(errno)});
#endif
        ECF_REQUIRE(::listen(listener, 1) == 0);
        add(listener, true);

        // A descriptor that exec closes by itself, which the child must not hold either
        int cloexec = ::open("/dev/null", O_RDONLY);
        ECF_REQUIRE(cloexec >= 0);
        ECF_REQUIRE(::fcntl(cloexec, F_SETFD, FD_CLOEXEC) == 0);
        add(cloexec, false);

        // Descriptors at high numbers: 1000, and the highest that the descriptor table allows (bounded, so that
        // the table of the test process stays small where the limit is very large). The size of the table is
        // that of getdtablesize(), which on macOS may be below the soft limit on open files (kern.maxfilesperproc)
        constexpr int bound = 1 << 16;
        const int table     = ::getdtablesize();
        const int highest   = std::min(table, bound) - 1;
        for (int target : {1000, highest}) {
            if (target > opened_.descriptors.back() && target < table) {
                ECF_REQUIRE(::dup2(pipe_ends[0], target) == target);
                add(target, true);
            }
        }
    }

    InheritableDescriptors(const InheritableDescriptors&)            = delete;
    InheritableDescriptors& operator=(const InheritableDescriptors&) = delete;

    /// @brief The descriptors opened, in increasing order.
    const std::vector<int>& all() const { return opened_.descriptors; }

    /// @brief The descriptors that a process started with exec, and no closing, would hold.
    std::set<int> inheritable() const { return {inheritable_.begin(), inheritable_.end()}; }

private:
    void add(int fd, bool inheritable) {
        ECF_REQUIREM(fd >= 0, {"Could not open a descriptor: ", std::strerror(errno)});
        opened_.descriptors.push_back(fd);
        if (inheritable) {
            inheritable_.push_back(fd);
        }
    }

    // What the fixture opened and created, released by a member, so that it is released even when the constructor
    // fails; the paths are unique to the process, so that concurrent runs, and the file system of the working
    // directory, do not interfere
    struct Opened
    {
        Opened()                         = default;
        Opened(const Opened&)            = delete;
        Opened& operator=(const Opened&) = delete;
        ~Opened() {
            for (int fd : descriptors) {
                ::close(fd);
            }
            std::error_code ignored;
            fs::remove(file, ignored);
            if (!socket.empty()) {
                fs::remove(socket, ignored);
            }
        }

        std::string file = unique_path("file");
        // Empty where the listening socket is bound in the abstract namespace, that is, where it occupies no file
        std::string socket = socket_file();
        std::vector<int> descriptors;
    };

    static std::string unique_path(const std::string& kind) {
        return (fs::temp_directory_path() / ("ecflow_descriptors_" + std::to_string(::getpid()) + "." + kind)).string();
    }

    ///
    /// @brief Provides the name of the listening socket, unique to the process.
    ///
    /// @return The socket name, without a directory and without a terminating null character.
    ///
    static std::string socket_name() { return "ecflow_descriptors_" + std::to_string(::getpid()) + ".socket"; }

    ///
    /// @brief Provides the file the listening socket is bound to, or an empty path where it occupies no file.
    ///
    /// On Linux the socket is bound in the abstract namespace, which names no file: the address then depends on
    /// neither the length of the temporary directory of the system nor the file system that holds it. Elsewhere
    /// the socket is a file under the temporary directory of the system, as before.
    ///
    /// @return The absolute path of the socket file, or an empty path on Linux.
    ///
    static std::string socket_file() {
#if defined(__linux__)
        return {};
#else
        return (fs::temp_directory_path() / socket_name()).string();
#endif
    }

    Opened opened_;
    std::vector<int> inheritable_;
};

///
/// @brief Spawns a command through System, as the server spawns a job, and waits for it to terminate.
///
void spawn_and_wait(const std::string& cmd) {
    std::string errorMsg;
    ECF_REQUIREM(System::instance()->spawn(System::ECF_STATUS_CMD, cmd, cmd, {}, "", errorMsg),
                 {"System::instance()->spawn() failed: ", errorMsg});
    while (System::instance()->process() != 0) {
        // The child sends SIGCHLD when it terminates, which the parent catches while unblocked
        Signal unblock_on_destruction_then_reblock;
        System::instance()->processTerminatedChildren();
    }
}

///
/// @brief A shell command that writes, to the given file, the descriptors among those given that it holds.
///
/// The command runs in /bin/sh, the shell that the server uses, and checks each descriptor through /dev/fd,
/// which exists on Linux and macOS; the redirections to the file apply to each echo only, so that they do not
/// affect the descriptors being checked.
///
std::string report_held_descriptors(const std::vector<int>& descriptors, const std::string& file) {
    std::ostringstream cmd;
    cmd << ": > " << file << "; for fd in";
    for (int fd : descriptors) {
        cmd << ' ' << fd;
    }
    cmd << "; do if [ -e /dev/fd/$fd ]; then echo $fd >> " << file << "; fi; done";
    return cmd.str();
}

///
/// @brief A shell command that writes, to the given file, which of the descriptors 0, 1 and 2 refer to /dev/null.
///
std::string report_standard_descriptors(const std::string& file) {
    std::ostringstream cmd;
    cmd << ": > " << file << "; for fd in 0 1 2; do "
        << "if [ -e /dev/fd/$fd ]; then "
        << "if [ /dev/fd/$fd -ef /dev/null ]; then echo \"$fd null\" >> " << file << "; "
        << "else echo \"$fd other\" >> " << file << "; fi; "
        << "else echo \"$fd closed\" >> " << file << "; fi; done";
    return cmd.str();
}

std::set<int> read_descriptors(const std::string& file) {
    std::set<int> held;
    std::ifstream in(file);
    for (int fd; in >> fd;) {
        held.insert(fd);
    }
    return held;
}

std::vector<std::string> read_lines(const std::string& file) {
    std::vector<std::string> lines;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}

std::string to_string(const std::set<int>& descriptors) {
    std::ostringstream out;
    for (int fd : descriptors) {
        out << fd << ' ';
    }
    return out.str();
}

///
/// @brief Tells whether the running kernel offers the close_range system call.
///
/// A call with an empty range (the first descriptor above the last) fails with EINVAL where the call exists, and
/// with ENOSYS where it does not; it closes nothing either way.
///
bool close_range_available() {
#if defined(__linux__) && defined(__NR_close_range)
    errno = 0;
    return ::syscall(__NR_close_range, 1U, 0U, 0U) == -1 && errno == EINVAL;
#else
    return false;
#endif
}

constexpr int leaked_descriptor = 1; ///< A descriptor numbered 3 or above remained open
constexpr int lost_standard     = 2; ///< One of the descriptors 0, 1 and 2, open before, was closed
constexpr int closed_by_syscall = 4; ///< The close_range system call closed the descriptors

///
/// @brief Closes the descriptors from 3 up in a forked child, and returns what the child observed.
///
/// The child makes only async-signal-safe calls, and reports through its exit status: the combination of the flags
/// above.
///
int close_in_child(const std::vector<int>& descriptors, bool allow_close_range) {
    // With System in place, SIGCHLD stays blocked, so that its handler does not reap the child waited for here
    System::instance();

    bool standard_open[3];
    for (int fd = 0; fd < 3; ++fd) {
        standard_open[fd] = ::fcntl(fd, F_GETFD) != -1;
    }

    pid_t pid = ::fork();
    if (pid == 0) {
        int status = 0;
        if (close_descriptors_from(3, allow_close_range) == DescriptorClosing::CloseRange) {
            status |= closed_by_syscall;
        }
        for (int fd : descriptors) {
            if (::fcntl(fd, F_GETFD) != -1 || errno != EBADF) {
                status |= leaked_descriptor;
            }
        }
        for (int fd = 0; fd < 3; ++fd) {
            if (standard_open[fd] && ::fcntl(fd, F_GETFD) == -1) {
                status |= lost_standard;
            }
        }
        ::_exit(status);
    }

    ECF_REQUIREM(pid > 0, {"fork() failed: ", std::strerror(errno)});
    int status = 0;
    ECF_REQUIRE(::waitpid(pid, &status, 0) == pid);
    ECF_REQUIREM(WIFEXITED(status), "The child did not exit normally");
    return WEXITSTATUS(status);
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_SystemDescriptors)

///
/// @brief Verifies that a command spawned by System holds none of the pipes, files and sockets open in the server,
///        unlike a command started with std::system.
///
ECF_TEST_CASE(test_spawned_command_holds_no_inherited_descriptor) {
    InheritableDescriptors descriptors;
    const std::string file = "test_system_descriptors.held";
    const std::string cmd  = report_held_descriptors(descriptors.all(), file);

    // Control: a command started without closing (std::system) holds every descriptor not marked close-on-exec,
    // which shows that the check sees an inherited descriptor
    ECF_REQUIRE(std::system(cmd.c_str()) == 0);
    ECF_REQUIREM(read_descriptors(file) == descriptors.inheritable(),
                 {"The check does not see the inherited descriptors: expected ",
                  to_string(descriptors.inheritable()),
                  ", found ",
                  to_string(read_descriptors(file))});

    // A command spawned as the server spawns a job holds none of them
    spawn_and_wait(cmd);
    ECF_CHECKM(read_descriptors(file).empty(),
               {"The spawned command holds inherited descriptors: ", to_string(read_descriptors(file))});

    fs::remove(file);
}

///
/// @brief Verifies that the standard input, output and error of a spawned command all refer to /dev/null.
///
ECF_TEST_CASE(test_spawned_command_standard_descriptors_are_dev_null) {
    const std::string file = "test_system_descriptors.standard";
    spawn_and_wait(report_standard_descriptors(file));

    std::vector<std::string> expected{"0 null", "1 null", "2 null"};
    std::vector<std::string> found = read_lines(file);
    ECF_CHECK_EQUAL_COLLECTIONS(found.begin(), found.end(), expected.begin(), expected.end());

    fs::remove(file);
}

///
/// Pins how the child treats the descriptors 0, 1 and 2 when the server lacks one of them, an inconsistency kept
/// as it is.
///
/// The child redirects 2, then 1, then 0, each by closing it and opening /dev/null, and closes what open() returns
/// when it is not the descriptor being redirected. As open() returns the lowest free descriptor, the result depends
/// on which descriptors the server holds:
///  - the server lacks 0: while 2 and then 1 are redirected, open() returns 0, which is closed again, so that the
///    child holds 0 on /dev/null, and 1 and 2 closed;
///  - the server lacks 1: while 2 is redirected, open() returns 1, which is closed again, so that the child holds
///    0 and 1 on /dev/null, and 2 closed;
///  - the server lacks 2: the child holds 0, 1 and 2 on /dev/null, as when the server lacks none.
/// A job started by a server that lacks 0 or 1 therefore writes nothing to its own standard output or error, unless
/// its command redirects them (as the default ECF_JOB_CMD does). This is the behaviour of ecFlow since this code was
/// written, and it is kept on purpose: this test records it, so that any change to it is deliberate.
///
ECF_TEST_CASE(test_spawned_command_standard_descriptors_when_the_server_lacks_one) {
    // Restores a descriptor of the test process, closed for the duration of a case, even when a check fails
    struct Closed
    {
        explicit Closed(int descriptor)
            : fd(descriptor),
              saved(::dup(descriptor)) {
            if (saved >= 0) {
                ::close(fd);
            }
        }
        Closed(const Closed&)            = delete;
        Closed& operator=(const Closed&) = delete;
        ~Closed() {
            if (saved >= 0) {
                ::dup2(saved, fd);
                ::close(saved);
            }
        }
        int fd;
        int saved;
    };

    const std::vector<std::pair<int, std::vector<std::string>>> cases{
        {0, {"0 null", "1 closed", "2 closed"}},
        {1, {"0 null", "1 null", "2 closed"}},
        {2, {"0 null", "1 null", "2 null"}},
    };

    const std::string file = "test_system_descriptors.lacking";
    for (const auto& [lacking, expected] : cases) {
        std::vector<std::string> found;
        {
            Closed closed(lacking);
            if (closed.saved < 0) {
                ECF_TEST_MESSAGE("Skipped: the test process lacks descriptor " << lacking << " already");
                continue;
            }
            spawn_and_wait(report_standard_descriptors(file));
        }
        found = read_lines(file);
        ECF_TEST_CONTEXT("The server lacks descriptor " << lacking) {
            ECF_CHECK_EQUAL_COLLECTIONS(found.begin(), found.end(), expected.begin(), expected.end());
        }
        fs::remove(file);
    }
}

///
/// @brief Verifies that without the close_range system call every descriptor from 3 up is closed, and that the standard
///        descriptors stay open.
///
ECF_TEST_CASE(test_close_descriptors_with_the_loop) {
    InheritableDescriptors descriptors;
    int observed = close_in_child(descriptors.all(), false);

    ECF_CHECKM(!(observed & leaked_descriptor), "A descriptor numbered 3 or above remained open");
    ECF_CHECKM(!(observed & lost_standard), "One of the descriptors 0, 1 and 2 was closed");
    ECF_CHECKM(!(observed & closed_by_syscall), "The close_range system call was used");
}

///
/// @brief Verifies that by default every descriptor from 3 up is closed, and that close_range is used exactly where the
///        kernel offers it.
///
ECF_TEST_CASE(test_close_descriptors_by_default) {
    InheritableDescriptors descriptors;
    int observed = close_in_child(descriptors.all(), true);

    ECF_CHECKM(!(observed & leaked_descriptor), "A descriptor numbered 3 or above remained open");
    ECF_CHECKM(!(observed & lost_standard), "One of the descriptors 0, 1 and 2 was closed");

    // The system call is used wherever the running kernel offers it, and every descriptor number is closed in turn
    // elsewhere
    const bool expected = close_range_available();
    ECF_CHECKM(bool(observed & closed_by_syscall) == expected,
               {"Expected the descriptors to be closed by ", (expected ? "close_range" : "the loop")});
    ECF_TEST_MESSAGE("The descriptors were closed by "
                     << ((observed & closed_by_syscall) ? "the close_range system call" : "the loop"));
}

///
/// Binds the listening socket of the fixture independently of the temporary directory of the system, whose path in
/// some environments (an interactive Atos session) leaves too little room in the 108 bytes of sun_path.
///
ECF_TEST_CASE(test_listening_socket_independent_of_the_temporary_directory) {
#if defined(__linux__)
    // A temporary directory longer than the path of the listening socket file may be
    const fs::path long_tmpdir = fs::temp_directory_path() / std::string(128, 'x');
    fs::create_directories(long_tmpdir);
    {
        const WithTestEnvironmentVariable tmpdir("TMPDIR", long_tmpdir.string());
        InheritableDescriptors descriptors;
        ECF_CHECK(!descriptors.all().empty());
    }
    fs::remove_all(long_tmpdir);
#else
    ECF_TEST_MESSAGE("Skipped: elsewhere the listening socket is a file under the temporary directory");
#endif
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
