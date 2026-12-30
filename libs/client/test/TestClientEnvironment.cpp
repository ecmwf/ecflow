// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iostream>
#include <list>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "ecflow/base/HelpCatalog.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

namespace {

///
/// @brief Describes one password variable of the client: its name, its default file, and how it is read.
///
struct PasswordVariable
{
    const char* name;         ///< The environment variable naming the file
    const char* default_file; ///< The name of the default file under $HOME/.ecflowrc
    bool custom;              ///< Whether the variable holds the passwords of custom users
};

const std::vector<PasswordVariable> password_variables = {
    {"ECF_PASSWD", "ecf.passwd", false},
    {"ECF_CUSTOM_PASSWD", "ecf.custom_passwd", true},
};

const std::string password_user = "ecf_test_erin";
const std::string password_port = "4151";

///
/// @brief Writes the given content to the given file, creating its directory.
///
void write_password_file(const fs::path& file, const std::string& content) {
    fs::create_directories(file.parent_path());
    std::ofstream os(file, std::ios::out | std::ios::trunc);
    os << content;
    os.close();
    ECF_REQUIREM(!os.fail(), {"the test file ", file, " is written"});
}

///
/// @brief Composes a version 4.5.0 password file with one entry for the test user on localhost.
///
std::string password_entry(const std::string& password, const std::string& port = password_port) {
    return "4.5.0\n" + password_user + " " + ecf::string_constants::localhost + " " + port + " " + password + "\n";
}

///
/// @brief Provides the password of the test user as a password file holds it once loaded (encrypted).
///
std::string encrypted(const std::string& password) {
    return PasswordEncryption::encrypt(password, password_user);
}

///
/// @brief Provides a test home directory, and an environment in which the client reads only the given variables.
///
/// The variables that select the server, the transport, the timeouts or a password file are cleared for the lifetime
/// of the object, and
/// HOME names a fresh directory, so that no file of the account running the test is read. Every change of a
/// variable is undone on destruction, in the reverse order of the changes.
///
class PasswordEnvironment {
public:
    PasswordEnvironment()
        : directory_{ecf::test::scaffold::MakeDirectory{}.create()} {
        for (const char* name : {"ECF_PASSWD",
                                 "ECF_CUSTOM_PASSWD",
                                 "ECF_HOST",
                                 "ECF_PORT",
                                 "ECF_HOSTFILE",
                                 "ECF_HOSTFILE_POLICY",
                                 "ECF_USER",
                                 "ECF_DEBUG_CLIENT",
                                 "ECF_SSL",
                                 "ECF_HOST_PROTOCOL",
                                 "ECF_TIMEOUT",
                                 "ECF_CONNECT_TIMEOUT",
                                 "ECF_AUTHTOKENS",
                                 "NO_ECF"}) {
            clear(name);
        }
        set("HOME", home().string());
        fs::create_directories(home());
    }

    PasswordEnvironment(const PasswordEnvironment&)            = delete;
    PasswordEnvironment& operator=(const PasswordEnvironment&) = delete;

    ~PasswordEnvironment() {
        while (!changes_.empty()) {
            changes_.pop_back();
        }
    }

    [[nodiscard]] fs::path root() const { return directory_.path(); }
    [[nodiscard]] fs::path home() const { return directory_.path() / "home"; }
    [[nodiscard]] fs::path default_file(const PasswordVariable& variable) const {
        return home() / ".ecflowrc" / variable.default_file;
    }

    /// Sets the given variable to the given value, until the object is destroyed
    void set(const std::string& name, const std::string& value) {
        changes_.emplace_back(std::in_place_type<ecf::test::scaffold::WithTestEnvironmentVariable>, name, value);
    }

