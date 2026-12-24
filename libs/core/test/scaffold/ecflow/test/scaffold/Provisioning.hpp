// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <list>
#include <memory>
#include <optional>
#include <random>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <variant>
#include <vector>

#include <sys/param.h>

#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/core/ecflow_source_build_dir.h"
#include "ecflow/core/ecflow_version.h"
#include "ecflow/test/scaffold/EcfPortLock.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Process.hpp"

namespace ecf::test::scaffold {

/**
 * The following classes help to provision the test environment, by handling
 * the automatic creation and cleanup of test artifacts (e.g. files and
 * environment variables).
 */

///
/// @brief Applies a value to an environment variable, restoring the previous value on destruction.
///
/// Environment variables are process-wide, and a test binary runs every case in a single process. A
/// variable left modified therefore leaks into whichever case runs next, making that case depend on the
/// order in which the suites happen to be registered. Restoring the previous value, rather than merely
/// clearing the variable, confines the modification to the scope that made it.
///
class WithTestEnvironmentVariable {
public:
    ///
    /// @brief Applies the given value to the given variable, for the lifetime of the instance.
    ///
    /// @param[in] variable The environment variable to modify
    /// @param[in] value The value to apply
    ///
    WithTestEnvironmentVariable(std::string variable, const std::string& value)
        : variable_(std::move(variable)),
          previous_(fetch(variable_)) {
        setenv(variable_.c_str(), value.c_str(), 1);
    }

    WithTestEnvironmentVariable(const WithTestEnvironmentVariable&)            = delete;
    WithTestEnvironmentVariable& operator=(const WithTestEnvironmentVariable&) = delete;

    ~WithTestEnvironmentVariable() { restore(variable_, previous_); }

protected:
    ///
    /// @brief Provides the current value of the given environment variable, if it is defined.
    ///
    /// @param[in] variable The environment variable to read
    /// @return The current value, or an empty optional when the variable is not defined
    ///
    static std::optional<std::string> fetch(const std::string& variable) {
        const char* value = getenv(variable.c_str());
        return (value == nullptr) ? std::nullopt : std::optional<std::string>{value};
    }

    ///
    /// @brief Restores the given environment variable to the given value, clearing it when none is given.
    ///
    /// @param[in] variable The environment variable to restore
    /// @param[in] value The value to restore; when empty, the variable is cleared instead
    ///
    static void restore(const std::string& variable, const std::optional<std::string>& value) {
        if (value) {
            setenv(variable.c_str(), value.value().c_str(), 1);
        }
        else {
            unsetenv(variable.c_str());
        }
    }

    explicit WithTestEnvironmentVariable(std::string variable)
        : variable_(std::move(variable)),
          previous_(fetch(variable_)) {}

    /// @brief Provides the name of the environment variable being managed.
    const std::string& variable() const { return variable_; }

private:
    std::string variable_;
    std::optional<std::string> previous_;
};

///
/// @brief Clears an environment variable, restoring the previous value on destruction.
///
/// This is the counterpart of WithTestEnvironmentVariable, for a test whose outcome must not depend on a
/// variable that the environment launching the tests happens to define.
///
class WithoutTestEnvironmentVariable : public WithTestEnvironmentVariable {
public:
    ///
    /// @brief Clears the given variable, for the lifetime of the instance.
    ///
    /// @param[in] variable The environment variable to clear
    ///
    explicit WithoutTestEnvironmentVariable(std::string variable)
        : WithTestEnvironmentVariable(std::move(variable)) {
        unsetenv(this->variable().c_str());
    }
};

///
/// @brief Lists ECF_PASSWD and ECF_CUSTOM_PASSWD, in this order, where they hold an empty value.
///
/// An empty value of either variable tells a client to use no password file, while a server refuses to start
/// with it; a test therefore starts its servers without the variables listed here.
///
/// @return The names of the variables that are defined with an empty value
///
inline std::vector<std::string> empty_password_file_variables() {
    std::vector<std::string> variables;
    for (const auto* variable : {"ECF_PASSWD", "ECF_CUSTOM_PASSWD"}) {
        if (const char* value = getenv(variable); value != nullptr && *value == '\0') {
            variables.emplace_back(variable);
        }
    }
    return variables;
}

///
/// @brief Describes the command that starts a program, as an executable and its arguments.
///
struct Command
{
    fs::path executable;
    std::vector<std::string> arguments;
};

///
/// @brief Provides the command that starts a server through /usr/bin/env, with changes to its environment.
///
/// This is the shared part of the commands that start a server; a test uses one of them instead.
///
/// @note On macOS, System Integrity Protection removes the DYLD_* variables from the environment of /usr/bin/env; the
///       servers of the tests find their libraries through their run-time search path, and need no such variable.
/// @note The path of the server must not contain '=', in any of its directories or in its name, since /usr/bin/env
///       takes such a path for a variable, and runs the first argument of the server instead. For example:
///       - accepted: /work/build/bin/ecflow_server
///       - NOT accepted: /work/build=debug/bin/ecflow_server, which fails with "env: --port: No such file or directory"
///
/// @param[in] server The server executable; its path must not contain '='
/// @param[in] arguments The arguments of the server
/// @param[in] removed The names of the variables removed from the environment of the server
/// @param[in] assignments The variables set for the server, each one as NAME=VALUE
/// @return The command, run by /usr/bin/env with one option -u per variable removed
///
inline Command server_command_through_env(const fs::path& server,
                                          const std::vector<std::string>& arguments,
                                          const std::vector<std::string>& removed,
                                          const std::vector<std::string>& assignments) {
    Command command{fs::path{"/usr/bin/env"}, {}};
    for (const auto& variable : removed) {
        command.arguments.emplace_back("-u");
        command.arguments.push_back(variable);
    }
    command.arguments.insert(command.arguments.end(), assignments.begin(), assignments.end());
    command.arguments.push_back(server.string());
    command.arguments.insert(command.arguments.end(), arguments.begin(), arguments.end());
    return command;
}

///
/// @brief Provides the command that starts a server without the empty password file variables.
///
/// The variables are removed from the environment of the server only, through /usr/bin/env, which replaces itself
/// with the server; the environment of the test process, possibly read by another thread, is never changed. The notes
/// of server_command_through_env() apply.
///
/// @param[in] server The server executable
/// @param[in] arguments The arguments of the server
/// @return The command unchanged when no variable holds an empty value; otherwise, the command run by /usr/bin/env
///         with one option -u per variable holding an empty value
///
inline Command server_command_without_empty_password_file_variables(const fs::path& server,
                                                                    const std::vector<std::string>& arguments) {
    const auto variables = empty_password_file_variables();
    if (variables.empty()) {
        return Command{server, arguments};
    }
    return server_command_through_env(server, arguments, variables, {});
}

///
/// @brief Provides the command that starts a server without the empty password file variables, with a given HOME.
///
/// A client that runs inside the server, such as the client of a mirror, reads the default password files under HOME
/// while the password file variables are undefined. A HOME owned by the test keeps the password files of the account
/// running the test out of the server.
///
/// The HOME of the server is expected to be a directory owned by the test. For example:
/// - accepted: /work/data/test_1
/// - accepted: data/test_1, made absolute from the current directory of the test process
/// - accepted: /work/build=debug/data/test 1, since '=' and spaces are valid in the value of a variable
/// - NOT accepted: an empty path, which throws
/// - NOT to be used, although not detected: the HOME of the account running the test, whose files the server would read
///
/// The environment of the test process is never changed. The notes of server_command_through_env() apply; in
/// particular, '=' is valid in the path of HOME, but not in the path of the server.
///
/// @param[in] server The server executable; its path must not contain '='
/// @param[in] arguments The arguments of the server
/// @param[in] home The HOME of the server; made absolute, since a client ignores a relative HOME
/// @return The command, always run by /usr/bin/env
/// @throws std::invalid_argument if the given HOME is empty.
///
inline Command
server_command_with_home(const fs::path& server, const std::vector<std::string>& arguments, const fs::path& home) {
    if (home.empty()) {
        throw std::invalid_argument("server_command_with_home: the HOME of the server is empty");
    }
    return server_command_through_env(
        server, arguments, empty_password_file_variables(), {"HOME=" + fs::absolute(home).string()});
}

///
/// @brief Clears ECF_PASSWD and ECF_CUSTOM_PASSWD while they hold an empty value, restoring them on destruction.
///
/// This is for a test that builds the server environment in its own process; a test that starts a server process
/// uses server_command_without_empty_password_file_variables() instead. The guard changes the environment of the whole
/// process: no other thread reads the environment while it is constructed or destroyed, and no client runs in the
/// process while it is alive, since such a client would find the variables undefined.
///
class WithoutEmptyPasswordFileVariables {
public:
    ///
    /// @brief Clears each of ECF_PASSWD and ECF_CUSTOM_PASSWD that holds an empty value, for the lifetime of the
    ///        instance; a variable that is not defined, or that names a file, is left as it is.
    ///
    WithoutEmptyPasswordFileVariables() {
        for (const auto& variable : empty_password_file_variables()) {
            cleared_.emplace_back(variable);
        }
    }

private:
    std::list<WithoutTestEnvironmentVariable> cleared_;
};

class NamedTestFile {
public:
    explicit NamedTestFile(const std::string& name)
        : name_{name} {}

