// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <list>
#include <optional>
#include <string>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "PortTaker.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/PasswdFile.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_CustomUser)

// ************************************************************************************
// Note: If you make edits to node tree, they will have no effect until the server is rebuilt
//
// Note: To test HPUX->Linux, invoke serve on (Linux/HPUX) and the client cmds on other system
//       On the client side set ECF_HOST to machine name. To allow further testing if ECF_HOST
//       is specified then *do not* shutdown the server
// ************************************************************************************

///
/// @brief Sets ECF_CUSTOM_PASSWD to the given password file and ECF_USER to the login name, restoring their previous
///        values, or their absence, on destruction.
///
class Add_ECF_CUSTOM_PASSWD_and_ECF_USER_env {
public:
    ///
    /// @brief Sets ECF_CUSTOM_PASSWD and ECF_USER, for the lifetime of the instance.
    ///
    /// @param[in] passwd_file The custom password file
    ///
    explicit Add_ECF_CUSTOM_PASSWD_and_ECF_USER_env(const std::string& passwd_file)
        : custom_passwd_("ECF_CUSTOM_PASSWD", passwd_file),
          user_("ECF_USER", get_login_name()) {}

private:
    ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd_;
    ecf::test::scaffold::WithTestEnvironmentVariable user_;
};

///
/// @brief Verifies that a server with a custom password file accepts the commands of a listed user, and refuses those
///        of an unlisted one until the user is changed back.
///
ECF_TEST_CASE(test_custom_user) {
    Host the_host;
    std::string host = ClientEnvironment::hostSpecified();
    std::string passwd_file;
    std::string passwd = "xxxx";
    if (!host.empty()) {
        // The test only works if server is started locally.
        std::cout << "...Client:: ...test_custom_user ignoring when HOST specified\n";
        return;
    }

    { // *** Need a separate scope so that server shuts down whilst password file is *STILL* present
        // *** Otherwise terminate of server will fail. i.e ECF_PASSWORD is still valid

        // Set ECF_USER and ECF_PASSWD environment variable. Use same file for client and server
        // add on construction, and remove at destruction.
        std::optional<Add_ECF_CUSTOM_PASSWD_and_ECF_USER_env> custom_user;
        const AvailablePort available([&](const std::string& port) {
            fs::remove(passwd_file); // that of a port tried before, if any
            passwd_file = the_host.ecf_custom_passwd_file(port);
            // Create a valid passwd file; Before server start; make sure server closes before password file is deleted:
            std::string errorMsg;
            ECF_REQUIREM(PasswdFile::createWithAccess(passwd_file, the_host.name(), port, passwd, errorMsg), errorMsg);
            ECF_REQUIREM(fs::exists(passwd_file), "passwd file NOT created");
            custom_user.emplace(passwd_file);
        });

        // This will remove check pt and backup file before server start,
        // to avoid the server from loading previous test data
        // make sure server closes before password file is deleted:
        InvokeServer invokeServer("Client:: ...test_custom_user", available);
        ECF_REQUIREM(invokeServer.server_started(),
                     {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});

        ClientInvoker theClient(invokeServer.host(), invokeServer.port());
        theClient.set_throw_on_error(false);

        // Invoking a client request that requires authorisation
        ECF_REQUIREM(theClient.reloadcustompasswdfile() == 0,
                     {CtsApi::reloadcustompasswdfile(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.shutdownServer() == 0,
                     {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.haltServer() == 0, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_REQUIREM(theClient.restartServer() == 0,
                     {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});

        // Change to a user not in password file
        theClient.set_user_name(
            "dodgy_geezer"); // this should clear password, so that its reloaded when *next* cmd runs

        // all client command should now *FAIL*.
        ECF_CHECKM(theClient.reloadcustompasswdfile() == 1, {CtsApi::reloadcustompasswdfile(), " should return 1\n"});
        ECF_CHECKM(theClient.delete_all() == 1,
                   {CtsApi::to_string(CtsApi::delete_node()), " should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.shutdownServer() == 1,
                   {CtsApi::shutdownServer(), " should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.haltServer() == 1, {CtsApi::haltServer(), " should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.restartServer() == 1,
                   {CtsApi::restartServer(), " should return 0\n", theClient.errorMsg()});

        // reset to a valid user again:
        theClient.set_user_name(
            get_login_name()); // this should clear password, so that its reloaded when *next* cmd runs

        // all client command should now pass. Invoking a client request that requires authorisation
        ECF_CHECKM(theClient.reloadcustompasswdfile() == 0, {CtsApi::reloadcustompasswdfile(), " should return 0\n"});
        ECF_CHECKM(theClient.shutdownServer() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.getDefs() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.sync_local() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.news_local() == 0, {"should return 0\n", theClient.errorMsg()});

        // terminate server with a valid valid user since ECF_PASSWORD/ECF_USER is still in effect.
    }

    // Remove the white list file. Comment out for debug
    fs::remove(passwd_file);
}

///
/// @brief Verifies that a client with a user name authenticates with the custom password file under HOME when
///        ECF_CUSTOM_PASSWD is not set.
///
ECF_TEST_CASE(test_default_custom_passwd_file_of_client) {
    using namespace ecf::test::scaffold;

    ecf::Host the_host;
    if (!ClientEnvironment::hostSpecified().empty()) {
        // The test only works if server is started locally.
        std::cout << "...Client:: ...test_default_custom_passwd_file_of_client ignoring when HOST specified\n";
        return;
    }

    // The password file of the server, in a fresh directory removed with it, whatever the outcome of the test; the
    // server is given the file explicitly, through ECF_CUSTOM_PASSWD (see below)
    auto server_directory = MakeDirectory{}.create();
    std::string passwd_file;

    // The client reads only its default file, $HOME/.ecflowrc/ecf.custom_passwd
    auto home = MakeDirectory{}.create();
    fs::create_directories(home.path() / ".ecflowrc");
    WithTestEnvironmentVariable with_home("HOME", home.path().string());
    WithoutTestEnvironmentVariable without_passwd("ECF_PASSWD");
    WithoutTestEnvironmentVariable without_custom_passwd("ECF_CUSTOM_PASSWD");
    WithoutTestEnvironmentVariable without_user("ECF_USER");

    {
        // The harness client, which starts and terminates the server, names the server file explicitly, so that
        // the start and the end of the server do not depend on the default file of the client
        std::list<WithTestEnvironmentVariable> explicit_files;
        auto name_the_server_file = [&]() {
            explicit_files.emplace_back("ECF_CUSTOM_PASSWD", fs::absolute(passwd_file).string());
            explicit_files.emplace_back("ECF_USER", get_login_name());
        };
        const AvailablePort available([&](const std::string& port) {
            passwd_file =
                (server_directory.path() / (the_host.name() + "." + port + "." + Ecf::CUSTOM_PASSWD_FILE())).string();
            std::string errorMsg;
            ECF_REQUIREM(PasswdFile::createWithAccess(passwd_file, the_host.name(), port, "xxxx", errorMsg), errorMsg);
            fs::copy_file(
                passwd_file, home.path() / ".ecflowrc" / "ecf.custom_passwd", fs::copy_options::overwrite_existing);
            explicit_files.clear();
            name_the_server_file();
        });

        InvokeServer invokeServer("Client:: ...test_default_custom_passwd_file_of_client", available);
        ECF_REQUIREM(invokeServer.server_started(),
                     {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});
        explicit_files.clear(); // from here on, the client has only its default file

        ClientInvoker theClient(invokeServer.host(), invokeServer.port());
        theClient.set_throw_on_error(false);
        // A user name given to the client makes it a custom user
        theClient.set_user_name(get_login_name());

        // Invoking client requests that require authorisation
        ECF_CHECKM(theClient.delete_all() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.haltServer() == 0, {"should return 0\n", theClient.errorMsg()});
        ECF_CHECKM(theClient.restartServer() == 0, {"should return 0\n", theClient.errorMsg()});

        name_the_server_file();
    }
}

///
/// @brief Verifies that a server whose port is taken before it starts is started on another port also for a custom
/// user,
///        who has a password for the port taken only.
///
ECF_TEST_CASE(test_custom_user_moves_to_another_port_when_the_port_is_taken) {
    using namespace ecf::test::scaffold;

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "Ignoring test when ECF_HOST specified..." << std::endl;
        return;
    }

    const auto directory = MakeDirectory{}.create();
    const ecf::Host host;
    ecf::test::PortTaker taker;
    int tried = 0;
    std::optional<Add_ECF_CUSTOM_PASSWD_and_ECF_USER_env> custom_user;
    const AvailablePort available([&](const std::string& port) {
        const auto file = directory.path() / (port + ".custom_passwd");
        std::string error;
        ECF_REQUIREM(PasswdFile::createWithAccess(file.string(), host.name(), port, "xxxx", error), error);
        custom_user.reset();
        custom_user.emplace(file.string());
        if (++tried == 1) {
            taker.take(port);
        }
    });

    InvokeServer server("Client:: ...test_custom_user_moves_to_another_port_when_the_port_is_taken", available);
    ECF_REQUIREM(server.server_started(), {"Server failed to start on ", server.host(), ":", server.port()});
    ECF_CHECK_GE(tried, 2);

    ClientInvoker client(server.host(), server.port());
    client.set_throw_on_error(false);
    ECF_CHECKM(client.pingServer() == 0, client.errorMsg());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