    /// Clears the given variable, until the object is destroyed
    void clear(const std::string& name) {
        changes_.emplace_back(std::in_place_type<ecf::test::scaffold::WithoutTestEnvironmentVariable>, name);
    }

private:
    ecf::test::scaffold::Directory directory_;
    std::list<std::variant<ecf::test::scaffold::WithTestEnvironmentVariable,
                           ecf::test::scaffold::WithoutTestEnvironmentVariable>>
        changes_;
};

///
/// @brief Provides the password that the client finds for the test user, for the given variable.
///
std::string password_of(const ClientEnvironment& environment, const PasswordVariable& variable) {
    return variable.custom ? environment.get_custom_user_password(password_user)
                           : environment.get_user_password(password_user);
}

///
/// @brief Changes the current working directory for the lifetime of the object.
///
class WithCurrentDirectory {
public:
    explicit WithCurrentDirectory(const fs::path& directory)
        : previous_{fs::current_path()} {
        fs::current_path(directory);
    }
    WithCurrentDirectory(const WithCurrentDirectory&)            = delete;
    WithCurrentDirectory& operator=(const WithCurrentDirectory&) = delete;
    ~WithCurrentDirectory() {
        std::error_code ignored; // a destructor does not throw: a failed restore is left to the next test
        fs::current_path(previous_, ignored);
    }

private:
    fs::path previous_;
};

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientEnvironment)

///
/// @brief Verifies that cycling through a hosts file gives its hosts in order, starting from the home host and
///        returning to it after the last one.
///
ECF_TEST_CASE(test_client_environment_host_file_parsing) {
    std::string good_host_file = File::test_data("libs/client/test/data/good_hostfile", "libs/client");

    // local host should be implicitly added to internal host list
    std::string the_host = ClientEnvironment::hostSpecified();
    if (the_host.empty()) {
        the_host = ecf::string_constants::localhost;
    }

    std::vector<std::string> expectedHost;
    expectedHost.push_back(the_host);
    expectedHost.emplace_back("host1");
    expectedHost.emplace_back("host2");
    expectedHost.emplace_back("host3");
    expectedHost.emplace_back("host4");
    expectedHost.emplace_back("host5");
    expectedHost.emplace_back("host6");

    ClientEnvironment client_env(good_host_file);
    std::string home_host = client_env.host();
    std::string host;
    size_t count = 0;
    ECF_CHECKM(home_host == expectedHost[count],
               {"Expected home host ", expectedHost[count], " but found ", home_host});

    bool home_host_fnd = false;
    while (home_host != host) {
        // Cycle through the host until we reach the home host
        std::string errorMsg;
        ECF_CHECKM(client_env.get_next_host(errorMsg), errorMsg);
        host = client_env.host();
        count++;
        if (host == home_host) {
            home_host_fnd = true;
            count         = 0;
        }
        ECF_REQUIREM(count < expectedHost.size(), "Test file out of date");
        ECF_CHECKM(host == expectedHost[count], {"Expected host ", expectedHost[count], " but found ", host});
    }
    ECF_CHECKM(home_host_fnd, "Cycling through host file, should lead to home host");
}

