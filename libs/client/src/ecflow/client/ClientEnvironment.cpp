// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/client/ClientEnvironment.hpp"

#include <cerrno>
#include <cstdio>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <regex>
#include <stdexcept>
#include <streambuf>
#include <system_error>

#include <nlohmann/json.hpp>
#include <sys/stat.h>

#include "ecflow/client/HostsFile.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Enumerate.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/PasswdFile.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/TimeStamp.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/core/exceptions/Exceptions.hpp"
#ifdef ECF_OPENSSL
    #include "ecflow/base/Openssl.hpp"
#endif

// #define DEBUG_ENVIRONMENT 1

static constexpr const char* ECF_HOSTFILE_POLICY_ALL  = "all";
static constexpr const char* ECF_HOSTFILE_POLICY_TASK = "task";

template <class T>
std::ostream& operator<<(std::ostream& os, const std::vector<T>& v) {
    copy(v.begin(), v.end(), std::ostream_iterator<T>(std::cout, "\n"));
    return os;
}

ClientEnvironment::ClientEnvironment(bool gui)
    : AbstractClientEnv(),
      timeout_(DEFAULT_TIMEOUT),
      zombie_timeout_(DEFAULT_ZOMBIE_TIMEOUT) {
    init();
}

ClientEnvironment::ClientEnvironment(bool gui, const std::string& host, const std::string& port)
    : AbstractClientEnv(),
      timeout_(DEFAULT_TIMEOUT),
      zombie_timeout_(DEFAULT_ZOMBIE_TIMEOUT) {
    init();
    set_host_port(host, port); // assumes we are NOT going to read host file
}

ClientEnvironment::ClientEnvironment(const std::string& hostFile, const std::string& host, const std::string& port)
    : AbstractClientEnv(),
      timeout_(DEFAULT_TIMEOUT),
      zombie_timeout_(DEFAULT_ZOMBIE_TIMEOUT) {
    init();

    /// The host file passed in takes *precedence* over ECF_HOSTFILE environment variable read in init()
    host_file_ = hostFile;

    /// Override config, and environment.
    if (!host.empty()) {
        host_vec_.clear();
        host_vec_.emplace_back(host, port);
    }
}

void ClientEnvironment::init() {
    read_environment_variables();
#ifdef DEBUG_ENVIRONMENT
    std::cout << toString() << std::endl;
#endif

    // If no host specified default to local host and default port number
    if (host_vec_.empty()) {
        host_vec_.emplace_back(ecf::string_constants::localhost, ecf::string_constants::default_port_number);
    }

    // Program options are read in last, and will override any previous setting
    // However, the program options are delayed until later. See notes in header
    if (debug_) {
        std::cout << toString() << "\n";
    }
}

void ClientEnvironment::set_debug(bool flag) {
    debug_ = flag;

    // Showing the client environment is a side effect of enabling debug
    if (debug_) {
        std::cout << toString() << "\n";
    }
}

bool ClientEnvironment::get_next_host(std::string& errorMsg) {
    if (debug_) {
        std::cout << "ClientEnvironment::get_next_host() host_file_read_ = " << host_file_read_
                  << " host_file_ = " << host_file_ << "\n";
    }
    if (!host_file_read_ && !host_file_.empty()) {

        if (!parseHostsFile(errorMsg)) {
            return false;
        }
        host_file_read_ = true;
        // SKIP OVER THE FIRST HOST, hence both paths need to increment host_vec_index_
    }

    host_vec_index_++;
    if (host_vec_index_ >= static_cast<int>(host_vec_.size())) {
        host_vec_index_ = 0;
    }

    // The password found in a password file is that of the previous server
    discard_password_from_file();

    return true;
}

const std::string& ClientEnvironment::host() const {
    assert(!host_vec_.empty());
    assert(host_vec_index_ >= 0 && host_vec_index_ < static_cast<int>(host_vec_.size()));
    return host_vec_[host_vec_index_].first;
}

const std::string& ClientEnvironment::port() const {
    assert(!host_vec_.empty());
    assert(host_vec_index_ >= 0 && host_vec_index_ < static_cast<int>(host_vec_.size()));
    return host_vec_[host_vec_index_].second;
}