    constexpr const fs::path& path() const { return name_; }

private:
    fs::path name_;
};

class AutomaticTestFile {
public:
    AutomaticTestFile()
        : random_name_{randomized_name_n(MAX_CHARS)} {}
    explicit AutomaticTestFile(const std::string& name)
        : random_name_{suffixed_name_n(name, MAX_CHARS)} {}

    constexpr const fs::path& path() const { return random_name_; }

private:
    fs::path random_name_;

    static constexpr size_t MIN_CHARS = 8;
    static constexpr size_t MAX_CHARS = 24;

    static std::string randomized_name_n(size_t n) {
        assert(n >= MIN_CHARS);
        return random_n(n);
    }

    static std::string suffixed_name_n(const std::string& name, size_t n) {
        assert(name.size() > 0);
        assert(n >= MIN_CHARS);
        return name + "." + random_n(n);
    }

    static std::string random_n(size_t n) {
        std::random_device device;
        std::mt19937 generator(device());
        std::uniform_int_distribution<int> distribution(0, charset.size() - 1);

        auto random = [&]() -> char { return charset[distribution(generator) % charset.size()]; };

        fs::path::string_type str(n, 0);
        std::generate_n(str.begin(), n, random);
        return str;
    }

    static constexpr std::array charset = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B',
                                           'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N',
                                           'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z'};
};

class WithTestFile {
public:
    template <typename TestName>
    explicit WithTestFile(const TestName& location, const std::string& content = "This is a dummy test file.\n")
        : location_{location.path()} {
        // Caution: We assume that existing test files can be overwritten

        {
            std::ofstream os(location_.string(), std::ios::out | std::ios::trunc);
            os << content;
        }

        // Now that the file actually exists, we update the location to the canonical path
        location_ = fs::canonical(location_);
    }

    explicit WithTestFile()
        : WithTestFile(AutomaticTestFile{}) {}

    WithTestFile(const WithTestFile&)                = default;
    WithTestFile& operator=(const WithTestFile&)     = default;
    WithTestFile(WithTestFile&&) noexcept            = default;
    WithTestFile& operator=(WithTestFile&&) noexcept = default;

    ~WithTestFile() { fs::remove(location_); }

    const fs::path& path() const { return location_; }

private:
    fs::path location_;
    std::string content_;
};

inline std::string pretty_print_path(const fs::path& path) {
    auto canonical  = fs::canonical(path);
    std::string in  = canonical.string();
    std::string fst = std::regex_replace(in, std::regex(CMAKE_ECFLOW_BUILD_DIR()), "/~~~build~~~");
    std::string snd = std::regex_replace(fst, std::regex(CMAKE_ECFLOW_SOURCE_DIR()), "/~~~source~~~");
    return snd;
}

class Directory {
public:
    explicit Directory(fs::path location)
        : location_{std::move(location)} {
        ECF_TEST_DBG("Created working directory at: " + location_.string());
    }

    Directory(const Directory&)            = delete;
    Directory& operator=(const Directory&) = delete;
    Directory(Directory&&)                 = delete;
    Directory& operator=(Directory&&)      = delete;

    ~Directory() {
        fs::remove_all(location_);
        ECF_TEST_DBG("Removed working directory at: " + location_.string());
    }

    [[nodiscard]] const fs::path& path() const { return location_; }

private:
    fs::path location_;
};

class MakeDirectory {
public:
    struct Information
    {
    private:
        static std::string get_compiler() {
#if defined(_AIX)
            return "aix";
#elif defined(HPUX)
            return "hpux";
#elif defined(__clang__)
            return "clang";
#elif defined(__INTEL_COMPILER)
            return "intel";
#elif defined(_CRAYC)
            return "cray";
#elif defined(__GNUC__)
            return "gnu";
#else
            return "unknown";
#endif
        };