///
/// @brief Verifies that a host listed without a port in the hosts file takes the port given to the client, while the
///        other hosts keep their own.
///
ECF_TEST_CASE(test_client_environment_host_file_defaults) {
    // When the HOST file does *NOT* indicate the port, it should be taken
    // from the config/environment.
    // In file good_hostfile, host3 and host5 do not specify a port, hence
    // this port is assumed to be the job supplied port, that was read from
    // config or environment. To test this correctly we need to specify a port
    // other than the default

    std::string good_host_file = File::test_data("libs/client/test/data/good_hostfile", "libs/client");

    // local host should be implicitly added to internal host list
    std::vector<std::pair<std::string, std::string>> expectedHost;
    expectedHost.emplace_back(ecf::string_constants::localhost, std::string("5111")); // here 5111 is job supplied port
    expectedHost.emplace_back(std::string("host1"), std::string("3142"));
    expectedHost.emplace_back(std::string("host2"), std::string("3141"));
    expectedHost.emplace_back(std::string("host3"),
                              std::string("5111")); // not specified in host file, hence expect 5111
    expectedHost.emplace_back(std::string("host4"), std::string("4001"));
    expectedHost.emplace_back(std::string("host5"),
                              std::string("5111")); // not specified in host file, hence expect 5111
    expectedHost.emplace_back(std::string("host6"), std::string("4081"));

    // Create the ClientEnvironment overriding the config & environment. To specify host and port
    ClientEnvironment client_env(good_host_file, ecf::string_constants::localhost, "5111");
    std::string home_host = client_env.host();
    std::string home_port = client_env.port();
    ECF_CHECKM(ecf::string_constants::localhost == home_host && "5111" == home_port,
               "host host & port not as expected");

    std::string host;
    size_t count       = 0;
    bool home_host_fnd = false;
    while (home_host != host) {
        // Cycle through the host until we reach the home host
        std::string errorMsg;
        ECF_CHECKM(client_env.get_next_host(errorMsg), errorMsg);
        host             = client_env.host();
        std::string port = client_env.port();
        count++;
        if (host == home_host) {
            ECF_CHECKM(count - 1 == 6,
                       "Expected 6 hosts in host file"); // ignore last increment of count, hence -1
            home_host_fnd = true;
            count         = 0;
        }
        ECF_REQUIREM(count < expectedHost.size(), "Test file out of date");
        ECF_CHECKM(host == expectedHost[count].first,
                   {"Expected host ", expectedHost[count].first, " but found ", host});
        ECF_CHECKM(port == expectedHost[count].second,
                   {"Expected port ", expectedHost[count].second, " but found ", port});
    }
    ECF_CHECKM(home_host_fnd, "Cycling through host file, should lead to home host");
}

///
/// @brief Verifies that asking repeatedly for the next host succeeds when the hosts file is empty.
///
ECF_TEST_CASE(test_client_environment_empty_host_file) {
    std::string empty_host_file = File::test_data("libs/client/test/data/empty_hostfile", "libs/client");

    std::string errormsg;
    ECF_CHECKM(File::create(empty_host_file, "", errormsg), {"Failed to create empty host file ", errormsg});

    ClientEnvironment client_env(empty_host_file);
    std::string errorMsg;
    ECF_CHECKM(client_env.get_next_host(errorMsg), errorMsg);
    ECF_CHECKM(client_env.get_next_host(errorMsg), errorMsg);

    fs::remove(empty_host_file);
}

///
/// @brief Verifies that the hosts file policy is all only when ECF_HOSTFILE_POLICY is all, and task when the variable
///        is unset, empty or unknown.
///
ECF_TEST_CASE(test_client_environment_host_file_policy) {
    using namespace ecf::test::scaffold;

    {
        // When no host file policy is specified...

        ClientEnvironment env(false);
        ECF_CHECK(!env.host_file_policy_is_all());
        ECF_CHECK(env.host_file_policy_is_task());
    }

    {
        WithTestEnvironmentVariable policy("ECF_HOSTFILE_POLICY", "");

        ClientEnvironment env(false);
        ECF_CHECK(!env.host_file_policy_is_all());
        ECF_CHECK(env.host_file_policy_is_task());
    }

    {
        WithTestEnvironmentVariable policy("ECF_HOSTFILE_POLICY", "task");

        ClientEnvironment env(false);
        ECF_CHECK(!env.host_file_policy_is_all());
        ECF_CHECK(env.host_file_policy_is_task());
    }

    {
        WithTestEnvironmentVariable policy("ECF_HOSTFILE_POLICY", "all");

        ClientEnvironment env(false);
        ECF_CHECK(env.host_file_policy_is_all());
        ECF_CHECK(!env.host_file_policy_is_task());
    }

    {
        WithTestEnvironmentVariable policy("ECF_HOSTFILE_POLICY", "anything");

        ClientEnvironment env(false);
        ECF_CHECK(!env.host_file_policy_is_all());
        ECF_CHECK(env.host_file_policy_is_task());
    }
}

