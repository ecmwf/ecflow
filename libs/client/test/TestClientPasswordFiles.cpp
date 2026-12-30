// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <list>
#include <map>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ecflow/base/cts/ClientToServerCmd.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientOptions.hpp"
#include "ecflow/core/CommandLine.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/server/AuthenticationService.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::AuthenticationService;
using ecf::get_login_name;

namespace {

///
/// @brief The kinds of server a client command is checked against.
///
enum class Server {
    ListsUser,  ///< The password files list the users of the client, with the expected password
    NoFile,     ///< The server has no password file
    OtherUsers, ///< The password files list another user only
};

///
/// @brief How the client is told who the user is, and which password to send.
///
enum class Mode {
    Login,        ///< No user name given: the login name, and the standard password file
    User,         ///< --user: a custom user, and the custom password file
    EcfUser,      ///< ECF_USER: a custom user, and the custom password file
    UserPassword, ///< --user and --password
    Password,     ///< --password, without a user name
};

///
/// @brief The content of the default password file of the client, under $HOME/.ecflowrc/.
///
enum class DefaultFile {
    None,      ///< No default file
    Entry,     ///< An entry for the user, the target host and port, with the expected password
    Wrong,     ///< The same entry, with another password
    OtherHost, ///< An entry for the user and port, for another host only
    LocalName, ///< An entry for the user and port, for the local machine name only
    Invalid,   ///< A file that is not a password file
    Both,      ///< The expected entry for the target host, and another password for the local machine name
};

///
/// @brief The value of ECF_PASSWD or ECF_CUSTOM_PASSWD (the one the mode reads), and of HOME.
///
enum class Variable {
    Unset,       ///< The variable is not defined
    DefaultPath, ///< The variable names the default file
    OtherEntry,  ///< The variable names another file, holding an entry with the expected password
    OtherWrong,  ///< The variable names another file, holding an entry with another password
    Empty,       ///< The variable is defined and empty
    Missing,     ///< The variable names a file that does not exist
    NoHome,      ///< The variable is not defined, and neither is HOME
};

///
/// @brief The outcome of a client command.
///
enum class Outcome {
    Accepted,   ///< The server authenticates the command
    Rejected,   ///< The server does not authenticate the command
    Refused,    ///< The client stops before contacting the server (custom user without password)
    ParseError, ///< The client stops on a password file that cannot be parsed
};

std::ostream& operator<<(std::ostream& os, Outcome outcome) {
    switch (outcome) {
        case Outcome::Accepted:
            return os << "accepted";
        case Outcome::Rejected:
            return os << "rejected";
        case Outcome::Refused:
            return os << "refused";
        case Outcome::ParseError:
            return os << "parse error";
    }
    return os << "unknown";
}

///
/// @brief A server addressed by a client command.
///
struct Target
{
    Server server;
    std::string host;
};

///
/// @brief A use case: one client, and the outcome expected for each command it sends.
///
/// The client sends one command to each target, in order, from the same environment, as a Python client does
/// when it changes server with set_host_port().
///
struct UseCase
{
    std::string id;
    Mode mode;
    DefaultFile file;
    Variable variable;
    std::vector<Target> targets;
    std::vector<Outcome> expected;
    size_t entry_for = 0; ///< The index of the target the entries of the client files refer to
};

const std::string the_password   = "secret";
const std::string wrong_password = "wrong";
const std::string custom_user    = "ecf_test_carol";
const std::string other_user     = "ecf_test_dave";
const std::string other_host     = "far.example.org";
const std::string ip_address     = "127.0.0.1";
const std::string ipv6_loopback  = "::1";
const std::string ipv6_bracketed = "[::1]";
const std::string remote_host    = "remote1.example.org";
const std::string localhost      = "localhost";

///
/// @brief Provides the (fictitious) port of each kind of server; no server is started.
///
std::string_view port_of(Server server) {
    switch (server) {
        case Server::ListsUser:
            return "4141";
        case Server::NoFile:
            return "4140";
        case Server::OtherUsers:
            return "4142";
    }
    throw std::logic_error("unknown server");
}

///
/// @brief Writes the given content to the given file, creating its directory.
///
void write_file(const fs::path& file, const std::string& content) {
    fs::create_directories(file.parent_path());
    std::ofstream os(file, std::ios::out | std::ios::trunc);
    os << content;
    os.close();
    ECF_REQUIREM(!os.fail(), {"the test file ", file, " is written"});
}

///
/// @brief Composes a version 4.5.0 password file with a single entry.
///
std::string
passwd_entry(const std::string& user, const std::string& host, const std::string& port, const std::string& password) {
    return "4.5.0\n" + user + " " + host + " " + port + " " + password + "\n";
}

///
/// @brief Configures an authentication service as each kind of server would, from files in the given directory.
///
class Servers {
public:
    explicit Servers(const fs::path& directory) {
        const std::string host  = ecf::Host().name();
        const std::string login = get_login_name();

        auto configure = [&](Server server, const std::vector<std::string>& users) {
            const std::string port{port_of(server)};
            std::string content = "4.5.0\n";
            for (const auto& user : users) {
                content += user + " " + host + " " + port + " " + the_password + "\n";
                content += user + " " + localhost + " " + port + " " + the_password + "\n";
            }
            const fs::path file = directory / ("server." + port + ".passwd");
            write_file(file, content);

            auto& service = services_[server];
            service.set_passwd_file(file.string());
            service.set_custom_passwd_file(file.string());
            std::string error;
            ECF_REQUIREM(service.valid(host, port, error), {"server configuration: ", error});
        };

        configure(Server::ListsUser, {login, custom_user});
        configure(Server::OtherUsers, {other_user});
        services_[Server::NoFile]; // no password file
    }