void ClientEnvironment::set_host_port(const std::string& the_host, const std::string& the_port) {
    if (the_host.empty()) {
        THROW_RUNTIME("ClientEnvironment::set_host_port: Empty host specified ?");
    }
    if (the_port.empty()) {
        THROW_RUNTIME("ClientEnvironment::set_host_port: Empty port specified ?");
    }

    try {
        ecf::convert_to<int>(the_port);
    }
    catch (const ecf::bad_conversion&) {
        THROW_RUNTIME("ClientEnvironment::set_host_port: Invalid port number " << the_port);
    }

    // Override default
    host_vec_.clear();

    // make sure there only one host:port in host_vec_
    host_vec_.emplace_back(the_host, the_port);

    //
    // Even when --host/--port options are used, we still allow ECF_HOSTFILE to be processed
    //
    //   This allows to:
    //     1. use host/port as defined per ECF_HOST/ECP_PORT
    //     2. override the host/port with the option --host/--port
    //     and, still use the content of ECF_HOSTFILE as alternative hosts to try
    //
    host_file_read_ = false;

    // The password found in a password file is that of the previous server
    discard_password_from_file();

    // Caution:
    //
    //   We do not (re)enable SSL immediately after setting host/port, as this might happen multiple times
    //   during the execution (e.g. when loading environment variables, and later processing command line options).
    //
    //   It is up to the user of this class to enable SSL if needed.
    //
}

bool ClientEnvironment::checkTaskPathAndPassword(std::string& errorMsg) const {
    if (task_path_.empty()) {
        errorMsg = "No task path specified for ECF_NAME \n";
        return false;
    }
    if (jobs_password_.empty()) {
        errorMsg = "No jobs password specified for ECF_PASS \n";
        return false;
    }
    return true;
}

std::string ClientEnvironment::toString() const {
    std::ostringstream ss;
    ss << "ClientEnvironment:\n";
    ss << ecf::TimeStamp::now() << ecf::Version::description() << "\n";
    ss << "   ECF_HOST/ECF_PORT : host_vec_index_ = " << host_vec_index_ << " host_vec_.size() = " << host_vec_.size()
       << "\n";
    if (!host_vec_.empty()) {
        for (std::pair<std::string, std::string> i : host_vec_) {
            ss << "   " << i.first << ecf::string_constants::colon << i.second << "\n";
        }
    }
    ss << "   " << ecf::environment::ECF_NAME << " = " << task_path_ << "\n";
    ss << "   " << ecf::environment::ECF_PASS << " = " << jobs_password_ << "\n";
    ss << "   " << ecf::environment::ECF_RID << " = " << remote_id_ << "\n";
    ss << "   " << ecf::environment::ECF_TRYNO << " = " << task_try_num_ << "\n";
    ss << "   " << ecf::environment::ECF_HOSTFILE << " = " << host_file_ << "\n";
    ss << "   " << ecf::environment::ECF_HOSTFILE_POLICY << " = " << host_file_policy_ << "\n";
    ss << "   " << ecf::environment::ECF_TIMEOUT << " = " << timeout_ << "\n";
    ss << "   " << ecf::environment::ECF_ZOMBIE_TIMEOUT << " = " << zombie_timeout_ << "\n";
    ss << "   " << ecf::environment::ECF_CONNECT_TIMEOUT << " = "
       << std::chrono::duration_cast<std::chrono::seconds>(connect_timeout_).count() << "\n";
    ss << "   " << ecf::environment::ECF_DENIED << " = " << denied_ << "\n";
    ss << "   " << ecf::environment::NO_ECF << " = " << no_ecf_ << "\n";
    for (const auto& i : env_) {
        ss << "   " << i.first << " = " << i.second << "\n";
    }

    ss << "   ECF_DEBUG_CLIENT = " << debug_ << "\n";
#ifdef ECF_OPENSSL
    if (ssl()) {
        ss << "   ECF_SSL = " << ssl_ << "\n";
    }
#endif
    return ss.str();
}

std::string ClientEnvironment::hostSpecified() {
    std::string specified_host;
    ecf::environment::get(ecf::environment::ECF_HOST, specified_host);
    return specified_host;
}