        static std::string get_architecture() {
#if defined(__x86_64__) || defined(_M_X64)
            return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
            return "aarch64";
#else
            return "unknown";
#endif
        }

        static std::string get_build_type() {
            auto type = CMAKE_ECFLOW_BUILD_TYPE();
            std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return std::tolower(c); });
            return type;
        }

        static std::string get_test_name() {
            return std::string{boost::unit_test::framework::current_test_case().p_name};
        }

        static std::string get_pid() {
            auto pid = getpid();
            return std::to_string(pid);
        }

        // A directory removed and created again under the same name can leave getcwd() failing on some file
        // systems (e.g. the virtiofs bind mounts of Docker Desktop on macOS), so no name is ever reused.
        static std::string get_sequence_number() {
            static std::atomic<unsigned long> counter{0};
            return std::to_string(counter++);
        }

    public:
        ///
        /// @brief Generates the relative path of a new test working directory.
        ///
        /// The path combines the build type, compiler, architecture, current test name, process ID, and a sequence
        /// number incremented at every call, so that each directory created by a process has its own name.
        ///
        /// @return The path, relative to the current working directory.
        ///
        static std::string generate_relative_path() {
            const std::string compiler     = get_compiler();
            const std::string architecture = get_architecture();
            const std::string build_type   = get_build_type();
            const std::string test_name    = get_test_name();
            const std::string pid          = get_pid();
            const std::string sequence     = get_sequence_number();

            return "data/ECF_HOME__b_" + build_type + "__c_" + compiler + "__a_" + architecture + "__t_" + test_name +
                   "__p_" + pid + "__n_" + sequence + "__";
        }
    };

    MakeDirectory()
        : location_{make_working_directory()} {}

    Directory create() const {
        // ensure the directory exists
        fs::create_directories(location_);
        assert(fs::exists(location_));
        assert(fs::is_directory(location_));
        return Directory{location_};
    }

    MakeDirectory(const MakeDirectory&)            = delete;
    MakeDirectory& operator=(const MakeDirectory&) = delete;
    MakeDirectory(MakeDirectory&&)                 = delete;
    MakeDirectory& operator=(MakeDirectory&&)      = delete;

    ~MakeDirectory() = default;

private:
    static fs::path make_working_directory() {
        auto base_path = fs::current_path();
        return base_path / Information::generate_relative_path();
    }

    fs::path location_;
};

class EnvironmentVariable {
public:
    EnvironmentVariable(std::string name, std::string value)
        : name_{std::move(name)},
          value_{std::move(value)} {
        ECF_TEST_DBG("Setting environment variable: " << name_ << "=" << value_);
        setenv(name_.c_str(), value_.c_str(), true);
    }

    EnvironmentVariable(const EnvironmentVariable&)                = delete;
    EnvironmentVariable& operator=(const EnvironmentVariable&)     = delete;
    EnvironmentVariable(EnvironmentVariable&&) noexcept            = delete;
    EnvironmentVariable& operator=(EnvironmentVariable&&) noexcept = delete;

    [[nodiscard]] std::string name() const { return name_; }
    [[nodiscard]] std::string value() const { return value_; }

    ~EnvironmentVariable() {
        ECF_TEST_DBG("Unsetting environment variable: " << name_);
        unsetenv(name_.c_str());
    }

    static std::optional<std::string> get_environment_variable(const std::string& name) {
        ECF_TEST_DBG("Getting environment variable: " << name);
        char* value = getenv(name.c_str());
        if (value == nullptr) {
            return std::nullopt;
        }
        return std::string{value};
    }

private:
    std::string name_;
    std::string value_;
};

class MakeEnvironmentVariable {
public:
    struct InvalidVariableName : public std::runtime_error
    {
        explicit InvalidVariableName(std::string message)
            : std::runtime_error(message) {}
    };

    MakeEnvironmentVariable()
        : name_{},
          value_{} {}

    MakeEnvironmentVariable(const MakeEnvironmentVariable&)                = delete;
    MakeEnvironmentVariable& operator=(const MakeEnvironmentVariable&)     = delete;
    MakeEnvironmentVariable(MakeEnvironmentVariable&&) noexcept            = delete;
    MakeEnvironmentVariable& operator=(MakeEnvironmentVariable&&) noexcept = delete;

    ~MakeEnvironmentVariable() = default;

    MakeEnvironmentVariable& with(const std::string& name, const std::string& value) {
        name_  = name;
        value_ = value;
        return *this;
    }

    [[nodiscard]] EnvironmentVariable create() const {
        if (name_.empty()) {
            throw InvalidVariableName("Environment variable name cannot be empty");
        }
        return EnvironmentVariable{name_, value_};
    }

private:
    std::string name_;
    std::string value_;
};

class SpecificFileLocation {
public:
    explicit SpecificFileLocation(const std::string& name, const Directory& cwd)
        : SpecificFileLocation(name, cwd.path()) {}

    explicit SpecificFileLocation(const std::string& name, const fs::path& location)
        : path_{location / name} {}

    constexpr const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class AutomaticFileLocation {
public:
    explicit AutomaticFileLocation(const fs::path& location = fs::current_path())
        : path_{location / randomized_name_n(MAX_CHARS)} {}
    explicit AutomaticFileLocation(const std::string& name, const fs::path& location = fs::current_path())
        : path_{location / suffixed_name_n(name, MAX_CHARS)} {}

    constexpr const fs::path& path() const { return path_; }

private:
    fs::path path_;

    static constexpr size_t MIN_CHARS = 8;
    static constexpr size_t MAX_CHARS = 24;

    static std::string randomized_name_n(size_t n) {
        assert(n >= MIN_CHARS);
        return random_n(n);
    }

    static std::string suffixed_name_n(const std::string& name, size_t n) {
        assert(name.size() > 0);
        assert(n >= MIN_CHARS);
        return name + "." + random_n(n);
    }

    static std::string random_n(size_t n) {
        std::random_device device;
        std::mt19937 generator(device());
        std::uniform_int_distribution<int> distribution(0, charset.size() - 1);

        auto random = [&]() -> char { return charset[distribution(generator) % charset.size()]; };

        fs::path::string_type str(n, 0);
        std::generate_n(str.begin(), n, random);
        return str;
    }

    static constexpr std::array charset = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B',
                                           'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N',
                                           'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z'};
};