///
/// @brief Verifies that the default timeouts lie within the minimum and maximum, and that clamp_timeout adjusts values
///        outside that range to the nearest bound.
///
ECF_TEST_CASE(test_client_environment_timeout_bounds) {
    // The bounds must hold in every build configuration (i.e. both DEBUG and release constants)
    ECF_CHECK_LT(ClientEnvironment::MIN_TIMEOUT, ClientEnvironment::MAX_TIMEOUT);
    ECF_CHECK_LE(ClientEnvironment::MIN_TIMEOUT, ClientEnvironment::DEFAULT_TIMEOUT);
    ECF_CHECK_LE(ClientEnvironment::DEFAULT_TIMEOUT, ClientEnvironment::MAX_TIMEOUT);
    ECF_CHECK_LE(ClientEnvironment::MIN_TIMEOUT, ClientEnvironment::DEFAULT_ZOMBIE_TIMEOUT);
    // A zombie timeout larger than the task command timeout would have no effect
    ECF_CHECK_LE(ClientEnvironment::DEFAULT_ZOMBIE_TIMEOUT, ClientEnvironment::DEFAULT_TIMEOUT);

    ECF_CHECK_EQUAL(ClientEnvironment::clamp_timeout(ClientEnvironment::MIN_TIMEOUT - 1),
                    ClientEnvironment::MIN_TIMEOUT);
    ECF_CHECK_EQUAL(ClientEnvironment::clamp_timeout(ClientEnvironment::MIN_TIMEOUT), ClientEnvironment::MIN_TIMEOUT);
    ECF_CHECK_EQUAL(ClientEnvironment::clamp_timeout(ClientEnvironment::MAX_TIMEOUT), ClientEnvironment::MAX_TIMEOUT);
    ECF_CHECK_EQUAL(ClientEnvironment::clamp_timeout(ClientEnvironment::MAX_TIMEOUT + 1),
                    ClientEnvironment::MAX_TIMEOUT);
}

///
/// @brief Verifies that ECF_TIMEOUT and ECF_ZOMBIE_TIMEOUT are used when within range, adjusted to the nearest bound
///        otherwise, and replaced by the defaults when unset.
///
ECF_TEST_CASE(test_client_environment_timeout_from_environment) {
    using namespace ecf::test::scaffold;

    {
        // When no timeout is specified, the defaults are used...

        WithoutTestEnvironmentVariable timeout("ECF_TIMEOUT");
        WithoutTestEnvironmentVariable zombie_timeout("ECF_ZOMBIE_TIMEOUT");

        ClientEnvironment env(false);
        ECF_CHECK_EQUAL(env.max_child_cmd_timeout(), ClientEnvironment::DEFAULT_TIMEOUT);
        ECF_CHECK_EQUAL(env.max_zombie_child_cmd_timeout(), ClientEnvironment::DEFAULT_ZOMBIE_TIMEOUT);
    }

    {
        // When a value within range is specified, it is used as is...

        long within = (ClientEnvironment::MIN_TIMEOUT + ClientEnvironment::MAX_TIMEOUT) / 2;
        WithTestEnvironmentVariable timeout("ECF_TIMEOUT", std::to_string(within));
        WithTestEnvironmentVariable zombie_timeout("ECF_ZOMBIE_TIMEOUT", std::to_string(within));

        ClientEnvironment env(false);
        ECF_CHECK_EQUAL(env.max_child_cmd_timeout(), within);
        ECF_CHECK_EQUAL(env.max_zombie_child_cmd_timeout(), within);
    }

    {
        // When a value below the minimum is specified, it is adjusted to the minimum...

        WithTestEnvironmentVariable timeout("ECF_TIMEOUT", "1");
        WithTestEnvironmentVariable zombie_timeout("ECF_ZOMBIE_TIMEOUT", "1");

        ClientEnvironment env(false);
        ECF_CHECK_EQUAL(env.max_child_cmd_timeout(), ClientEnvironment::MIN_TIMEOUT);
        ECF_CHECK_EQUAL(env.max_zombie_child_cmd_timeout(), ClientEnvironment::MIN_TIMEOUT);
    }

    {
        // When a value above the maximum is specified, it is adjusted to the (shared) maximum...

        std::string above = std::to_string(ClientEnvironment::MAX_TIMEOUT + 1);
        WithTestEnvironmentVariable timeout("ECF_TIMEOUT", above);
        WithTestEnvironmentVariable zombie_timeout("ECF_ZOMBIE_TIMEOUT", above);

        ClientEnvironment env(false);
        ECF_CHECK_EQUAL(env.max_child_cmd_timeout(), ClientEnvironment::MAX_TIMEOUT);
        ECF_CHECK_EQUAL(env.max_zombie_child_cmd_timeout(), ClientEnvironment::MAX_TIMEOUT);
    }
}