std::string ClientEnvironment::portSpecified() {
    std::string specified_port = ecf::string_constants::default_port_number;
    ecf::environment::get(ecf::environment::ECF_PORT, specified_port);
    return specified_port;
}

void ClientEnvironment::read_environment_variables() {
#ifdef DEBUG_ENVIRONMENT
    std::cout << "ClientEnvironment::read_environment_variables()\n";
#endif

    ecf::environment::get(ecf::environment::ECF_NAME, task_path_);

    ecf::environment::get(ecf::environment::ECF_PASS, jobs_password_);

    ecf::environment::get(ecf::environment::ECF_TRYNO, task_try_num_);

    if (auto protocol = ecf::environment::fetch(ecf::environment::ECF_HOST_PROTOCOL); protocol) {
        auto found = ecf::Enumerate<ecf::Protocol>::to_enum(protocol.value());
        protocol_  = found ? found.value() : ecf::Protocol::Plain;
    }

    ecf::environment::get(ecf::environment::ECF_HOSTFILE, host_file_);

    host_file_policy_ = ECF_HOSTFILE_POLICY_TASK;
    ecf::environment::get(ecf::environment::ECF_HOSTFILE_POLICY, host_file_policy_);
    // ensure the policy is lower case
    ecf::algorithm::tolower(host_file_policy_);
    // ensure the policy is either "all" or "task", otherwise default to "task"
    if (host_file_policy_ != ECF_HOSTFILE_POLICY_ALL && host_file_policy_ != ECF_HOSTFILE_POLICY_TASK) {
        host_file_policy_ = ECF_HOSTFILE_POLICY_TASK;
    }

    ecf::environment::get(ecf::environment::ECF_RID, remote_id_);

    ecf::environment::get(ecf::environment::ECF_USER, user_name_);

    ecf::environment::get(ecf::environment::ECF_TIMEOUT, timeout_);
    timeout_ = clamp_timeout(timeout_);

    ecf::environment::get(ecf::environment::ECF_ZOMBIE_TIMEOUT, zombie_timeout_);
    zombie_timeout_ = clamp_timeout(zombie_timeout_);

    ecf::environment::get(ecf::environment::ECF_CONNECT_TIMEOUT, connect_timeout_);

    ecf::environment::get(ecf::environment::ECF_DENIED, denied_);

    ecf::environment::get(ecf::environment::NO_ECF, no_ecf_);

    ecf::environment::get(ecf::environment::ECF_DEBUG_CLIENT, debug_);

    if (auto var = ecf::environment::fetch(ecf::environment::ECF_DEBUG_LEVEL); var) {
        try {
            Ecf::set_debug_level(ecf::convert_to<unsigned int>(var.value()));
        }
        catch (...) {
            THROW_RUNTIME("The environment variable ECF_DEBUG_LEVEL must be an unsigned integer.");
        }
    }

    /// Override the config settings *IF* any
    std::string port = ecf::string_constants::default_port_number;
    std::string host = ecf::string_constants::localhost;
    if (!host_vec_.empty()) {
        const auto& selected = host_vec_[0]; //  the first entry holds the selected host/port
        host                 = selected.first;
        port                 = selected.second;
    }

    if (auto var = ecf::environment::fetch(ecf::environment::ECF_PORT); var) {
        port = var.value();
        host_vec_.clear(); // remove config settings, net effect is overriding
        host_vec_.emplace_back(host, port);
    }

    // Add the ECF_HOST host into the list of hosts. Make sure its first in host_vec_
    // as we want environment setting to take priority.
    std::string env_host = hostSpecified();
    if (!env_host.empty()) {
        host = env_host;
        host_vec_.clear(); // remove previous setting if any
        host_vec_.emplace_back(host, port);
    }
}

bool ClientEnvironment::parseHostsFile(std::string& errorMsg) {

    std::string configured_port = host_vec_.empty() ? ecf::string_constants::default_port_number : host_vec_[0].second;
    int port                    = ecf::convert_to<int>(configured_port);

    try {
        auto alternate_hosts_file   = ecf::HostsFile::parse(host_file_, port);
        const auto& alternate_hosts = alternate_hosts_file.hosts();

        using std::begin, std::end;
        host_vec_.insert(end(host_vec_), begin(alternate_hosts), end(alternate_hosts));
    }
    catch (const ecf::HostsFileFailure& e) {
        errorMsg = e.what();
        return false;
    }

    return true;
}

