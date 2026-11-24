// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>
#include <tuple>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_PersonaCmd)

namespace {

// Custom users, authenticated by the custom password file; none of them is an account of the host
const std::string writer   = "ecfpersonawriter";   // write access
const std::string reader   = "ecfpersonareader";   // read access only (white list)
const std::string stranger = "ecfpersonastranger"; // no access (neither in the white list nor in PERMISSIONS)

std::string as_content(const std::vector<std::string>& lines) {
    std::string content;
    for (const auto& line : lines) {
        content += line + "\n";
    }
    return content;
}

///
/// @brief The custom password file of a test server, authenticating the login and the custom users.
///
struct Credentials
{
    Host host;
    std::string port  = SCPort::next();
    std::string login = get_login_name();

    std::string passwd_content() const {
        std::vector<std::string> lines{"4.5.0"};
        for (const auto& user : {login, writer, reader, stranger}) {
            lines.push_back(user + " " + host.name() + " " + port + " xxxx");
            lines.push_back(user + " localhost " + port + " xxxx");
        }
        return as_content(lines);
    }
};

std::string server_defs(ClientInvoker& client, const std::string& login) {
    client.set_user_name(login);
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    return ecf::as_string(*client.defs(), PrintStyle::MIGRATE);
}

/// Checks that the server accepts a read by the user, with the expected reply
void check_read(ClientInvoker& client, const std::string& user, const std::string& path, const std::string& expected) {
    client.set_user_name(user);
    BOOST_REQUIRE_MESSAGE(client.persona("read", path) == 0, user << " read " << path << ": " << client.errorMsg());
    BOOST_CHECK_EQUAL(client.get_string(), expected);
}

/// Checks that the server refuses the operation for the expected reason, leaving its definitions unchanged
void check_refused(ClientInvoker& client,
                   const std::string& login,
                   const std::string& user,
                   const std::string& op,
                   const std::string& path,
                   const std::string& value,
                   const std::string& expected_in_reason) {
    const std::string before = server_defs(client, login);
    client.set_user_name(user);
    BOOST_CHECK_MESSAGE(client.persona(op, path, value) == 1, "Expected " << user << " " << op << " to be refused");
    BOOST_CHECK_MESSAGE(client.errorMsg().find(expected_in_reason) != std::string::npos,
                        "Unexpected error for " << user << " " << op << ": " << client.errorMsg());
    BOOST_CHECK_EQUAL(server_defs(client, login), before);
}

} // namespace