#ifndef DEBUG

///
/// @brief Verifies that the default, minimum, maximum and unit documented in the help for ECF_TIMEOUT and
///        ECF_ZOMBIE_TIMEOUT match the constants of the client.
///
ECF_TEST_CASE(test_client_environment_timeout_matches_help_manifest) {
    // The help manifest documents the release defaults; both must be updated together.
    // (DEBUG builds use shorter, test-only values that are deliberately not documented.)

    auto find_variable = [](const std::string& name) -> const nlohmann::json& {
        for (const auto& var : ecf::HelpCatalog::manifest().at("environment_variables")) {
            if (var.at("name").get<std::string>() == name) {
                return var;
            }
        }
        throw std::runtime_error("environment variable not found in help manifest: " + name);
    };

    {
        const auto& var = find_variable("ECF_TIMEOUT");
        ECF_CHECK_EQUAL(var.at("default").get<long>(), ClientEnvironment::DEFAULT_TIMEOUT);
        ECF_CHECK_EQUAL(var.at("minimum").get<long>(), ClientEnvironment::MIN_TIMEOUT);
        ECF_CHECK_EQUAL(var.at("maximum").get<long>(), ClientEnvironment::MAX_TIMEOUT);
        ECF_CHECK_EQUAL(var.at("unit").get<std::string>(), "seconds");
    }

    {
        const auto& var = find_variable("ECF_ZOMBIE_TIMEOUT");
        ECF_CHECK_EQUAL(var.at("default").get<long>(), ClientEnvironment::DEFAULT_ZOMBIE_TIMEOUT);
        ECF_CHECK_EQUAL(var.at("minimum").get<long>(), ClientEnvironment::MIN_TIMEOUT);
        ECF_CHECK_EQUAL(var.at("maximum").get<long>(), ClientEnvironment::MAX_TIMEOUT);
        ECF_CHECK_EQUAL(var.at("unit").get<std::string>(), "seconds");
    }
}
#endif

//
// Password files of the client
//

///
/// @brief Verifies that the client reads the password from the default file under HOME when neither ECF_PASSWD nor
///        ECF_CUSTOM_PASSWD is set.
///
ECF_TEST_CASE(test_client_environment_password_default_file) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));
        }
    }
}

///
/// @brief Verifies that the file named by ECF_PASSWD or ECF_CUSTOM_PASSWD takes precedence over the default password
///        file.
///
ECF_TEST_CASE(test_client_environment_password_explicit_file_over_default_file) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("default"));
            const fs::path explicit_file = environment.root() / "explicit.passwd";
            write_password_file(explicit_file, password_entry("explicit"));
            environment.set(variable.name, explicit_file.string());

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("explicit"));
        }
    }
}