class File {
public:
    explicit File(fs::path location)
        : location_{std::move(location)} {
        assert(fs::exists(location_));
        assert(fs::is_regular_file(location_));
        ECF_TEST_DBG("Created file: " << location_);
    }

    File(const File&)                = delete;
    File& operator=(const File&)     = delete;
    File(File&&) noexcept            = default;
    File& operator=(File&&) noexcept = default;

    ~File() {
        fs::remove(location_);
        ECF_TEST_DBG("Removed file: " << location_.string());
    }

    [[nodiscard]] const fs::path& path() const { return location_; }
    [[nodiscard]] fs::path filename() const { return location_.filename(); }

private:
    fs::path location_;
};

class MakeTestFile {
public:
    explicit MakeTestFile()
        : location_{},
          content_{} {}

    MakeTestFile(const MakeTestFile&)                = delete;
    MakeTestFile& operator=(const MakeTestFile&)     = delete;
    MakeTestFile(MakeTestFile&&) noexcept            = delete;
    MakeTestFile& operator=(MakeTestFile&&) noexcept = delete;

    ~MakeTestFile() = default;

    MakeTestFile& with(const SpecificFileLocation& location) {
        location_ = location.path();
        return *this;
    }

    MakeTestFile& with(const AutomaticFileLocation& location) {
        location_ = location.path();
        return *this;
    }

    MakeTestFile& with(const char* content) {
        content_ = content;
        return *this;
    }

    MakeTestFile& with(const std::string& content) {
        content_ = content;
        return *this;
    }

    template <typename Content>
    MakeTestFile& with(const Content& content) {
        content_ = content.data();
        return *this;
    }

    [[nodiscard]] File create() const {
        { // Caution: We assume that existing test files can be overwritten
            std::ofstream os(location_.string(), std::ios::out | std::ios::trunc);
            os << content_;
        }

        // Now that the file actually exists, we update the location to the canonical path
        auto actual_location = fs::canonical(location_);

        return File{actual_location};
    }

    const fs::path& path() const { return location_; }

private:
    fs::path location_;
    std::string content_;
};

struct User
{
    std::string username;
    std::string password;
    std::string permission;

    bool can_read() const { return permission.find("r") != std::string::npos; }
    bool can_write() const { return permission.find("w") != std::string::npos; }
};

struct Host
{
    using host_t = std::string;

    Host() = default;
    Host(host_t host)
        : host_{host} {
        if (host_.empty()) {
            throw std::runtime_error("host name cannot be empty\n");
        }

        if (host_ == default_host) {
            host_ = resolve_hostname();
        }
    }

    Host(const Host&)                = default;
    Host& operator=(const Host&)     = default;
    Host(Host&&) noexcept            = default;
    Host& operator=(Host&&) noexcept = default;

    ~Host() = default;

    [[nodiscard]] bool is_valid() const { return !host_.empty(); }

    [[nodiscard]] const host_t& value() const { return host_; }

    static inline const host_t default_host = "localhost";

    friend bool operator==(const Host& lhs, const Host& rhs) { return lhs.host_ == rhs.host_; }
    friend bool operator!=(const Host& lhs, const Host& rhs) { return !(lhs == rhs); }

    friend std::ostream& operator<<(std::ostream& os, const Host& host) { return os << host.host_; }

    static std::string resolve_hostname() {
        std::array<char, 255> buffer;
        if (gethostname(buffer.data(), buffer.size()) != -1) {
            return buffer.data();
        }
        else {
            throw std::runtime_error("could not get host name\n");
        }
    }

private:
    host_t host_{default_host};
};

struct Port
{
    using port_t     = uint32_t;
    using location_t = fs::path;

    Port(port_t port, LockFile&& lock)
        : port_{port},
          lock_{std::move(lock)} {}

    Port(const Port&)                = delete;
    Port& operator=(const Port&)     = delete;
    Port(Port&&) noexcept            = delete;
    Port& operator=(Port&&) noexcept = delete;

    ~Port() { ECF_TEST_DBG("Port " << port_ << " is unlocked, lock file removed from " << lock_.path()); }

    [[nodiscard]] port_t value() const { return port_; }

    [[nodiscard]] location_t lock_location() const { return lock_.path(); }

    static constexpr port_t default_port = 3141;
    static constexpr port_t maximum_port = 65535;

    friend bool operator==(const Port& lhs, const Port& rhs) { return lhs.port_ == rhs.port_; }
    friend bool operator!=(const Port& lhs, const Port& rhs) { return !(lhs == rhs); }

    friend std::ostream& operator<<(std::ostream& os, const Port& port) { return os << port.port_; }

private:
    port_t port_;
    LockFile lock_;
};

struct PasswordsFile
{
    template <typename... Entry>
    PasswordsFile(const Host& host, const Port& port, const Entry&... entries)
        : content_{} {
        content_ += ECFLOW_VERSION;
        content_ += "\n";
        auto print = [this, host, &port](auto& user) {
            content_ += user.username;
            content_ += " ";
            content_ += host.value();
            content_ += " ";
            content_ += std::to_string(port.value());
            content_ += " ";
            content_ += user.password;
            content_ += "\n";
        };
        (print(entries), ...);
    }

    const std::string& data() const { return content_; }

private:
    std::string content_;
};

struct WhitelistFile
{
    template <typename... Entry>
    WhitelistFile(Entry... entries)
        : content_{} {
        content_ += ECFLOW_VERSION;
        content_ += "\n";
        auto print = [this](auto& user) {
            content_ += user.can_write() ? "" : "-";
            content_ += user.username;
            content_ += "\n";
        };
        (print(entries), ...);
    }

    const std::string& data() const { return content_; }

private:
    std::string content_;
};

struct ServerEnvironmentFile
{
    template <typename... Entry>
    ServerEnvironmentFile(Entry... entries)
        : content_{} {
        content_ += "\n";
        auto print = [this](auto& entry) {
            auto [variable, value] = entry;
            content_ += variable;
            content_ += "=";
            content_ += value;
            content_ += "\n";
        };
        (print(entries), ...);
    }

    const std::string& data() const { return content_; }

private:
    std::string content_;
};

class MakeHost {
public:
    MakeHost() = default;

    MakeHost(const MakeHost&)                = delete;
    MakeHost& operator=(const MakeHost&)     = delete;
    MakeHost(MakeHost&&) noexcept            = delete;
    MakeHost& operator=(MakeHost&&) noexcept = delete;

    ~MakeHost() = default;