namespace {

///
/// @brief Tells whether a target host names the local machine through a loopback name or address.
///
/// The comparison is textual: no name is resolved and no network interface is read.
///
/// @param[in] host the target host, as given to the client
/// @return true if @p host is @c localhost, @c 127.0.0.1, or @c ::1 alone or in brackets, as an HTTP URL writes it
///
bool is_loopback_host(const std::string& host) {
    return host == ecf::string_constants::localhost || host == "127.0.0.1" || host == "::1" || host == "[::1]";
}

///
/// @brief Tells whether a path names the null device, whatever the path, such as an alias of /dev/null.
///
/// @param[in] path the path to check
/// @return true when the path, followed through symbolic links, is the character device of /dev/null
///
bool is_null_device(const fs::path& path) {
    struct stat path_status{};
    struct stat null_status{};
    return ::stat(path.c_str(), &path_status) == 0 && ::stat("/dev/null", &null_status) == 0 &&
           S_ISCHR(path_status.st_mode) && S_ISCHR(null_status.st_mode) && path_status.st_rdev == null_status.st_rdev;
}

///
/// @brief Selects the password file of a variable.
///
/// @param[in] variable the environment variable naming the password file
/// @param[in] default_file the name of the default file of the variable, under $HOME/.ecflowrc
/// @return the file named by the variable, when it is set and not empty; the default file, when the variable is
///         unset and HOME is an absolute path; no file otherwise
///
std::optional<fs::path> select_password_file(const char* variable, const std::string& default_file) {
    if (auto value = ecf::environment::fetch(variable); value) {
        if (value->empty()) {
            return std::nullopt; // An empty value disables the password file
        }
        return fs::path{value.value()};
    }
    if (auto home = ecf::environment::fetch("HOME"); home && !home->empty()) {
        if (fs::path home_path{home.value()}; home_path.is_absolute()) {
            return home_path / ".ecflowrc" / default_file;
        }
        // A relative HOME would make the default file depend on the working directory
    }
    return std::nullopt;
}

} // namespace

const std::string& ClientEnvironment::get_user_password(const std::string& user) const {
    return get_password("ECF_PASSWD", Ecf::PASSWD_FILE(), user);
}

const std::string& ClientEnvironment::get_custom_user_password(const std::string& user) const {
    return get_password("ECF_CUSTOM_PASSWD", Ecf::CUSTOM_PASSWD_FILE(), user);
}

void ClientEnvironment::discard_password_from_file() {
    if (passwd_from_file_) {
        passwd_.clear();
        passwd_from_file_ = false;
    }
}

const std::string&
ClientEnvironment::get_password(const char* variable, const std::string& default_file, const std::string& user) const {
    if (user.empty()) {
        THROW_RUNTIME("ClientEnvironment::get_user_password: No user specified");
    }
    const auto file = select_password_file(variable, default_file);
    // The file is read and identified by its absolute path, since a relative path names another file after a change
    // of the working directory; a path that cannot be made absolute is read as given, and its password is not kept
    fs::path path;
    std::string key;
    if (file) {
        std::error_code absolute_ec;
        const auto absolute = fs::absolute(file.value(), absolute_ec);
        path                = absolute_ec ? file.value() : absolute;
        if (!absolute_ec) {
            key = absolute.string();
        }
    }
    if (!passwd_.empty()) {
        // A password given by set_password() is kept; one read from a file is kept while the same file is selected
        if (!passwd_from_file_ || (!key.empty() && key == passwd_file_)) {
            return passwd_;
        }
        passwd_.clear();
        passwd_from_file_ = false;
    }

    if (!file) {
        return ecf::string_constants::empty;
    }

    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (ec) {
        THROW_RUNTIME("Could not access " << file->string() << ", the password file of " << variable << ": "
                                          << ec.message());
    }
    if (!exists) {
        return ecf::string_constants::empty;
    }
    // Only a regular file, possibly through a symbolic link, or the null device is read: a directory would read as an
    // empty file, and a named pipe would block the client
    const bool readable = fs::is_regular_file(path, ec) || (!ec && is_null_device(path));
    if (ec || !readable) {
        THROW_RUNTIME("Could not read " << file->string() << ", the password file of " << variable << ": "
                                        << (ec ? ec.message() : std::string("not a regular file")));
    }

    PasswdFile passwd_file;
    std::string errorMsg;
    if (!passwd_file.load(path.string(), debug(), errorMsg)) {
        THROW_RUNTIME("Could not parse " << file->string() << ", the password file of " << variable << ":\n"
                                         << errorMsg);
    }

    passwd_ = passwd_file.get_passwd(user, host(), port());
    if (passwd_.empty() && is_loopback_host(host())) {
        // A loopback target is the local machine, which the file names by its host name
        passwd_ = passwd_file.get_passwd(user, ecf::Host{}.name(), port());
    }
    passwd_from_file_ = true;
    passwd_file_      = key;
    return passwd_;
}