///
/// @brief Verifies that an empty ECF_PASSWD or ECF_CUSTOM_PASSWD disables the default password file, giving an empty
///        password.
///
ECF_TEST_CASE(test_client_environment_password_empty_variable) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            environment.set(variable.name, "");

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that a missing file named by ECF_PASSWD or ECF_CUSTOM_PASSWD gives an empty password, without
///        falling back to the default file.
///
ECF_TEST_CASE(test_client_environment_password_missing_explicit_file) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            environment.set(variable.name, (environment.root() / "does-not-exist.passwd").string());

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that the password is empty, without an error, when no password file is named and the default file
///        does not exist.
///
ECF_TEST_CASE(test_client_environment_password_missing_default_file) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that the default password file is found under HOME, and never under the working directory.
///
ECF_TEST_CASE(test_client_environment_password_default_file_independent_of_working_directory) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            // A decoy, at the same relative path, under the working directory
            const fs::path work = environment.root() / "work";
            write_password_file(work / ".ecflowrc" / variable.default_file, password_entry("decoy"));
            write_password_file(work / variable.default_file, password_entry("decoy"));
            WithCurrentDirectory in_work(work);

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));
        }
    }
}

///
/// @brief Verifies that no default password file is read when HOME is unset, empty or relative.
///
ECF_TEST_CASE(test_client_environment_password_without_home) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name << ", HOME unset") {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            environment.clear("HOME");

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
        ECF_TEST_CONTEXT(variable.name << ", HOME empty") {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            environment.set("HOME", "");
            // An empty HOME must not be taken as the working directory
            WithCurrentDirectory in_home(environment.home());

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
        ECF_TEST_CONTEXT(variable.name << ", HOME relative") {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            // A relative HOME would make the default file depend on the working directory
            environment.set("HOME", "home");
            WithCurrentDirectory in_root(environment.root());

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that the test helper PasswordEnvironment restores the original value of HOME after several changes
///        to it.
///
ECF_TEST_CASE(test_client_environment_password_restores_home) {
    const auto original = ecf::environment::fetch("HOME");
    {
        PasswordEnvironment environment;
        environment.clear("HOME");
        environment.set("HOME", "");
        environment.set("HOME", "elsewhere");
    }
    ECF_CHECK(ecf::environment::fetch("HOME") == original);
}

///
/// @brief Verifies that a directory in place of the default password file is reported by an error naming the variable
///        and the file.
///
ECF_TEST_CASE(test_client_environment_password_file_not_regular) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            // A directory where the default file is expected
            fs::create_directories(environment.default_file(variable));

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            try {
                password_of(client, variable);
                ECF_CHECKM(false, "a password file that is not a regular file is reported");
            }
            catch (const std::runtime_error& e) {
                const std::string message = e.what();
                ECF_CHECKM(message.find(variable.name) != std::string::npos,
                           {"the error names the variable: ", message});
                ECF_CHECKM(message.find(environment.default_file(variable).string()) != std::string::npos,
                           {"the error names the file: ", message});
            }
        }
    }
}

///
/// @brief Verifies that the null device is accepted as an explicit password file, and gives an empty password.
///
ECF_TEST_CASE(test_client_environment_password_file_null_device) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            environment.set(variable.name, "/dev/null");

            // The null device reads as an empty file, which provides the empty password
            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that a default password file that is a symbolic link to the null device gives an empty password.
///
ECF_TEST_CASE(test_client_environment_password_file_link_to_null_device) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            const auto link = environment.default_file(variable);
            fs::create_directories(link.parent_path());
            fs::create_symlink("/dev/null", link);

            // The null device is recognised through a link to it, here the default file
            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that a request made with an invalid password file fails with an error naming the variable and the
///        file, and not with a connection error.
///
ECF_TEST_CASE(test_client_invoker_password_file_error_not_reported_as_connection_error) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), "not a password file\n");

            ClientInvoker client(std::string(ecf::string_constants::localhost), password_port);
            client.set_throw_on_error(false);
            client.set_connection_attempts(1);
            if (variable.custom) {
                client.set_user_name(password_user);
            }
            // The error on the password file is reported as such, not as a connection error
            ECF_CHECK(client.getDefs() != 0);
            const std::string message = client.errorMsg();
            ECF_CHECKM(message.find(variable.name) != std::string::npos, {"the error names the variable: ", message});
            ECF_CHECKM(message.find(environment.default_file(variable).string()) != std::string::npos,
                       {"the error names the file: ", message});
            ECF_CHECKM(message.find("Failed to connect") == std::string::npos,
                       {"the error is not a connection error: ", message});
        }
    }
}