BOOST_AUTO_TEST_CASE(test_persona_operations_with_the_white_list) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_persona_operations_with_the_white_list ignored when HOST specified\n";
        return; // the password and white list files must be set up for the server
    }

    Credentials credentials;
    const auto& login = credentials.login;
    ecf::test::scaffold::WithTestFile passwd(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_custom_passwd_file(credentials.port)},
        credentials.passwd_content());
    ecf::test::scaffold::WithTestFile lists(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_lists_file(credentials.port)},
        as_content({"4.4.14", login, writer, "-" + reader}));
    ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", passwd.path().string());

    InvokeServer invokeServer("Client:: ...test_persona_operations_with_the_white_list", credentials.port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    client.set_user_name(login);

    defs_ptr defs = Defs::create();
    defs->add_suite("s")->add_family("f")->add_task("t");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());

    // Each operation, by a user with write access; a user without an OS account is accepted (R-MOD-0050)
    check_read(client, writer, "/s/f/t", "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s", "ecfnosuchaccount1958") == 0, client.errorMsg());
    check_read(client, writer, "/s/f/t", "persona=<n/a>\neffective=ecfnosuchaccount1958\norigin=/s");
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("update", "/s", "alice") == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s/f/t", "bob") == 0, client.errorMsg());
    check_read(client, writer, "/s", "persona=alice\neffective=alice\norigin=/s");
    check_read(client, writer, "/s/f", "persona=<n/a>\neffective=alice\norigin=/s");
    check_read(client, writer, "/s/f/t", "persona=bob\neffective=bob\norigin=/s/f/t");
    BOOST_CHECK(server_defs(client, login).find("persona bob") != std::string::npos);
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("remove", "/s/f/t") == 0, client.errorMsg());
    check_read(client, writer, "/s/f/t", "persona=<n/a>\neffective=alice\norigin=/s");

    // Refusals of the server, reported to the client
    check_refused(client, login, writer, "create", "/s", "bob", "already");
    check_refused(client, login, writer, "remove", "/s/f", "", "no Persona");
    check_refused(client, login, writer, "read", "/s/nosuchnode", "", "Cannot find node");

    // Wrong credentials of a user with write access: the server refuses to authenticate the request
    for (const auto& [op, path, value] : std::initializer_list<std::tuple<std::string, std::string, std::string>>{
             {"read", "/s", ""}, {"create", "/s/f", "bob"}, {"update", "/s", "bob"}, {"remove", "/s", ""}}) {
        const std::string before = server_defs(client, login);
        client.set_user_name(writer);
        client.set_password("wrong");
        BOOST_CHECK_MESSAGE(client.persona(op, path, value) == 1, "Expected " << op << " to be refused");
        BOOST_CHECK_MESSAGE(client.errorMsg().find("Command not accepted") != std::string::npos &&
                                client.errorMsg().find("uthentication") != std::string::npos,
                            "Unexpected error for " << op << ": " << client.errorMsg());
        client.set_user_name(login); // reloads the password of the login
        BOOST_CHECK_EQUAL(server_defs(client, login), before);
    }

    // R-CMD-0300 and R-CMD-0310 with the white list: read needs read access, the changes write access
    check_read(client, reader, "/s/f", "persona=<n/a>\neffective=alice\norigin=/s");
    check_refused(client, login, reader, "create", "/s/f", "bob", "Insufficient permissions");
    check_refused(client, login, reader, "update", "/s", "bob", "Insufficient permissions");
    check_refused(client, login, reader, "remove", "/s", "", "Insufficient permissions");
    check_refused(client, login, stranger, "read", "/s", "", "Insufficient permissions");
    check_refused(client, login, stranger, "create", "/s/f", "bob", "Insufficient permissions");

    client.set_user_name(login);
}

BOOST_AUTO_TEST_CASE(test_persona_operations_with_permissions) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_persona_operations_with_permissions ignored when HOST specified\n";
        return; // the password file must be set up for the server
    }

    // No white list: the PERMISSIONS of the nodes apply
    Credentials credentials;
    const auto& login = credentials.login;
    ecf::test::scaffold::WithTestFile passwd(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_custom_passwd_file(credentials.port)},
        credentials.passwd_content());
    ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", passwd.path().string());

    InvokeServer invokeServer("Client:: ...test_persona_operations_with_permissions", credentials.port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    client.set_user_name(login);

    defs_ptr defs = Defs::create();
    auto s        = defs->add_suite("s");
    s->addVariable(Variable("PERMISSIONS", login + "," + writer));
    s->add_family("f");
    defs->add_suite("open")->add_family("f");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());

    // A user listed in PERMISSIONS reads and changes
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s/f", "alice") == 0, client.errorMsg());
    check_read(client, writer, "/s/f", "persona=alice\neffective=alice\norigin=/s/f");

    // A user not listed can neither read nor change, there
    check_refused(client, login, stranger, "read", "/s/f", "", "Insufficient permissions");
    check_refused(client, login, stranger, "create", "/s", "bob", "Insufficient permissions");
    check_refused(client, login, stranger, "update", "/s/f", "bob", "Insufficient permissions");
    check_refused(client, login, stranger, "remove", "/s/f", "", "Insufficient permissions");

    // ... but can on a suite without PERMISSIONS
    client.set_user_name(stranger);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/open/f", "bob") == 0, client.errorMsg());
    check_read(client, stranger, "/open/f", "persona=bob\neffective=bob\norigin=/open/f");

    client.set_user_name(login);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