    MakeHost& with(const Host::host_t name) {
        host_ = name;
        return *this;
    }

    [[nodiscard]] Host create() const { return Host{host_}; }

private:
    Host::host_t host_{Host::default_host};
};

///
/// @brief Identifies the transport protocol whose port number a reservation probes.
///
/// TCP and UDP port numbers are independent, so a reservation must probe the port of the transport the
/// reserved server actually binds. The lock file, however, is shared by both transports: one port number
/// is never handed out twice, whichever transports are involved.
///
enum class Transport { TCP, UDP };

///
/// @brief Reserves one given port number, probing the port of the given transport.
///
struct SpecificPortValue
{
    using port_t = Port::port_t;

    explicit SpecificPortValue(port_t port = Port::default_port, Transport transport = Transport::TCP)
        : base_port{port},
          transport{transport} {}

    port_t base_port;
    Transport transport;

    ///
    /// @brief Locks the given port number and confirms that the port of the given transport can be bound.
    ///
    /// @param[in] port The port number to reserve
    /// @param[in] transport The transport whose port is probed
    /// @return The port and its lock, or std::nullopt when the port is locked by another test or already bound
    ///
    static std::optional<std::pair<port_t, LockFile>> attempt_to_lock_port(port_t port,
                                                                           Transport transport = Transport::TCP) {
        // attempt to create 'lock' file
        if (auto lock = LockFile::make_lock(LockFile::port_lock_path(std::to_string(port))); lock.has_value()) {
            // The lock is taken before probing, so that no other test process can claim the port in between;
            // a port that is bound by some unrelated process is rejected (releasing its lock file)
            if (!is_free(port, transport)) {
                ECF_TEST_DBG("Port " << port << " is locked, but already in use");
                return std::nullopt;
            }
            return std::make_pair(port, std::move(lock.value()));
        }

        return std::nullopt;
    }

private:
    static bool is_free(port_t port, Transport transport) {
        auto number = static_cast<unsigned short>(port);
        return transport == Transport::UDP ? EcfPortLock::is_udp_port_free(number)
                                           : EcfPortLock::is_tcp_port_free(number);
    }
};

///
/// @brief Reserves the first available port number at or above a given one, probing the given transport.
///
struct AutomaticPortValue
{
    using port_t = Port::port_t;

    explicit AutomaticPortValue(port_t port = Port::default_port, Transport transport = Transport::TCP)
        : base_port{port},
          transport{transport} {}

    port_t base_port;
    Transport transport;

    ///
    /// @brief Locks the first port number, from the given one upwards, whose port of the given transport is free.
    ///
    /// @param[in] port The first port number considered
    /// @param[in] transport The transport whose port is probed
    /// @return The port and its lock, or std::nullopt when no port up to Port::maximum_port can be reserved
    ///
    static std::optional<std::pair<port_t, LockFile>> attempt_to_lock_port(port_t port,
                                                                           Transport transport = Transport::TCP) {

        for (port_t current = port; current <= Port::maximum_port; ++current) {
            if (auto found = SpecificPortValue::attempt_to_lock_port(current, transport); found.has_value()) {
                return found;
            }
        }

        return std::nullopt;
    }
};

class MakePort {
public:
    class UnableToLockPort : public std::runtime_error {
    public:
        explicit UnableToLockPort(std::string msg)
            : std::runtime_error(std::move(msg)) {}
    };

    class NoLockCurrentlyAvailable : public std::runtime_error {
    public:
        explicit NoLockCurrentlyAvailable(std::string msg)
            : std::runtime_error(std::move(msg)) {}
    };

    using location_t = fs::path;

    MakePort()
        : strategy_{SpecificPortValue{}} {}

    MakePort(const MakePort&)                = delete;
    MakePort& operator=(const MakePort&)     = delete;
    MakePort(MakePort&&) noexcept            = delete;
    MakePort& operator=(MakePort&&) noexcept = delete;

    ~MakePort() = default;

    template <typename Strategy>
    MakePort& with(Strategy strategy) {
        strategy_ = strategy;
        return *this;
    }

    [[nodiscard]] Port create() const {
        return std::visit(
            [](auto&& strategy) {
                // attempt to lock port (i.e. create the lock file)
                using Strategy = std::decay_t<decltype(strategy)>;
                if (auto found = Strategy::attempt_to_lock_port(strategy.base_port, strategy.transport);
                    found.has_value()) {
                    auto port_ = found.value().first;
                    auto lock_ = std::move(found.value().second);
                    ECF_TEST_DBG("Port " << port_ << " is locked, lock file created at " << lock_.path());
                    return Port{port_, std::move(lock_)};
                }
                else {
                    throw UnableToLockPort("Failed to find an available port");
                };
            },
            strategy_);
    }

    ///
    /// @brief Reserves a port, as create(), and returns it with heap ownership.
    ///
    /// Port is neither copyable nor movable, so a reservation that must outlive the scope that made it (for example,
    /// one held by a static or by a fixture member created later) is obtained this way.
    ///
    /// @return The reserved Port, released when the pointer is destroyed
    /// @throws UnableToLockPort if no port can be reserved
    ///
    [[nodiscard]] std::unique_ptr<Port> create_owned() const {
        // std::make_unique would forward the Port prvalue to a (deleted) move constructor; direct initialisation
        // from the prvalue elides it
        return std::unique_ptr<Port>(new Port(create())); // NOLINT(modernize-make-unique)
    }

    std::variant<SpecificPortValue, AutomaticPortValue> strategy_;
};

template <typename V, typename E = std::string>
class Outcome {

    struct Error
    {
        E reason_;
    };

public:
    using value_t = V;
    using error_t = E;

    Outcome() = delete;

    Outcome(const Outcome&)            = default;
    Outcome& operator=(const Outcome&) = default;
    Outcome(Outcome&&)                 = default;
    Outcome& operator=(Outcome&&)      = default;

private:
    explicit Outcome(const V& value)
        : success_{true},
          data_{value} {}
    explicit Outcome(V&& value)
        : success_{true},
          data_{std::move(value)} {}
    explicit Outcome(const Error& error)
        : success_{false},
          data_{error} {}

public:
    ~Outcome() = default;

    static Outcome success(const V& value) { return Outcome(value); }
    static Outcome success(V&& value) { return Outcome(std::move(value)); }
    static Outcome failure(const E& error) { return Outcome{Error{error}}; }