    [[nodiscard]] const AuthenticationService& at(Server server) const { return services_.at(server); }

private:
    std::map<Server, AuthenticationService> services_;
};

///
/// @brief Runs the commands of a use case from a fresh environment, and provides their outcomes.
///
/// The environment variables read by the client are set (or cleared) for the duration of the call only.
///
std::vector<Outcome> run(const UseCase& use_case, const Servers& servers, const fs::path& directory) {
    using namespace ecf::test::scaffold;

    const bool custom =
        use_case.mode == Mode::User || use_case.mode == Mode::EcfUser || use_case.mode == Mode::UserPassword;
    const std::string user = custom ? custom_user : get_login_name();
    const char* variable   = custom ? "ECF_CUSTOM_PASSWD" : "ECF_PASSWD";

    const Target& entry_target = use_case.targets.at(use_case.entry_for);
    const std::string entry_port{port_of(entry_target.server)};
    const fs::path home         = directory / "home";
    const fs::path default_file = home / ".ecflowrc" / (custom ? "ecf.custom_passwd" : "ecf.passwd");

    switch (use_case.file) {
        case DefaultFile::None:
            fs::create_directories(home);
            break;
        case DefaultFile::Entry:
            write_file(default_file, passwd_entry(user, entry_target.host, entry_port, the_password));
            break;
        case DefaultFile::Wrong:
            write_file(default_file, passwd_entry(user, entry_target.host, entry_port, wrong_password));
            break;
        case DefaultFile::OtherHost:
            write_file(default_file, passwd_entry(user, other_host, entry_port, the_password));
            break;
        case DefaultFile::LocalName:
            write_file(default_file, passwd_entry(user, ecf::Host().name(), entry_port, the_password));
            break;
        case DefaultFile::Invalid:
            write_file(default_file, "not a password file\n");
            break;
        case DefaultFile::Both:
            write_file(default_file,
                       passwd_entry(user, entry_target.host, entry_port, the_password) + user + " " +
                           ecf::Host().name() + " " + entry_port + " " + wrong_password + "\n");
            break;
    }

    // Every variable read by the client is given a value (or cleared) exactly once
    std::map<std::string, std::optional<std::string>> environment = {
        {"HOME", home.string()},
        {"ECF_PASSWD", std::nullopt},
        {"ECF_CUSTOM_PASSWD", std::nullopt},
        {"ECF_USER", std::nullopt},
        {"ECF_HOST", std::nullopt},
        {"ECF_PORT", std::nullopt},
        {"ECF_HOSTFILE", std::nullopt},
        {"ECF_SSL", std::nullopt},
        {"ECF_HOSTFILE_POLICY", std::nullopt},
        {"ECF_HOST_PROTOCOL", std::nullopt},
        {"ECF_DEBUG_CLIENT", std::nullopt},
        {"ECF_DEBUG_LEVEL", std::nullopt},
        {"ECF_TIMEOUT", std::nullopt},
        {"ECF_ZOMBIE_TIMEOUT", std::nullopt},
        {"ECF_CONNECT_TIMEOUT", std::nullopt},
        {"ECF_DENIED", std::nullopt},
        {"NO_ECF", std::nullopt},
        {"ECF_NAME", std::nullopt},
        {"ECF_PASS", std::nullopt},
        {"ECF_RID", std::nullopt},
        {"ECF_TRYNO", std::nullopt},
        {"ECF_AUTHTOKENS", std::nullopt},
    };
    switch (use_case.variable) {
        case Variable::Unset:
            break;
        case Variable::DefaultPath:
            environment[variable] = default_file.string();
            break;
        case Variable::OtherEntry:
            write_file(directory / "other.passwd", passwd_entry(user, entry_target.host, entry_port, the_password));
            environment[variable] = (directory / "other.passwd").string();
            break;
        case Variable::OtherWrong:
            write_file(directory / "other.passwd", passwd_entry(user, entry_target.host, entry_port, wrong_password));
            environment[variable] = (directory / "other.passwd").string();
            break;
        case Variable::Empty:
            environment[variable] = "";
            break;
        case Variable::Missing:
            environment[variable] = (directory / "does-not-exist.passwd").string();
            break;
        case Variable::NoHome:
            environment["HOME"] = std::nullopt;
            break;
    }
    if (use_case.mode == Mode::EcfUser) {
        environment["ECF_USER"] = custom_user;
    }

    // Each guard is owned with its own type: the scaffold guards have no virtual destructor
    std::list<WithTestEnvironmentVariable> set_guards;
    std::list<WithoutTestEnvironmentVariable> cleared_guards;
    for (const auto& [name, value] : environment) {
        if (value) {
            set_guards.emplace_back(name, value.value());
        }
        else {
            cleared_guards.emplace_back(name);
        }
    }

    // One client environment for all the commands, as in a client that changes server
    ClientEnvironment client_environment(false);
    std::vector<Outcome> outcomes;
    for (const auto& target : use_case.targets) {
        CommandLine::tokens_t tokens = {
            "ecflow_client", "--host", target.host, "--port", std::string{port_of(target.server)}};
        switch (use_case.mode) {
            case Mode::User:
                tokens.insert(tokens.end(), {"--user", custom_user});
                break;
            case Mode::UserPassword:
                tokens.insert(tokens.end(), {"--user", custom_user, "--password", the_password});
                break;
            case Mode::Password:
                tokens.insert(tokens.end(), {"--password", the_password});
                break;
            case Mode::Login:
            case Mode::EcfUser:
                break;
        }
        tokens.emplace_back("--stats");

        ClientOptions options;
        Cmd_ptr command;
        try {
            command = options.parse(CommandLine(tokens), &client_environment);
        }
        catch (const std::runtime_error& e) {
            // Without a user name, the client encrypts the password of --password with an empty salt, which the C
            // library either encrypts into a value that no entry of a server matches, or refuses: crypt() then
            // returns no value, and the client stops. In both cases, the password is not accepted.
            ECF_REQUIREM(use_case.mode == Mode::Password &&
                             std::string_view{e.what()}.find("unable to encrypt") != std::string_view::npos,
                         {"the command line is parsed: ", e.what()});
            outcomes.push_back(Outcome::Rejected);
            continue;
        }
        ECF_REQUIREM(command, "the command line yields a command");

        try {
            if (!command->setup_user_authentification(client_environment)) {
                outcomes.push_back(Outcome::Refused);
                continue;
            }
        }
        catch (const std::runtime_error&) {
            outcomes.push_back(Outcome::ParseError);
            continue;
        }

        const bool authentic = servers.at(target.server).is_authentic(command->identity());
        outcomes.push_back(authentic ? Outcome::Accepted : Outcome::Rejected);
    }
    return outcomes;
}

///
/// @brief Provides a use case with a single command, sent to the given kind of server.
///
UseCase single(std::string id,
               Server server,
               Mode mode,
               DefaultFile file,
               Variable variable,
               Outcome expected,
               const std::string& host = localhost) {
    return UseCase{std::move(id), mode, file, variable, {Target{server, host}}, {expected}};
}

using S = Server;
using M = Mode;
using F = DefaultFile;
using V = Variable;
using O = Outcome;

///
/// @brief The use cases of the client password files, with the expected outcome of each command.
///
const std::vector<UseCase>& use_cases() {
    static const std::vector<UseCase> cases = {
        // Server listing the user, login name
        single("U01", S::ListsUser, M::Login, F::None, V::Unset, O::Rejected),
        single("U02", S::ListsUser, M::Login, F::Entry, V::Unset, O::Accepted),
        single("U03", S::ListsUser, M::Login, F::Entry, V::DefaultPath, O::Accepted),
        single("U04", S::ListsUser, M::Login, F::None, V::OtherEntry, O::Accepted),
        single("U05", S::ListsUser, M::Login, F::Entry, V::OtherWrong, O::Rejected),
        single("U06", S::ListsUser, M::Login, F::Wrong, V::OtherEntry, O::Accepted),
        single("U07", S::ListsUser, M::Login, F::Entry, V::Empty, O::Rejected),
        single("U08", S::ListsUser, M::Login, F::Entry, V::Missing, O::Rejected),
        single("U09", S::ListsUser, M::Login, F::Wrong, V::Unset, O::Rejected),
        single("U10", S::ListsUser, M::Login, F::OtherHost, V::Unset, O::Rejected),
        single("U11", S::ListsUser, M::Login, F::LocalName, V::Unset, O::Accepted, ip_address),
        single("U12", S::ListsUser, M::Login, F::Invalid, V::Unset, O::ParseError),
        single("U13", S::ListsUser, M::Login, F::Entry, V::NoHome, O::Rejected),
        single("U14", S::ListsUser, M::Login, F::LocalName, V::DefaultPath, O::Rejected, remote_host),
        single("U15", S::ListsUser, M::Login, F::LocalName, V::DefaultPath, O::Accepted, localhost),
        single("U16", S::ListsUser, M::Login, F::LocalName, V::DefaultPath, O::Accepted, ipv6_loopback),
        single("U72", S::ListsUser, M::Login, F::LocalName, V::DefaultPath, O::Accepted, ipv6_bracketed),
        single("U17", S::ListsUser, M::Login, F::LocalName, V::DefaultPath, O::Accepted, ip_address),
        single("U18", S::ListsUser, M::Login, F::Entry, V::DefaultPath, O::Accepted, remote_host),
        single("U19", S::ListsUser, M::Login, F::Both, V::DefaultPath, O::Accepted),
        // Server without password file, login name
        single("U20", S::NoFile, M::Login, F::None, V::Unset, O::Accepted),
        single("U21", S::NoFile, M::Login, F::Entry, V::Unset, O::Rejected),
        single("U22", S::NoFile, M::Login, F::OtherHost, V::Unset, O::Accepted),
        single("U23", S::NoFile, M::Login, F::LocalName, V::Unset, O::Rejected, ip_address),
        single("U24", S::NoFile, M::Login, F::Invalid, V::Unset, O::ParseError),
        single("U25", S::NoFile, M::Login, F::Entry, V::Empty, O::Accepted),
        single("U26", S::NoFile, M::Login, F::LocalName, V::DefaultPath, O::Accepted, remote_host),
        single("U27", S::NoFile, M::Login, F::LocalName, V::Unset, O::Accepted, remote_host),
        // Server listing other users only, login name
        single("U30", S::OtherUsers, M::Login, F::None, V::Unset, O::Rejected),
        single("U31", S::OtherUsers, M::Login, F::Entry, V::Unset, O::Rejected),
        single("U32", S::OtherUsers, M::Login, F::OtherHost, V::Unset, O::Rejected),
        // Custom user
        single("U40", S::ListsUser, M::User, F::None, V::Unset, O::Refused),
        single("U41", S::ListsUser, M::User, F::Entry, V::Unset, O::Accepted),
        single("U42", S::ListsUser, M::EcfUser, F::Entry, V::Unset, O::Accepted),
        single("U43", S::ListsUser, M::User, F::OtherHost, V::Unset, O::Refused),
        single("U44", S::ListsUser, M::User, F::Entry, V::DefaultPath, O::Accepted),
        single("U45", S::ListsUser, M::User, F::Entry, V::Empty, O::Refused),
        single("U46", S::NoFile, M::User, F::None, V::Unset, O::Refused),
        single("U47", S::NoFile, M::User, F::Entry, V::Unset, O::Rejected),
        single("U48", S::ListsUser, M::User, F::Invalid, V::Unset, O::ParseError),
        // Custom user, entry for the local machine name
        single("U70", S::ListsUser, M::User, F::LocalName, V::DefaultPath, O::Accepted),
        single("U71", S::ListsUser, M::User, F::LocalName, V::DefaultPath, O::Refused, remote_host),
        // Password on the command line
        single("U50", S::ListsUser, M::UserPassword, F::Wrong, V::Unset, O::Accepted),
        single("U51", S::ListsUser, M::Password, F::Wrong, V::Unset, O::Rejected),
        single("U52", S::NoFile, M::Password, F::None, V::Unset, O::Rejected),
        // One client changing server
        UseCase{"U60",
                M::Login,
                F::Entry,
                V::Unset,
                {{S::ListsUser, localhost}, {S::NoFile, localhost}},
                {O::Accepted, O::Accepted},
                0},
        UseCase{"U61",
                M::Login,
                F::Entry,
                V::Unset,
                {{S::NoFile, localhost}, {S::ListsUser, localhost}},
                {O::Accepted, O::Accepted},
                1},
        UseCase{"U62",
                M::Login,
                F::Entry,
                V::DefaultPath,
                {{S::ListsUser, localhost}, {S::NoFile, localhost}},
                {O::Accepted, O::Accepted},
                0},
        UseCase{"U63",
                M::Login,
                F::Entry,
                V::DefaultPath,
                {{S::NoFile, localhost}, {S::ListsUser, localhost}},
                {O::Accepted, O::Accepted},
                1},
    };
    return cases;
}

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientPasswordFiles)