namespace {

///
/// @brief Supplies a token file to the JSON parser and retains the first read error at its source.
///
class TokenFileBuffer : public std::streambuf {
public:
    ///
    /// @brief Reads from the supplied, open stream without taking ownership.
    ///
    /// @param[in] file The file to read.
    ///
    explicit TokenFileBuffer(std::FILE* file)
        : file_(file) {}

    ///
    /// @brief Returns the saved file-read failure.
    ///
    /// @return The operating system error, or zero after a read without an error.
    ///
    int read_error() const { return read_error_; }

protected:
    ///
    /// @brief Reads a character, letting stdio buffer the file and capturing any read error before returning.
    ///
    /// @return The next character, or the end-of-input marker.
    ///
    int_type underflow() override {
        if (gptr() != egptr()) {
            return traits_type::to_int_type(*gptr());
        }
        if (read_error_) {
            return traits_type::eof();
        }

        errno           = 0;
        const int value = std::fgetc(file_);
        const int error = errno;
        if (value == EOF) {
            if (std::ferror(file_)) {
                read_error_ = error ? error : EIO;
            }
            return traits_type::eof();
        }

        character_ = static_cast<char>(value);
        setg(&character_, &character_, &character_ + 1);
        return traits_type::to_int_type(character_);
    }

private:
    std::FILE* file_;
    char character_{};
    int read_error_{0};
};

} // namespace

struct TokenFile
{
public:
    ///
    /// @brief Loads the tokens from a versioned JSON configuration file.
    ///
    /// @param[in] path The token file path.
    /// @param[in] explicitly_selected Whether the path came from ECF_AUTHTOKENS.
    /// @return The loaded bearer and basic tokens.
    /// @throws UnavailableToken If the file cannot be read or its token data is invalid.
    ///
    static TokenFile load(const fs::path& path, bool explicitly_selected) {
        using namespace std::string_literals;
        try {
            auto data = read_json(path, explicitly_selected);
            // Check version
            if (auto meta_version = data["version"]; meta_version.is_number_integer()) {
                if (auto version = int(meta_version); version != 1) {
                    throw UnavailableToken("Unable to load tokens, from: "s + path.c_str() +
                                           ". Expected version 1, found:" + std::to_string(version));
                }
            }
            else {
                throw UnavailableToken("Unable to load tokens, from: "s + path.c_str() + ". No version found.");
            }

            TokenFile file;
            // Load tokens
            for (auto token : data["tokens"]) {
                auto type = token["type"];
                if (type == "bearer") {
                    auto server = std::string(token["server"]);
                    auto url    = std::string(token["api"]["url"]);
                    auto key    = std::string(token["api"]["key"]);
                    auto email  = std::string(token["api"]["email"]);
                    file.tokens.push_back(Token::make_bearer(server, url, key, email));
                }
                else if (type == "basic") {
                    auto server   = std::string(token["server"]);
                    auto username = std::string(token["api"]["username"]);
                    auto password = std::string(token["api"]["password"]);
                    file.tokens.push_back(Token::make_basic(server, username, password));
                }
            }
            return file;
        }
        catch (const UnavailableToken&) {
            throw;
        }
        catch (const nlohmann::json::parse_error& e) {
            throw UnavailableToken("Unable to load tokens from '" + path.string() + "': invalid JSON at byte " +
                                   std::to_string(e.byte));
        }
        catch (const std::exception&) {
            throw UnavailableToken("Unable to load tokens from '" + path.string() + "': invalid token configuration");
        }
    }

