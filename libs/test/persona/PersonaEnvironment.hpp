// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

///
/// Helpers of the privileged Persona tests (s_persona), which run in the privileged test image only (see
/// docker/README.md): the tests run as root, and run code and servers under the server account, with CAP_SETUID and
/// CAP_SETGID, so that commands can run as the two test accounts.
///
/// Two harnesses are provided, on Linux only:
///  - in-process: InProcess::run() runs a function in a child of the test process, under the server account with the
///    two capabilities, as the server runs; the function reports its observations through files;
///  - server-level: LaunchedServer runs an ecflow_server under the server account, with a configuration file.
///
namespace ecf::test::persona {

/// The environment variable set by the privileged test image
inline constexpr const char* image_marker = "ECF_TEST_PERSONA_IMAGE";

/// The file created by the privileged test image, which marks it even when the environment variable is lost
inline constexpr const char* image_marker_file = "/etc/ecflow-persona-test-image";

/// The exit status of a test reporting itself skipped (registered as SKIP_RETURN_CODE)
inline constexpr int skipped_exit_status = 77;

///
/// @brief Reports whether the tests run in the privileged test image.
///
/// @return True when the marker variable is set, or the marker file exists: in the image, the tests are never skipped.
///
inline bool in_privileged_image() {
    return std::getenv(image_marker) != nullptr || ::access(image_marker_file, F_OK) == 0;
}

} // namespace ecf::test::persona

#if defined(__linux__)

    #include <array>
    #include <cerrno>
    #include <chrono>
    #include <csignal>
    #include <cstring>
    #include <fcntl.h>
    #include <fstream>
    #include <functional>
    #include <grp.h>
    #include <iterator>
    #include <list>
    #include <optional>
    #include <pwd.h>
    #include <sstream>
    #include <stdexcept>
    #include <thread>
    #include <utility>

    #include <linux/capability.h>
    #include <sys/prctl.h>
    #include <sys/stat.h>
    #include <sys/syscall.h>
    #include <sys/wait.h>

    #include "ecflow/client/ClientInvoker.hpp"
    #include "ecflow/core/Filesystem.hpp"
    #include "ecflow/core/PasswordEncryption.hpp"
    #include "ecflow/core/ecflow_version.h"
    #include "ecflow/test/scaffold/Process.hpp"
    #include "ecflow/test/scaffold/Provisioning.hpp"
    #include "ecflow/test/scaffold/UnitTest.hpp"

extern char** environ; // NOLINT(readability-redundant-declaration)