    [[nodiscard]] bool ok() const { return success_; }
    [[nodiscard]] value_t get() { return std::move(std::get<value_t>(data_)); }
    [[nodiscard]] const value_t& value() const { return std::get<value_t>(data_); }
    [[nodiscard]] const error_t& reason() const { return std::get<Error>(data_).reason_; }

private:
    bool success_;
    std::variant<V, Error> data_;
};

struct Client
{
    int exit_code;
    std::string stdout_buffer;
    std::string stderr_buffer;

    bool stdout_contains(const std::string& expected) const {
        return stdout_buffer.find(expected) != std::string::npos;
    }
    bool stdout_contains(const std::regex& expected) const {
        std::smatch match;
        std::regex_search(stdout_buffer, match, expected);
        return !match.empty();
    }
};

class RunClient {
public:
    using host_t = Host;
    using port_t = Port;

    struct CommandHelp
    {
        static constexpr bool contacts_server = false;

        std::vector<std::string> options() const { return {"--help"}; }
    };

    struct CommandVersion
    {
        static constexpr bool contacts_server = false;

        std::vector<std::string> options() const { return {"--version"}; }
    };

    struct CommandPing
    {
        static constexpr bool contacts_server = true;

        std::vector<std::string> options() const { return {"--ping", "-d"}; }
    };

    struct CommandGet
    {
        static constexpr bool contacts_server = true;

        std::vector<std::string> options() const { return {"--get"}; }
    };

    struct CommandNews
    {
        static constexpr bool contacts_server = true;

        std::vector<std::string> options() const { return {"--news", "0", "0", "0"}; }
    };

    struct CommandGetState
    {
        static constexpr bool contacts_server = true;

        std::vector<std::string> options() const { return {"--get_state"}; }
    };

    struct CommandLoad
    {
        static constexpr bool contacts_server = true;

        explicit CommandLoad(fs::path defs)
            : defs_{defs} {}

        std::vector<std::string> options() const { return {"--load", defs_.string(), "-d"}; }

        fs::path defs_;
    };

    struct CommandReplace
    {
        static constexpr bool contacts_server = true;

        explicit CommandReplace(fs::path defs, std::string node)
            : defs_{defs},
              node_{std::move(node)} {}

        std::vector<std::string> options() const { return {"--replace", node_, defs_.string()}; }

        fs::path defs_;
        std::string node_;
    };

    struct CommandDelete
    {
        static constexpr bool contacts_server = true;

        explicit CommandDelete(std::string path)
            : path_{path} {}

        std::vector<std::string> options() const { return {"--delete", "force", "yes", path_}; }

        std::string path_;
    };

    struct CommandAlterAddInlimit
    {
        static constexpr bool contacts_server = true;

        explicit CommandAlterAddInlimit(std::string limit_path, std::string inlimit_value, std::string node_path)
            : limit_path_{std::move(limit_path)},
              inlimit_value_{std::move(inlimit_value)},
              node_path_{std::move(node_path)} {}

        std::vector<std::string> options() const {
            return {"--alter", "add", "inlimit", limit_path_, inlimit_value_, node_path_};
        }

        std::string limit_path_;
        std::string inlimit_value_;
        std::string node_path_;
    };

    struct CommandAlterDeleteInlimit
    {
        static constexpr bool contacts_server = true;

        explicit CommandAlterDeleteInlimit(std::string node_path)
            : node_path_{std::move(node_path)},
              inlimit_name_{} {}
        explicit CommandAlterDeleteInlimit(std::string inlimit_name, std::string node_path)
            : node_path_{std::move(node_path)},
              inlimit_name_{inlimit_name} {}

        std::vector<std::string> options() const {
            if (inlimit_name_) {
                return {"--alter", "delete", "inlimit", inlimit_name_.value(), node_path_};
            }
            else {
                return {"--alter", "delete", "inlimit", node_path_};
            }
        }

        std::string node_path_;
        std::optional<std::string> inlimit_name_;
    };

    struct CommandAlterUpdateLabel
    {
        static constexpr bool contacts_server = true;

        explicit CommandAlterUpdateLabel(std::string path, std::string label, std::string value)
            : path_{path},
              label_{label},
              value_{value} {}

        std::vector<std::string> options() const { return {"--alter", "change", "label", label_, value_, path_}; }

        std::string path_;
        std::string label_;
        std::string value_;
    };

    struct CommandReloadWhitelist
    {
        static constexpr bool contacts_server = true;

        explicit CommandReloadWhitelist() {}

        std::vector<std::string> options() const { return {"--reloadwsfile"}; }
    };

    explicit RunClient()
        : host_{nullptr},
          port_{nullptr},
          user_{nullptr},
          cwd_{nullptr} {};

    RunClient(const RunClient&)            = delete;
    RunClient& operator=(const RunClient&) = delete;
    RunClient(RunClient&&)                 = delete;
    RunClient& operator=(RunClient&&)      = delete;

    ~RunClient() = default;

    RunClient& with(const Host& host) {
        host_ = &host;
        return *this;
    }

    RunClient& with(const Port& port) {
        port_ = &port;
        return *this;
    }

    RunClient& with(const User& user) {
        user_ = &user;
        return *this;
    }

    RunClient& with(const Directory& cwd) {
        cwd_ = &cwd;
        return *this;
    }

    template <typename Command>
    Outcome<Client> execute(const Command& command) {
        return launch_ecflow_client(host_, port_, user_, cwd_, command);
    }

private:
    static fs::path find_ecflow_client_path() { return fs::path{CMAKE_ECFLOW_BUILD_DIR()} / "bin" / "ecflow_client"; }