///
/// @brief Verifies that the first line of the error on an invalid password file, default or explicit, names the file
///        and the variable concerned, and not the other variable.
///
ECF_TEST_CASE(test_client_environment_password_invalid_file) {
    for (const auto& variable : password_variables) {
        for (const bool is_default : {true, false}) {
            ECF_TEST_CONTEXT(variable.name << (is_default ? ", default file" : ", explicit file")) {
                PasswordEnvironment environment;
                const fs::path file =
                    is_default ? environment.default_file(variable) : environment.root() / "explicit.passwd";
                write_password_file(file, "not a password file\n");
                if (!is_default) {
                    environment.set(variable.name, file.string());
                }

                ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
                try {
                    password_of(client, variable);
                    ECF_CHECKM(false, "an invalid password file is reported");
                }
                catch (const std::runtime_error& e) {
                    // The first line is the client's own; the lines after it are the details of the parser
                    const std::string message = e.what();
                    const std::string first   = message.substr(0, message.find('\n'));
                    const std::string other   = variable.custom ? "ECF_PASSWD" : "ECF_CUSTOM_PASSWD";
                    ECF_CHECKM(first.find(variable.name) != std::string::npos,
                               {"the error names the variable: ", first});
                    ECF_CHECKM(first.find(" " + other) == std::string::npos,
                               {"the error does not name the other variable: ", first});
                    ECF_CHECKM(first.find(file.string()) != std::string::npos, {"the error names the file: ", first});
                }
            }
        }
    }
}

///
/// @brief Verifies that the password is empty when the password file has an entry for the user and host, but for
///        another port.
///
ECF_TEST_CASE(test_client_environment_password_no_entry_for_host_and_port) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret", "4152"));

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that a password set with set_password takes precedence over the one of the default password file.
///
ECF_TEST_CASE(test_client_environment_password_explicit_over_default_file) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("default"));

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            client.set_password("explicit");
            ECF_CHECK_EQUAL(password_of(client, variable), "explicit");
        }
    }
}

///
/// @brief Verifies that a password set with set_password is kept when the client changes to another host and port.
///
ECF_TEST_CASE(test_client_environment_password_explicit_kept_on_change_of_server) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            client.set_password("explicit");
            ECF_CHECK_EQUAL(password_of(client, variable), "explicit");

            client.set_host_port("remote1.example.org", "4152");
            ECF_CHECK_EQUAL(password_of(client, variable), "explicit");
        }
    }
}

///
/// @brief Verifies that a password set with set_password replaces the one already read from a file, and is kept on a
///        change of server.
///
ECF_TEST_CASE(test_client_environment_password_explicit_after_file_kept_on_change_of_server) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));

            // An explicit password replaces the password read from the file, and is not discarded with it
            client.set_password("explicit");
            client.set_host_port("remote1.example.org", "4152");
            ECF_CHECK_EQUAL(password_of(client, variable), "explicit");
        }
    }
}

///
/// @brief Verifies that the password read from a file for the login user is not used for the custom user selected
///        afterwards, who gets the password of the custom file.
///
ECF_TEST_CASE(test_client_environment_password_from_file_discarded_on_change_of_user) {
    PasswordEnvironment environment;
    const std::string login = get_login_name();
    write_password_file(environment.default_file(password_variables.front()),
                        "4.5.0\n" + login + " localhost " + password_port + " login-secret\n");
    write_password_file(environment.default_file(password_variables.back()), password_entry("custom-secret"));

    ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
    ECF_CHECK_EQUAL(client.get_user_password(login), PasswordEncryption::encrypt("login-secret", login));

    // The password of the login user is not taken as that of the custom user
    client.set_user_name(password_user);
    ECF_CHECK_EQUAL(client.get_custom_user_password(password_user), encrypted("custom-secret"));
}