namespace ecf::test::persona {

/// The account running the servers, which holds CAP_SETUID and CAP_SETGID
inline const std::string server_account = "ecflow";

/// The two test accounts, named by the Personas of the tests
inline const std::string alice = "alice";
inline const std::string bob   = "bob";
/// The default Persona of the tests, an account without login (see docker/Dockerfile)
inline const std::string default_account = "ecflow-default";
/// An account in the group of the server account, refused as a default Persona
inline const std::string sharing_account = "ecflow-sharing";

/// The supplementary group of alice, of which bob is not a member
inline const std::string supplementary_group = "personas";

/// A second supplementary group of alice, whose id is below that of her own group
inline const std::string low_group = "users";

/// The password of every ecFlow user of the tests
inline const std::string password = "persona_secret";

/// The bits of CAP_SETGID and CAP_SETUID in a capability set
inline constexpr std::uint64_t setid_capabilities = (std::uint64_t{1} << CAP_SETGID) | (std::uint64_t{1} << CAP_SETUID);

///
/// @brief Returns whether an environment variable is a setting of ecFlow that a test must not inherit.
///
/// @param[in] name The name of the variable.
/// @return true for ECF_*, except the settings of the tests themselves: ECF_TEST_* and ECF_PORT_LOCK_DIR (the shared
///         location of the port reservations of the scaffold).
///
inline bool is_inherited_ecflow_setting(const std::string& name) {
    return name.rfind("ECF_", 0) == 0 && name.rfind("ECF_TEST_", 0) != 0 && name != "ECF_PORT_LOCK_DIR";
}

///
/// @brief Returns the names of the environment variables of the process that are settings of ecFlow to remove.
///
/// @return The names, collected before any of them is removed (removing a variable shifts the entries of environ).
///
inline std::vector<std::string> inherited_ecflow_settings() {
    std::vector<std::string> names;
    for (char** entry = environ; entry && *entry; ++entry) {
        const std::string variable = *entry;
        const std::string name     = variable.substr(0, variable.find('='));
        if (is_inherited_ecflow_setting(name)) {
            names.push_back(name);
        }
    }
    return names;
}

///
/// @brief Removes from the environment of the process every inherited setting of ecFlow (see
///        is_inherited_ecflow_setting).
///
inline void clear_inherited_ecflow_settings() {
    for (const auto& name : inherited_ecflow_settings()) {
        ::unsetenv(name.c_str());
    }
}

///
/// @brief Finds an executable in the PATH, or in the system administration directories.
///
/// @param[in] name The name of the executable.
/// @return The path of the executable, or no value when it is not found.
///
inline std::optional<fs::path> find_executable(const std::string& name) {
    std::string directories = std::getenv("PATH") ? std::getenv("PATH") : "";
    directories += ":/usr/sbin:/sbin:/usr/bin:/bin";
    std::string::size_type begin = 0;
    while (begin <= directories.size()) {
        const auto end = std::min(directories.find(':', begin), directories.size());
        if (end > begin) {
            const auto candidate = fs::path(directories.substr(begin, end - begin)) / name;
            if (::access(candidate.c_str(), X_OK) == 0) {
                return candidate;
            }
        }
        begin = end + 1;
    }
    return std::nullopt;
}

///
/// @brief Finds an executable required by the tests.
///
/// @param[in] name The name of the executable.
/// @return The path of the executable.
/// @throws std::runtime_error if it is not found (a missing prerequisite of the image).
///
inline fs::path required_executable(const std::string& name) {
    if (auto found = find_executable(name); found) {
        return *found;
    }
    throw std::runtime_error("The executable " + name + " is not available");
}

///
/// @brief Returns the user and group ids of an account.
///
/// @param[in] account The name of the account.
/// @return The user id and the primary group id.
/// @throws std::runtime_error if the account does not exist.
///
inline std::pair<uid_t, gid_t> ids_of(const std::string& account) {
    const passwd* entry = ::getpwnam(account.c_str());
    if (entry == nullptr) {
        throw std::runtime_error("The account " + account + " does not exist");
    }
    return {entry->pw_uid, entry->pw_gid};
}

///
/// @brief Lists the prerequisites of the privileged tests missing from the current environment.
///
/// @return A description of each missing prerequisite; empty when all are present.
///
inline std::vector<std::string> missing_prerequisites() {
    std::vector<std::string> missing;
    if (::geteuid() != 0) {
        missing.emplace_back("the tests running as root");
    }
    for (const auto& account : {server_account, alice, bob}) {
        const passwd* entry = ::getpwnam(account.c_str());
        if (entry == nullptr) {
            missing.emplace_back("the account " + account);
        }
        else if (entry->pw_uid == 0) {
            missing.emplace_back("the account " + account + " with a user id other than 0");
        }
    }
    const group* personas = ::getgrnam(supplementary_group.c_str());
    if (personas == nullptr) {
        missing.emplace_back("the group " + supplementary_group);
    }
    const group* low      = ::getgrnam(low_group.c_str());
    const passwd* account = ::getpwnam(alice.c_str());
    bool member           = false;
    for (char** name = low ? low->gr_mem : nullptr; name && *name; ++name) {
        member = member || alice == *name;
    }
    if (low == nullptr || account == nullptr || low->gr_gid >= account->pw_gid || !member) {
        missing.emplace_back("the group " + low_group + ", holding " + alice +
                             ", with an id below that of her own group");
    }
    for (const auto* executable : {"setcap", "getcap"}) {
        if (!find_executable(executable)) {
            missing.emplace_back("the executable " + std::string(executable));
        }
    }
    return missing;
}

///
/// @brief A file descriptor, closed when the object is destroyed.
///
class Descriptor {
public:
    ///
    /// @brief Takes the ownership of a descriptor.
    ///
    /// @param[in] fd The descriptor; negative for none.
    ///
    explicit Descriptor(int fd = -1)
        : fd_(fd) {}
    Descriptor(const Descriptor&)            = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    ~Descriptor() { reset(); }

    ///
    /// @brief Closes the descriptor held, if any, and holds another.
    ///
    /// @param[in] fd The descriptor to hold; negative for none.
    ///
    void reset(int fd = -1) {
        if (fd_ >= 0) {
            ::close(fd_);
        }
        fd_ = fd;
    }