    std::vector<Token> tokens;

private:
    ///
    /// @brief Parses the token file incrementally, distinguishing I/O failures from invalid JSON.
    ///
    /// @param[in] path The token file path.
    /// @param[in] explicitly_selected Whether the path came from ECF_AUTHTOKENS.
    /// @return The decoded token document.
    /// @throws UnavailableToken If the file cannot be read.
    /// @throws nlohmann::json::parse_error If the file contents are not valid JSON.
    ///
    static nlohmann::json read_json(const fs::path& path, bool explicitly_selected) {
        const auto filename = path.string();
        auto unreadable     = [&](int error) {
            const auto reason =
                error ? std::error_code(error, std::generic_category()) : std::make_error_code(std::errc::io_error);
            const char* source = explicitly_selected ? " specified by ECF_AUTHTOKENS" : "";
            return UnavailableToken("Unable to read tokens file '" + filename + "'" + source + ": " + reason.message(),
                                    explicitly_selected);
        };

        const auto close_file = [](std::FILE* stream) { std::fclose(stream); };
        errno                 = 0;
        std::unique_ptr<std::FILE, decltype(close_file)> file(std::fopen(filename.c_str(), "rb"), close_file);
        if (!file) {
            throw unreadable(errno);
        }

        TokenFileBuffer buffer(file.get());
        std::istream input(&buffer);
        nlohmann::json data;
        try {
            data = nlohmann::json::parse(input);
        }
        catch (...) {
            if (const int error = buffer.read_error()) {
                throw unreadable(error);
            }
            throw;
        }
        if (const int error = buffer.read_error()) {
            throw unreadable(error);
        }
        return data;
    }
};

///
/// @brief Finds the token file when no path is explicitly configured.
///
/// @return The absolute path in the home directory if present, otherwise in the current directory.
///
static fs::path get_default_ecflow_api_tokens_path() {
    const char* const ECFLOWAPIRC = ".ecflowapirc";

    // Search for ${HOME}/.ecflowapirc
    const char* const HOME = "HOME";
    if (auto base_path = ecf::environment::fetch(HOME); base_path) {
        std::string tokens_path = base_path.value() + "/" + ECFLOWAPIRC;
        if (fs::exists(tokens_path)) {
            return fs::absolute(tokens_path);
        }
    }

    // As an ultimate fallback, use the current directory (i.e. ${PWD}/.ecflowapirc)
    return fs::absolute(ECFLOWAPIRC);
}

Token ClientEnvironment::get_token(const std::string& url) const {
    using namespace std::string_literals;

    const auto selected_path = ecf::environment::fetch("ECF_AUTHTOKENS");
    if (selected_path && selected_path->empty()) {
        throw UnavailableToken("ECF_AUTHTOKENS is set to an empty path; no tokens file can be read.", true);
    }

    std::error_code resolution_error;
    auto tokens_path =
        selected_path ? fs::absolute(*selected_path, resolution_error) : get_default_ecflow_api_tokens_path();
    // If an absolute name cannot be formed, attempt to open the supplied path and report any resulting I/O error.
    if (resolution_error) {
        tokens_path = *selected_path;
    }

    auto data = TokenFile::load(tokens_path, selected_path.has_value());
    for (auto token : data.tokens) {
        std::regex pattern(token.server);
        if (std::regex_match(url, pattern)) {
            token.source = tokens_path.string();
            return token;
        }
    }

    throw UnavailableToken("Unable to find token for URL: "s + url + ", in tokens file: " + tokens_path.string());
}

bool ClientEnvironment::host_file_policy_is_task() const {
    // If the host file policy is not set or is set to "task", then we use the task policy.
    return host_file_policy_.empty() or host_file_policy_ == ECF_HOSTFILE_POLICY_TASK;
}

bool ClientEnvironment::host_file_policy_is_all() const {
    // If the host file policy is set to "all", then we use the all policy.
    return host_file_policy_ == ECF_HOSTFILE_POLICY_ALL;
}