    template <typename Command>
    static Outcome<Client> launch_ecflow_client(const Host* host,
                                                const Port* port,
                                                const User* user,
                                                const Directory* cwd,
                                                const Command& command) {
        if constexpr (Command::contacts_server) {
            BOOST_REQUIRE_MESSAGE(host != nullptr, "The server host is non-null");
            BOOST_REQUIRE_MESSAGE(port != nullptr, "The server port is non-null");
            BOOST_REQUIRE_MESSAGE(cwd != nullptr, "The working directory is non-null");
        }

        auto client_path = find_ecflow_client_path();

        BOOST_REQUIRE_MESSAGE(!client_path.empty(), "The ecflow client path is non-empty");
        BOOST_REQUIRE_MESSAGE(fs::exists(client_path), "The ecflow client executable exist at " << client_path);

        // Reserved up front, and the command options inserted at once: growing the vector one element at a time
        // made GCC 15 (-O2) report a false -Wfree-nonheap-object in its inlined destructor
        const auto command_options = command.options();
        auto options               = std::vector<std::string>{};
        options.reserve((host != nullptr ? 2 : 0) + (port != nullptr ? 2 : 0) + (user != nullptr ? 4 : 0) +
                        command_options.size());
        if (host != nullptr) {
            options.push_back("--host");
            options.push_back(host->value());
        }
        if (port != nullptr) {
            options.push_back("--port");
            options.push_back(std::to_string(port->value()));
        }
        if (user != nullptr) {
            options.push_back("--user");
            options.push_back(user->username);
            options.push_back("--password");
            options.push_back(user->password);
        }
        options.insert(options.end(), command_options.begin(), command_options.end());

        auto wd = cwd != nullptr ? cwd->path() : fs::current_path();

        auto ecflow_client = Process(client_path, options, wd);

        auto print = [](const auto& executable, const auto& options) {
            std::string buffer = "[ " + pretty_print_path(executable) + (options.empty() ? "" : ", ");
            for (size_t i = 0; i < options.size(); ++i) {
                buffer += options[i];
                if (i != options.size() - 1) {
                    buffer += ", ";
                }
            }
            return buffer + " ]";
        };

        if (auto r = ecflow_client.wait(); r == 0) {
            ECF_TEST_DBG("Executed " << print(client_path, options));
            ECF_TEST_DBG("         result: [OK]");
            ECF_TEST_DBG("         pid: " << ecflow_client.pid());
            ECF_TEST_DBG("         cwd: " << wd.string());
            auto [stdout_buffer, stderr_buffer] = dump_client_execution_report(wd, ecflow_client);
            return Outcome<Client>::success(Client{r, stdout_buffer, stderr_buffer});
        }
        else {
            ECF_TEST_DBG("Executed " << print(client_path, options));
            ECF_TEST_DBG("         result: [FAIL]");
            ECF_TEST_DBG("         pid: " << ecflow_client.pid());
            ECF_TEST_DBG("         cwd: " << wd.string());
            auto [stdout_buffer, stderr_buffer] = dump_client_execution_report(wd, ecflow_client);
            return Outcome<Client>::failure("ecflow_client failed, return code: " + std::to_string(r) +
                                            ", stdout: " + stdout_buffer + ", stderr: " + stderr_buffer);
        }
    }

    static std::tuple<std::string, std::string> dump_client_execution_report(const fs::path& wd,
                                                                             const Process& server) {
        auto out = server.read_stdout();
        auto err = server.read_stderr();

        std::string report_stdout_file =
            std::string{"ecflow_client__execution_report."} + std::to_string(server.pid()) + ".stdout.txt";
        std::string report_stderr_file =
            std::string{"ecflow_client__execution_report."} + std::to_string(server.pid()) + ".stderr.txt";
        fs::path report_stdout_path = wd / report_stdout_file;
        fs::path report_stderr_path = wd / report_stderr_file;

        {
            std::ofstream ofs(report_stdout_path.c_str());
            ofs << out;
        }
        {
            std::ofstream ofs(report_stderr_path.c_str());
            ofs << err;
        }

        ECF_TEST_DBG("         stdout: " << pretty_print_path(report_stdout_path));
        ECF_TEST_DBG("         stderr: " << pretty_print_path(report_stderr_path));

        return std::make_tuple(out, err);
    }

    const Host* host_;
    const Port* port_;
    const User* user_;
    const Directory* cwd_;
};

class Server {
public:
    using streams_t = std::tuple<std::string, std::string>;

    struct UnableToShutdownServer : public std::runtime_error
    {
        explicit UnableToShutdownServer(std::string msg)
            : std::runtime_error(std::move(msg)) {}
    };

    explicit Server(const Host& host, const Port& port, const Directory& cwd, Process&& process)
        : host_{host},
          port_{port},
          cwd_{cwd},
          process_{std::move(process)} {}

    Server(const Server&)            = delete;
    Server& operator=(const Server&) = delete;
    Server(Server&& other) noexcept
        : host_{other.host_},
          port_{other.port_},
          cwd_{other.cwd_},
          process_{std::move(other.process_)} {}
    Server& operator=(Server&& other) = delete;

    ~Server() {
        if (process_.is_running()) {
            shutdown_ecflow_server();
        }
    }

    streams_t shutdown() {
        if (process_.is_running()) {
            auto [out, err] = shutdown_ecflow_server();
            return {out, err};
        }
        return {"", ""};
    }

    pid_t pid() const { return process_.pid(); }
    const Host& host() const { return host_; }
    const Port& port() const { return port_; }
    const Directory& cwd() const { return cwd_; }

private:
    streams_t shutdown_ecflow_server() {
        if (auto o = process_.terminate(); o == 0) {
            ECF_TEST_DBG("Shutdown server: [OK]");
        }
        else {
            ECF_TEST_DBG("Shutdown server: [FAIL]");
        }

        // The server is killed and reaped, so its port is released; no request is sent to the port, which another
        // process can take as soon as it is released
        return dump_server_execution_report(cwd_, process_);
    }

    static streams_t dump_server_execution_report(const Directory& cwd, const Process& server) {
        std::string report_file =
            std::string{"ecflow_server__execution_report."} + std::to_string(server.pid()) + ".txt";
        fs::path report_path = cwd.path() / report_file;
        std::ofstream ofs(report_path.c_str());
        auto out = server.read_stdout();
        ofs << "Report STDOUT \n <<< STDOUT BEGIN >>>\n" << out << " <<< STDOUT END >>>\n";
        auto err = server.read_stderr();
        ofs << "Report STDERR \n <<< STDERR BEGIN >>>\n" << err << " <<< STDERR END >>>\n";

        ECF_TEST_DBG("Server execution report written to " << pretty_print_path(report_path));

        return std::make_tuple(out, err);
    }

    const Host& host_;
    const Port& port_;
    const Directory& cwd_;
    Process process_;
};

///
/// @brief Bounds the wait for a launched server to listen, or to exit after a rejected start-up.
///
/// The bound only delays a failing test, so it is generous enough for loaded machines and sanitizer builds.
///
inline constexpr std::chrono::seconds server_startup_timeout{30};

class MakeServer {
public:
    explicit MakeServer()
        : host_{nullptr},
          port_{nullptr},
          cwd_{nullptr} {};

    MakeServer(const MakeServer&)            = delete;
    MakeServer& operator=(const MakeServer&) = delete;
    MakeServer(MakeServer&&)                 = delete;
    MakeServer& operator=(MakeServer&&)      = delete;