    ///
    /// @brief Returns the descriptor held.
    ///
    /// @return The descriptor; negative for none.
    ///
    [[nodiscard]] int get() const { return fd_; }

private:
    int fd_;
};

///
/// @brief Waits, with a bound, for a child, retrying on interruption.
///
/// @param[in] pid The process id of the child.
/// @param[in] bound The longest wait; a child still running then is killed, collected, and reported as an error.
/// @return The exit status of the child, or 128 plus the signal that ended it.
/// @throws std::runtime_error if the child cannot be waited for (for example, already collected), rather than
///         reporting a status that was never received, or if it does not terminate within the bound.
///
inline int wait_for(pid_t pid, std::chrono::seconds bound = std::chrono::seconds(300)) {
    const auto deadline = std::chrono::steady_clock::now() + bound;
    int status          = 0;
    pid_t result        = 0;
    while (result == 0) {
        while ((result = ::waitpid(pid, &status, WNOHANG)) < 0 && errno == EINTR) {}
        if (result == 0) {
            if (std::chrono::steady_clock::now() >= deadline) {
                ::kill(pid, SIGKILL);
                while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {} // a killed child terminates at once
                throw std::runtime_error("the child " + std::to_string(pid) + " did not terminate within " +
                                         std::to_string(bound.count()) + " s, and was killed");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    if (result != pid) {
        throw std::runtime_error("waitpid failed for " + std::to_string(pid) + ": " + std::strerror(errno));
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

///
/// @brief The identity of an account, resolved from the account databases before a fork.
///
struct Identity
{
    uid_t uid = 0;             ///< The user id
    gid_t gid = 0;             ///< The primary group id
    std::vector<gid_t> groups; ///< The supplementary groups, the primary one included

    ///
    /// @brief Resolves the identity of an account.
    ///
    /// @param[in] account The name of the account.
    /// @return The identity.
    /// @throws std::runtime_error if the account does not exist or its groups cannot be listed.
    ///
    static Identity of(const std::string& account) {
        const passwd* entry = ::getpwnam(account.c_str());
        if (entry == nullptr) {
            throw std::runtime_error("The account " + account + " does not exist");
        }
        Identity identity{entry->pw_uid, entry->pw_gid, {}};
        int count = 32;
        for (int attempt = 0; attempt < 4; ++attempt) {
            identity.groups.resize(static_cast<std::size_t>(count));
            if (::getgrouplist(account.c_str(), entry->pw_gid, identity.groups.data(), &count) >= 0) {
                identity.groups.resize(static_cast<std::size_t>(count));
                return identity;
            }
        }
        throw std::runtime_error("Unable to list the groups of " + account);
    }
};

///
/// @brief Takes the identity of an account, in a child of the tests, which run as root.
///
/// @details The supplementary groups, the group ids and the user ids of the account are set. Without @p setid, the
///          capabilities of root are lost with the change of user ids. With @p setid, CAP_SETUID and CAP_SETGID are
///          kept as permitted, effective, inheritable and ambient, and no other: they survive the execution of a
///          program without file capabilities. In both cases, the permission to execute a file is checked against the
///          account. The identity is resolved before the fork, so that the child makes system calls only, without
///          consulting the account databases.
///
/// @param[in] identity The identity of the account, resolved before the fork.
/// @param[in] setid Whether CAP_SETUID and CAP_SETGID are kept.
/// @return true on success.
///
inline bool become(const Identity& identity, bool setid) {
    if (setid && ::prctl(PR_SET_KEEPCAPS, 1, 0, 0, 0) != 0) {
        return false;
    }
    if (::setgroups(identity.groups.size(), identity.groups.data()) != 0 ||
        ::setresgid(identity.gid, identity.gid, identity.gid) != 0 ||
        ::setresuid(identity.uid, identity.uid, identity.uid) != 0) {
        return false;
    }
    if (!setid) {
        return true;
    }
    __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
    std::array<__user_cap_data_struct, 2> data{};
    data[0].permitted = data[0].effective = data[0].inheritable = static_cast<std::uint32_t>(setid_capabilities);
    return ::syscall(SYS_capset, &header, data.data()) == 0 && ::prctl(PR_SET_KEEPCAPS, 0, 0, 0, 0) == 0 &&
           ::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SETUID, 0, 0) == 0 &&
           ::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SETGID, 0, 0) == 0;
}

///
/// @brief Starts a program under an account, with its standard output and error on a descriptor.
///
/// @details setpriv is not used: it executes the program while still holding the capabilities of root, so that the
///          permission to execute the file is not checked against the account. The child takes the identity itself
///          (see become), then executes the program; it exits with 125 when it cannot take the identity, and 126 when
///          it cannot execute the program.
///
/// @param[in] account The account; "root" runs the program as root.
/// @param[in] setid Whether CAP_SETUID and CAP_SETGID are kept as ambient capabilities.
/// @param[in] executable The program.
/// @param[in] args The arguments, without the program name.
/// @param[in] cwd The working directory of the program.
/// @param[in] output The descriptor receiving the standard output of the program, and its standard error unless
///                   @p error is given; it is to be close-on-exec, so that the program receives its duplicates only.
/// @param[in] error The descriptor receiving the standard error of the program, close-on-exec too; -1 for @p output.
/// @return The process id of the child, to be waited for.
/// @throws std::runtime_error if the account does not exist or the child cannot be created.
///
inline pid_t spawn_as(const std::string& account,
                      bool setid,
                      const fs::path& executable,
                      const std::vector<std::string>& args,
                      const fs::path& cwd,
                      int output,
                      int error = -1) {
    const Identity identity = account == "root" ? Identity{} : Identity::of(account);

    std::vector<std::string> argv_strings{executable.string()};
    argv_strings.insert(argv_strings.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (auto& a : argv_strings) {
        argv.push_back(a.data());
    }
    argv.push_back(nullptr);
    const std::string directory = cwd.string();

    const pid_t child = ::fork();
    if (child < 0) {
        throw std::runtime_error(std::string("fork failed: ") + std::strerror(errno));
    }
    if (child == 0) {
        if (::dup2(output, STDOUT_FILENO) < 0 || ::dup2(error >= 0 ? error : output, STDERR_FILENO) < 0 ||
            ::chdir(directory.c_str()) != 0) {
            ::_exit(125);
        }
        if (account != "root" && !become(identity, setid)) {
            ::_exit(125);
        }
        ::execv(argv.front(), argv.data());
        ::_exit(126);
    }
    return child;
}

///
/// @brief Runs a command, and returns its exit status and output.
///
/// @param[in] executable The executable.
/// @param[in] args The arguments, without the program name.
/// @return The exit status and the output (standard output, then standard error) of the command.
///
inline std::pair<int, std::string> run(const fs::path& executable, const std::vector<std::string>& args) {
    ecf::test::scaffold::Process process(executable, args);
    const int status = process.wait();
    return {status, process.read_stdout() + process.read_stderr()};
}

///
/// @brief Runs a command under an account, and returns its exit status and output.
///
/// @param[in] account The account.
/// @param[in] setid Whether CAP_SETUID and CAP_SETGID are kept as ambient capabilities (see become); otherwise the
///                  command runs with no capability.
/// @param[in] executable The executable.
/// @param[in] args The arguments, without the program name.
/// @return The exit status (125: the identity could not be taken; 126: the command could not be executed as the
///         account) and the output of the command, standard output and error interleaved.
/// @throws std::runtime_error if the account does not exist, or the command cannot be started or waited for.
///
inline std::pair<int, std::string>
run_as(const std::string& account, bool setid, const fs::path& executable, const std::vector<std::string>& args) {
    std::array<int, 2> ends{};
    if (::pipe2(ends.data(), O_CLOEXEC) != 0) {
        throw std::runtime_error(std::string("pipe failed: ") + std::strerror(errno));
    }
    Descriptor read_end(ends[0]);
    Descriptor write_end(ends[1]);
    const pid_t child = spawn_as(account, setid, executable, args, "/", write_end.get());
    write_end.reset();

    std::string text;
    std::array<char, 4096> buffer{};
    for (;;) {
        const ssize_t n = ::read(read_end.get(), buffer.data(), buffer.size());
        if (n > 0) {
            text.append(buffer.data(), static_cast<std::size_t>(n));
        }
        else if (n == 0 || errno != EINTR) {
            break;
        }
    }
    return {wait_for(child), text};
}

///
/// @brief Creates, for the lifetime of the object, a private directory belonging to an account, on the file system of
///        the container (/var/tmp), never on a mounted host directory.
///
class AccountDirectory {
public:
    ///
    /// @brief Creates the directory.
    ///
    /// @param[in] account The account owning the directory.
    /// @param[in] mode The permissions of the directory.
    /// @throws std::runtime_error if the directory cannot be created.
    ///
    explicit AccountDirectory(const std::string& account, mode_t mode = 0700) {
        std::string pattern = "/var/tmp/ecf-persona-XXXXXX";
        if (::mkdtemp(pattern.data()) == nullptr) {
            throw std::runtime_error("Unable to create a directory from " + pattern);
        }
        path_ = pattern;
        try {
            const auto [u, g] = ids_of(account);
            if (::chown(path_.c_str(), u, g) != 0 || ::chmod(path_.c_str(), mode) != 0) {
                throw std::runtime_error("Unable to give " + path_.string() + " to " + account);
            }
        }
        catch (...) {
            // The destructor does not run for an object whose construction fails
            std::error_code ignored;
            fs::remove_all(path_, ignored);
            throw;
        }
    }

    AccountDirectory(const AccountDirectory&)            = delete;
    AccountDirectory& operator=(const AccountDirectory&) = delete;

    ~AccountDirectory() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }

    ///
    /// @brief Returns the path of the directory.
    ///
    /// @return The path.
    ///
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

///
/// @brief Writes a file belonging to an account.
///
/// @param[in] path The path of the file.
/// @param[in] content The content of the file.
/// @param[in] account The account owning the file.
/// @param[in] mode The permissions of the file.
/// @throws std::runtime_error if the file cannot be written.
///
inline void write_file_of(const fs::path& path, const std::string& content, const std::string& account, mode_t mode) {
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output << content;
        if (!output) {
            throw std::runtime_error("Unable to write " + path.string());
        }
    }
    const auto [u, g] = ids_of(account);
    if (::chown(path.c_str(), u, g) != 0 || ::chmod(path.c_str(), mode) != 0) {
        throw std::runtime_error("Unable to give " + path.string() + " to " + account);
    }
}

///
/// @brief Returns the content of a file, or an empty string when it cannot be read.
///
/// @param[in] path The path of the file.
/// @return The content of the file.
///
inline std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

///
/// @brief The identity and capabilities of a process, as reported by /proc/<pid>/status.
///
struct ProcessStatus
{
    std::array<unsigned long, 4> uids{}; ///< Real, effective, saved and file-system user ids
    std::array<unsigned long, 4> gids{}; ///< Real, effective, saved and file-system group ids
    std::vector<unsigned long> groups;   ///< Supplementary groups
    std::uint64_t inheritable = 0;       ///< CapInh
    std::uint64_t permitted   = 0;       ///< CapPrm
    std::uint64_t effective   = 0;       ///< CapEff
    std::uint64_t bounding    = 0;       ///< CapBnd
    std::uint64_t ambient     = 0;       ///< CapAmb
    int no_new_privs          = 0;       ///< NoNewPrivs

    ///
    /// @brief Parses the content of /proc/<pid>/status.
    ///
    /// @param[in] text The content of the file.
    /// @return The status.
    ///
    static ProcessStatus parse(const std::string& text) {
        ProcessStatus status;
        std::istringstream lines(text);
        std::string line;
        auto hex = [](const std::string& value) { return std::stoull(value, nullptr, 16); };
        while (std::getline(lines, line)) {
            const auto colon = line.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            const std::string key = line.substr(0, colon);
            std::istringstream value(line.substr(colon + 1));
            if (key == "Uid") {
                value >> status.uids[0] >> status.uids[1] >> status.uids[2] >> status.uids[3];
            }
            else if (key == "Gid") {
                value >> status.gids[0] >> status.gids[1] >> status.gids[2] >> status.gids[3];
            }
            else if (key == "Groups") {
                for (unsigned long g = 0; value >> g;) {
                    status.groups.push_back(g);
                }
            }
            else if (key == "NoNewPrivs") {
                value >> status.no_new_privs;
            }
            else {
                std::string field;
                value >> field;
                if (key == "CapInh") {
                    status.inheritable = hex(field);
                }
                else if (key == "CapPrm") {
                    status.permitted = hex(field);
                }
                else if (key == "CapEff") {
                    status.effective = hex(field);
                }
                else if (key == "CapBnd") {
                    status.bounding = hex(field);
                }
                else if (key == "CapAmb") {
                    status.ambient = hex(field);
                }
            }
        }
        return status;
    }

    ///
    /// @brief Returns the status of the calling process.
    ///
    /// @return The status read from /proc/self/status.
    ///
    static ProcessStatus self() { return parse(read_file("/proc/self/status")); }
};

///
/// @brief The in-process harness: runs a function in a child of the test process, under the server account with
///        CAP_SETUID and CAP_SETGID (permitted and effective, nothing else), as the server runs.
///
/// @details The child sets the supplementary groups, the group ids and the user ids of the server account, keeping its
///          capabilities across the change of user id, then reduces them to the two, and enters the directory of the
///          observations, on the file system of the container. The function runs in the child, and reports what it
///          observes through files of that directory; its return value is the exit status of the child. No test
///          assertion may be made in the child.
///
class InProcess {
public:
    ///
    /// @brief Creates the directory of the observations, belonging to the server account.
    ///
    /// @throws std::runtime_error if the directory cannot be created.
    ///
    InProcess()
        : observations_{server_account} {}

    ///
    /// @brief Runs the function in the child, and waits for the child.
    ///
    /// @param[in] function The function, given the directory of the observations; returns the exit status of the
    ///                     child.
    /// @return The exit status of the child, or 128 plus the signal that ended it; 125 when the child could not take
    ///         the identity of the server account (its reason in the observation "harness.error").
    /// @throws std::runtime_error if the child cannot be created or waited for.
    ///
    int run(const std::function<int(const fs::path&)>& function) const {
        const pid_t child = ::fork();
        if (child < 0) {
            throw std::runtime_error(std::string("InProcess::run: fork failed: ") + std::strerror(errno));
        }
        if (child == 0) {
            int status = 125;
            try {
                become_server_account();
                if (::chdir(observations_.path().c_str()) != 0) {
                    throw std::runtime_error("Unable to enter " + observations_.path().string());
                }
                status = function(observations_.path());
            }
            catch (const std::exception& e) {
                std::ofstream(observations_.path() / "harness.error") << e.what();
            }
            ::_exit(status);
        }
        return wait_for(child);
    }

    ///
    /// @brief Returns an observation written by the function.
    ///
    /// @param[in] name The name of the observation.
    /// @return The content of the observation; empty when absent.
    ///
    [[nodiscard]] std::string observation(const std::string& name) const {
        return read_file(observations_.path() / name);
    }

    ///
    /// @brief Returns the directory of the observations, the working directory of the function.
    ///
    /// @return The path of the directory.
    ///
    [[nodiscard]] const fs::path& observations() const { return observations_.path(); }

private:
    static void become_server_account() {
        const passwd* entry = ::getpwnam(server_account.c_str());
        if (entry == nullptr) {
            throw std::runtime_error("The account " + server_account + " does not exist");
        }
        if (::prctl(PR_SET_KEEPCAPS, 1, 0, 0, 0) != 0 || ::initgroups(entry->pw_name, entry->pw_gid) != 0 ||
            ::setresgid(entry->pw_gid, entry->pw_gid, entry->pw_gid) != 0 ||
            ::setresuid(entry->pw_uid, entry->pw_uid, entry->pw_uid) != 0) {
            throw std::runtime_error("Unable to take the identity of " + server_account);
        }
        __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
        std::array<__user_cap_data_struct, 2> data{};
        data[0].permitted = data[0].effective = static_cast<std::uint32_t>(setid_capabilities);
        if (::syscall(SYS_capset, &header, data.data()) != 0 || ::prctl(PR_SET_KEEPCAPS, 0, 0, 0, 0) != 0) {
            throw std::runtime_error("Unable to keep CAP_SETUID and CAP_SETGID as " + server_account);
        }
    }

    AccountDirectory observations_;
};

///
/// @brief A private copy of an executable, belonging to an account, executable by that account only (mode 0700), with
///        file capabilities, on the file system of the container.
///
class PrivateCopy {
public:
    ///
    /// @brief Copies the executable, and gives it the capabilities.
    ///
    /// @param[in] executable The executable to copy.
    /// @param[in] account The account owning the copy.
    /// @param[in] capabilities The file capabilities, as given to setcap (e.g. "cap_setuid,cap_setgid=p"); none when
    ///                         empty.
    /// @throws std::runtime_error if the copy cannot be made.
    ///
    PrivateCopy(const fs::path& executable, const std::string& account, const std::string& capabilities)
        : directory_{account, 0755},
          path_{directory_.path() / executable.filename()} {
        fs::copy_file(executable, path_);
        const auto [u, g] = ids_of(account);
        if (::chown(path_.c_str(), u, g) != 0 || ::chmod(path_.c_str(), 0700) != 0) {
            throw std::runtime_error("Unable to give " + path_.string() + " to " + account);
        }
        if (!capabilities.empty()) {
            const auto [status, output] = run(required_executable("setcap"), {capabilities, path_.string()});
            if (status != 0) {
                throw std::runtime_error("setcap " + capabilities + " failed on " + path_.string() + ": " + output);
            }
        }
    }

    ///
    /// @brief Returns the path of the copy.
    ///
    /// @return The path of the copy.
    ///
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    AccountDirectory directory_;
    fs::path path_;
};

///
/// @brief How a server is launched (server-level harness).
///
struct Launch
{
    std::string account = server_account; ///< The account running the server; "root" runs it as root
    bool setid          = true;           ///< Whether CAP_SETUID and CAP_SETGID are kept as ambient capabilities
    fs::path executable;                  ///< The server executable; the one of the build when empty
    std::string configuration;            ///< The content of <host>.<port>.ecf.cfg; no file when empty
    fs::path
        checkpoint; ///< A checkpoint copied into the home as <host>.<port>.ecf.check before the start; none when empty
};

///
/// @brief A server launched under an account, with its home, its port, its configuration file and the passwords of the
///        test users (server-level harness).
///
/// @details The server is started by spawn_as, so that the permission to execute the server is checked against the
///          account; it is killed on destruction (it ignores SIGTERM). Its standard output and error go to a file of
///          its home.
///
class LaunchedServer {
public:
    ///
    /// @brief Launches the server, without waiting for it to listen.
    ///
    /// @param[in] launch How the server is launched.
    /// @throws std::runtime_error if a prerequisite of the launch is missing.
    ///
    explicit LaunchedServer(const Launch& launch)
        : home_{launch.account == "root" ? server_account : launch.account},
          host_{ecf::test::scaffold::MakeHost{}.create()},
          port_{reserve_port()} {
        const std::string owner = launch.account == "root" ? server_account : launch.account;
        std::string passwords   = std::string(ECFLOW_VERSION) + "\n";
        for (const auto& user : {alice, bob, server_account}) {
            for (const auto& host : {host_.value(), std::string("localhost")}) {
                passwords += user + " " + host + " " + std::to_string(port_.value()) + " " + password + "\n";
            }
        }
        const auto custom_passwords_file = home_.path() / "ecf.custom_passwd";
        write_file_of(custom_passwords_file, passwords, owner, 0600);
        if (!launch.configuration.empty()) {
            write_file_of(configuration_file(), launch.configuration, owner, 0600);
        }
        if (!launch.checkpoint.empty()) {
            write_file_of(home_.path() / (host_.value() + "." + std::to_string(port_.value()) + ".ecf.check"),
                          read_file(launch.checkpoint),
                          owner,
                          0600);
        }

        const fs::path server = launch.executable.empty() ? fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_server"
                                                          : launch.executable;

        // The server inherits the environment of the test, without any ecFlow setting but the ones set here; the names
        // are collected before any is removed
        std::list<ecf::test::scaffold::WithoutTestEnvironmentVariable> cleared;
        for (const auto& name : inherited_ecflow_settings()) {
            cleared.emplace_back(name);
        }
        ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD",
                                                                       custom_passwords_file.string());
        ecf::test::scaffold::WithTestEnvironmentVariable home("ECF_HOME", home_.path().string());

        // The standard output and the standard error kept apart, so that a test can tell which one a message is on
        const auto output_file = home_.path() / "server.output";
        const auto error_file  = home_.path() / "server.error";
        Descriptor output(::open(output_file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600));
        Descriptor error(::open(error_file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600));
        if (output.get() < 0 || error.get() < 0) {
            throw std::runtime_error("Unable to create " + output_file.string() + " and " + error_file.string());
        }
        output_file_ = output_file;
        error_file_  = error_file;
        pid_         = spawn_as(launch.account,
                        launch.setid,
                        server,
                                {"--port", std::to_string(port_.value())},
                        home_.path(),
                        output.get(),
                        error.get());
    }

    LaunchedServer(const LaunchedServer&)            = delete;
    LaunchedServer& operator=(const LaunchedServer&) = delete;

    ~LaunchedServer() {
        try {
            stop();
        }
        catch (const std::exception&) {
            // Nothing more can be done in a destructor
        }
    }

    ///
    /// @brief Waits, with a bound, until the server answers a ping.
    ///
    /// @return True when the server answers; false when it exited, or did not answer in time.
    ///
    bool wait_until_ready() {
        const auto deadline = std::chrono::steady_clock::now() + ecf::test::scaffold::server_startup_timeout;
        do {
            if (has_exited()) {
                return false;
            }
            ClientInvoker pinger;
            configure(pinger, alice);
            if (pinger.pingServer() == 0) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    }

    ///
    /// @brief Waits until the server answers a ping, failing the test (with the output of the server) otherwise.
    ///
    void require_ready() {
        if (!wait_until_ready()) {
            stop();
            ECF_FAIL("The server did not start; output:\n" << output());
        }
    }

    ///
    /// @brief Waits, with a bound, for the server to exit by itself, as it does when it refuses to start.
    ///
    /// @return The exit status, or no value when the server was still running at the end of the wait (it is then
    ///         killed).
    ///
    std::optional<int> wait_for_exit() {
        const auto deadline = std::chrono::steady_clock::now() + ecf::test::scaffold::server_startup_timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            if (has_exited()) {
                return status_;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        stop();
        return std::nullopt;
    }

    ///
    /// @brief Kills the server, if still running, and collects it.
    ///
    /// @throws std::runtime_error if the server cannot be killed (the environment does not allow it) or waited for.
    ///
    void stop() {
        if (pid_ > 0 && !has_exited()) {
            if (::kill(pid_, SIGKILL) != 0) {
                throw std::runtime_error("Unable to kill the server " + std::to_string(pid_) + ": " +
                                         std::strerror(errno));
            }
            status_ = wait_for(pid_);
            pid_    = -1;
        }
    }

    ///
    /// @brief Returns the standard output and error of the server, written so far, the output first.
    ///
    /// @return The output and error; empty when none.
    ///
    [[nodiscard]] std::string output() const { return read_file(output_file_) + read_file(error_file_); }

    ///
    /// @brief Returns the standard error of the server alone, written so far.
    ///
    /// @return The error; empty when none.
    ///
    [[nodiscard]] std::string error_output() const { return read_file(error_file_); }

    ///
    /// @brief Configures a client for the server, authenticated as the given ecFlow user.
    ///
    /// @param[in,out] c The client, then reporting errors through return values.
    /// @param[in] user The ecFlow user.
    ///
    void configure(ClientInvoker& c, const std::string& user) const {
        c.set_host_port(host_.value(), std::to_string(port_.value()));
        c.set_throw_on_error(false);
        c.set_connection_attempts(1);
        c.set_connect_timeout(std::chrono::seconds(5));
        c.set_user_name(user);
        c.set_password(PasswordEncryption::encrypt(password, user));
    }

    ///
    /// @brief Returns the content of the log file of the server.
    ///
    /// @return The log, or an empty string when the server has not written it.
    ///
    [[nodiscard]] std::string log() const {
        return read_file(home_.path() / (host_.value() + "." + port() + ".ecf.log"));
    }

    ///
    /// @brief Returns the path of the configuration file of the server, in its home.
    ///
    /// @return The path, whether the file exists or not.
    ///
    [[nodiscard]] fs::path configuration_file() const {
        return home_.path() / (host_.value() + "." + port() + ".ecf.cfg");
    }

    ///
    /// @brief Returns the process id of the server.
    ///
    /// @return The process id while the server runs; -1 once collected.
    ///
    [[nodiscard]] pid_t pid() const { return pid_; }

    ///
    /// @brief Returns the home of the server, its working directory.
    ///
    /// @return The path of the home.
    ///
    [[nodiscard]] const fs::path& home() const { return home_.path(); }
    ///
    /// @brief Returns the host name the server is reached at.
    ///
    /// @return The host name.
    ///
    [[nodiscard]] const std::string& host() const { return host_.value(); }
    ///
    /// @brief Returns the port of the server.
    ///
    /// @return The port, as text.
    ///
    [[nodiscard]] std::string port() const { return std::to_string(port_.value()); }

private:
    /// Whether the server has exited, collecting it (and recording its status) if so; a failed wait is reported, not
    /// taken for an exit
    bool has_exited() {
        if (pid_ <= 0) {
            return true;
        }
        int status = 0;
        pid_t result;
        while ((result = ::waitpid(pid_, &status, WNOHANG)) < 0 && errno == EINTR) {}
        if (result == 0) {
            return false;
        }
        if (result != pid_) {
            throw std::runtime_error("waitpid failed for the server " + std::to_string(pid_) + ": " +
                                     std::strerror(errno));
        }
        status_ = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        pid_    = -1;
        return true;
    }

    /// Reserves a port in the range assigned to the tests, from ECF_TEST_PERSONA_PORT_BASE (1000 ports)
    static ecf::test::scaffold::Port reserve_port() {
        const char* base = std::getenv("ECF_TEST_PERSONA_PORT_BASE");
        if (base == nullptr) {
            throw std::runtime_error(
                "ECF_TEST_PERSONA_PORT_BASE is not defined (it is set by the CMake test definition)");
        }
        const auto first = static_cast<ecf::test::scaffold::Port::port_t>(std::stoul(base));
        for (auto candidate = first; candidate < first + 1000; ++candidate) {
            if (auto found = ecf::test::scaffold::SpecificPortValue::attempt_to_lock_port(candidate); found) {
                return ecf::test::scaffold::Port{found->first, std::move(found->second)};
            }
        }
        throw std::runtime_error("No free port in the range " + std::to_string(first) + "-" +
                                 std::to_string(first + 999));
    }

    AccountDirectory home_;
    ecf::test::scaffold::Host host_;
    ecf::test::scaffold::Port port_;
    fs::path error_file_;
    fs::path output_file_;
    pid_t pid_ = -1;
    std::optional<int> status_;
};

} // namespace ecf::test::persona

#endif // defined(__linux__)