///
/// @brief Verifies that the password read from a file is discarded when the client changes to a port without an entry,
///        and read again on return to the first port.
///
ECF_TEST_CASE(test_client_environment_password_from_file_discarded_on_change_of_server) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            // Named explicitly, so that the discard is independent of the default file
            environment.set(variable.name, environment.default_file(variable).string());

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));

            client.set_host_port(ecf::string_constants::localhost, "4152");
            ECF_CHECK_EQUAL(password_of(client, variable), "");

            client.set_host_port(ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));
        }
    }
}

///
/// @brief Verifies that a change of ECF_PASSWD or ECF_CUSTOM_PASSWD after a password was read takes effect, including
///        the empty value that disables the files.
///
ECF_TEST_CASE(test_client_environment_password_from_file_follows_the_selected_file) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            const fs::path other_file = environment.root() / "other";
            write_password_file(other_file, password_entry("other"));

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));

            // Another file selected later provides its own password
            environment.set(variable.name, other_file.string());
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("other"));

            // The empty value disables the password files, also after a password was read from one
            environment.set(variable.name, "");
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

///
/// @brief Verifies that a relative path in ECF_PASSWD or ECF_CUSTOM_PASSWD is resolved again when the working directory
///        changes.
///
ECF_TEST_CASE(test_client_environment_password_from_relative_file_follows_the_working_directory) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            const fs::path first  = environment.root() / "first";
            const fs::path second = environment.root() / "second";
            const fs::path third  = environment.root() / "third";
            fs::create_directories(first);
            fs::create_directories(second);
            fs::create_directories(third);
            write_password_file(first / "credentials", password_entry("secret"));
            write_password_file(second / "credentials", password_entry("other"));
            environment.set(variable.name, "credentials");

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            {
                WithCurrentDirectory in_first(first);
                ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));
            }
            {
                // The same relative path names the file of the new working directory
                WithCurrentDirectory in_second(second);
                ECF_CHECK_EQUAL(password_of(client, variable), encrypted("other"));
            }
            {
                // A relative path that names no file there provides the empty password
                WithCurrentDirectory in_third(third);
                ECF_CHECK_EQUAL(password_of(client, variable), "");
            }
        }
    }
}

///
/// @brief Verifies that a default password file that is a symbolic link to itself is reported by an error naming the
///        variable and the file.
///
ECF_TEST_CASE(test_client_environment_password_file_link_loop) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            const auto link = environment.default_file(variable);
            fs::create_directories(link.parent_path());
            fs::create_symlink(link.filename(), link);

            // A link to itself cannot be followed: the error names the variable and the file
            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EXCEPTION(password_of(client, variable), std::runtime_error, [&](const std::runtime_error& e) {
                const std::string message = e.what();
                return message.find(variable.name) != std::string::npos &&
                       message.find(link.string()) != std::string::npos;
            });
        }
    }
}

///
/// @brief Verifies that the password read from a file for the first server is not used after the client moves on to a
///        host of the hosts file.
///
ECF_TEST_CASE(test_client_environment_password_from_file_discarded_on_hosts_file_failover) {
    for (const auto& variable : password_variables) {
        ECF_TEST_CONTEXT(variable.name) {
            PasswordEnvironment environment;
            write_password_file(environment.default_file(variable), password_entry("secret"));
            // Named explicitly, so that the discard is independent of the default file
            environment.set(variable.name, environment.default_file(variable).string());
            const fs::path hosts_file = environment.root() / "hosts";
            write_password_file(hosts_file, "remote1.example.org:" + password_port + "\n");
            environment.set("ECF_HOSTFILE", hosts_file.string());

            ClientEnvironment client(false, ecf::string_constants::localhost, password_port);
            ECF_CHECK_EQUAL(password_of(client, variable), encrypted("secret"));

            std::string error;
            ECF_REQUIREM(client.get_next_host(error), {"the hosts file is read: ", error});
            ECF_REQUIRE_EQUAL(client.host(), "remote1.example.org");
            ECF_CHECK_EQUAL(password_of(client, variable), "");
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