    MakeServer& with(const Host& host) {
        host_ = &host;
        return *this;
    }

    MakeServer& with(const Port& port) {
        port_ = &port;
        return *this;
    }

    MakeServer& with(const Directory& cwd) {
        cwd_ = &cwd;
        return *this;
    }

    ///
    /// @brief Launches ecflow_server, and accepts the start only once the server reports that it listens.
    ///
    /// The server reports, with --listen_report_file, in the file ecflow_server.<port>.listen of its directory; a
    /// regular file left there by an earlier run is removed first. A start that fails (the server exits before its
    /// report, or does not report within server_startup_timeout) stops and reaps the server.
    ///
    /// The directory of the server is also its HOME, so that the files looked up under HOME by default, such as
    /// $HOME/.ecflowrc/ecf.passwd, are never those of the account running the test. A file named by a variable, such
    /// as ECF_PASSWD, is still read.
    ///
    /// The server is the one of the build under test, so the path of the build directory must not contain '='; see
    /// server_command_through_env().
    ///
    /// @return The running server; on failure, the reason, followed by the output of the server once it is stopped.
    ///
    Outcome<Server> launch() {
        BOOST_REQUIRE_MESSAGE(host_ != nullptr, "The server host is non-null");
        BOOST_REQUIRE_MESSAGE(port_ != nullptr, "The server port is non-null");
        BOOST_REQUIRE_MESSAGE(cwd_ != nullptr, "The server working directory is non-null");

        if (auto o = launch_ecflow_server(*port_, *cwd_); o.ok()) {
            return Outcome<Server>::success(Server{*host_, *port_, *cwd_, o.get()});
        }
        else {
            return Outcome<Server>::failure(o.reason());
        }
    }

    ~MakeServer() = default;

private:
    static fs::path find_ecflow_server_path() { return fs::path{CMAKE_ECFLOW_BUILD_DIR()} / "bin" / "ecflow_server"; }

    static Outcome<Process> launch_ecflow_server(const Port& port, const Directory& cwd) {
        auto server_path = find_ecflow_server_path();

        BOOST_REQUIRE_MESSAGE(!server_path.empty(), "The ecflow server path could not be found");
        BOOST_REQUIRE_MESSAGE(fs::exists(server_path),
                              "The ecflow server executable does not exist at " << server_path);

        // The server reports that it listens in a file of its own directory, named after its port
        const auto report = fs::absolute(cwd.path()) / ("ecflow_server." + std::to_string(port.value()) + ".listen");
        std::error_code ignored;
        if (fs::is_regular_file(fs::symlink_status(report, ignored))) {
            // A report left by an earlier run could name a recycled process id
            fs::remove(report, ignored);
        }
        auto options = std::vector<std::string>{
            "--port", std::to_string(port.value()), "-d", "--listen_report_file", report.string()};

        const auto command = server_command_with_home(server_path, options, cwd.path());
        auto ecflow_server = Process(command.executable, command.arguments, cwd.path());

        auto print = [](const auto& executable, const auto& options) {
            std::string buffer = "[ " + pretty_print_path(executable) + (options.empty() ? "" : ", ");
            for (size_t i = 0; i < options.size(); ++i) {
                buffer += options[i];
                if (i != options.size() - 1) {
                    buffer += ", ";
                }
            }
            return buffer + " ]";
        };

        ECF_TEST_DBG("Launched " << print(server_path, options) << "; now waiting for it to be ready...");

        if (auto found = ensure_ecflow_server_is_running(ecflow_server, report, port); found.ok()) {
            ECF_TEST_DBG("Executed " << print(server_path, options));
            ECF_TEST_DBG("         result: [OK]");
            ECF_TEST_DBG("         pid: " << ecflow_server.pid());
            ECF_TEST_DBG("         cwd: " << cwd.path().string());
            return Outcome<Process>::success(std::move(ecflow_server));
        }
        else {
            ECF_TEST_DBG("Executed " << print(server_path, options));
            ECF_TEST_DBG("         result: [FAIL], due to: " << found.reason());
            ECF_TEST_DBG("         pid: " << ecflow_server.pid());
            ECF_TEST_DBG("         cwd: " << cwd.path().string());
            // The server is stopped, if it still runs, and reaped; its output is complete only then
            if (ecflow_server.terminate() != 0) {
                return Outcome<Process>::failure(found.reason() + ", and the server could not be stopped");
            }
            return Outcome<Process>::failure(found.reason() + ", output:\n" + ecflow_server.read_stdout() +
                                             ecflow_server.read_stderr());
        }
    }

    // Accepts the start only once the server reports that it listens: another process can answer on the port
    static Outcome<std::string> ensure_ecflow_server_is_running(const Process& server,
                                                                const fs::path& report,
                                                                const Port& port,
                                                                std::chrono::seconds timeout = server_startup_timeout) {
        try {
            switch (wait_for_listen_report(server, report, static_cast<int>(port.value()), timeout)) {
                case ListenReportOutcome::listening:
                    return Outcome<std::string>::success("ecflow server is running");
                case ListenReportOutcome::exited:
                    return Outcome<std::string>::failure("ecflow server exited before reporting that it listens");
                case ListenReportOutcome::timed_out:
                    return Outcome<std::string>::failure("Timed out waiting for ecflow server to start");
            }
        }
        catch (const std::exception& e) {
            return Outcome<std::string>::failure(std::string("ecflow server could not be queried: ") + e.what());
        }
        return Outcome<std::string>::failure("ecflow server ended its start in an unknown way");
    }

private:
    const Host* host_;
    const Port* port_;
    const Directory* cwd_;
};

///
/// @brief Reports a check skipped because the account does not enforce file permissions (for example, root).
///
/// The skip is recorded as a test warning. When the environment variable ECF_TEST_REQUIRE_PERMISSIONS is set, the
/// skip fails the test instead, so that an environment expected to enforce permissions cannot lose coverage silently.
///
/// @param[in] what Description of the skipped check
///
inline void skip_unenforced_permissions(const std::string& what) {
    BOOST_REQUIRE_MESSAGE(std::getenv("ECF_TEST_REQUIRE_PERMISSIONS") == nullptr,
                          "Cannot check " << what
                                          << ": file permissions are not enforced for this account, but "
                                             "ECF_TEST_REQUIRE_PERMISSIONS is set");
    BOOST_TEST_WARN(false, "Skipping " << what << ": file permissions are not enforced for this account");
}

} // namespace ecf::test::scaffold