///
/// @brief Verifies, for a table of cases of user options, password files and variables, whether each client command is
///        accepted, rejected, not sent or stopped by a parse error, with and without a server password file.
///
ECF_TEST_CASE(test_client_password_files_use_cases) {
    using namespace ecf::test::scaffold;

    // The fixture names must differ from the identity of the machine and of the account running the test
    const std::string machine = ecf::Host().name();
    for (const auto& name : {localhost, ip_address, ipv6_loopback, ipv6_bracketed, remote_host, other_host}) {
        ECF_REQUIREM(machine != name, {"the local machine name differs from the target ", name});
    }
    ECF_REQUIREM(get_login_name() != custom_user, {"the login name differs from ", custom_user});
    ECF_REQUIREM(get_login_name() != other_user, {"the login name differs from ", other_user});

    auto directory = MakeDirectory{}.create();
    Servers servers(directory.path() / "servers");

    for (const auto& use_case : use_cases()) {
        ECF_TEST_CONTEXT("use case " << use_case.id) {
            const fs::path case_directory = directory.path() / use_case.id;
            fs::create_directories(case_directory);

            const auto outcomes = run(use_case, servers, case_directory);

            ECF_REQUIRE_EQUAL(outcomes.size(), use_case.expected.size());
            for (size_t i = 0; i < outcomes.size(); ++i) {
                ECF_CHECKM(outcomes.at(i) == use_case.expected.at(i),
                           {use_case.id,
                            ", command ",
                            i + 1,
                            ": expected ",
                            use_case.expected.at(i),
                            ", found ",
                            outcomes.at(i)});
            }
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
