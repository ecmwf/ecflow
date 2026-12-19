// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <list>
#include <string>

#include <boost/test/unit_test.hpp>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/PasswdFile.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_PasswdFile)

// ************************************************************************************
// Note: If you make edits to node tree, they will have no effect until the server is rebuilt
//
// Note: To test HPUX->Linux, invoke serve on (Linux/HPUX) and the client cmds on other system
//       On the client side set ECF_HOST to machine name. To allow further testing if ECF_HOST
//       is specified then *do not* shutdown the server
// ************************************************************************************

///
/// @brief Sets ECF_PASSWD to the given password file, restoring its previous value, or its absence, on destruction.
///
class Add_ECF_PASSWD_env {
public:
    ///
    /// @brief Sets ECF_PASSWD to the given password file, for the lifetime of the instance.
    ///
    /// @param[in] passwd_file The password file
    ///
    explicit Add_ECF_PASSWD_env(const std::string& passwd_file)
        : passwd_("ECF_PASSWD", passwd_file) {}

private:
    ecf::test::scaffold::WithTestEnvironmentVariable passwd_;
};

BOOST_AUTO_TEST_CASE(test_loading_of_passwd) {
    ECF_NAME_THIS_TEST();

    Host the_host;
    std::string host        = ClientEnvironment::hostSpecified();
    std::string port        = SCPort::next();
    std::string passwd_file = the_host.ecf_passwd_file(port);
    std::string passwd      = "xxxx";
    if (host.empty()) {
        // make sure NO passed file is present before the server is started.
        // Only do this locally, as passwd file on remote machine may not be accessible
        fs::remove(passwd_file);
    }
    else {
        // The test only works if server is started locally.
        std::cout << "...Client:: ...test_loading_of_passwd ignoring when HOST specified\n";
        return;
    }

    // cout << "passwd_file " << passwd_file << "\n";

    // Set ECF_PASSWD environment variable. Use same file for client and server
    // add on construction, and remove at destruction.
    Add_ECF_PASSWD_env ecf_passwd(passwd_file);

    // Create a valid passwd file; Before server start
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(PasswdFile::createWithAccess(passwd_file, the_host.name(), port, passwd, errorMsg), errorMsg);

    // This will remove check pt and backup file before server start,
    // to avoid the server from loading previous test data
    InvokeServer invokeServer("Client:: ...test_loading_of_passwd", port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    theClient.set_throw_on_error(false);

    BOOST_REQUIRE_MESSAGE(theClient.delete_all() == 0,
                          CtsApi::to_string(CtsApi::delete_node()) << " should return 0\n"
                                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                          CtsApi::shutdownServer() << " should return 0\n"
                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                          CtsApi::haltServer() << " should return 0\n"
                                               << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                          CtsApi::restartServer() << " should return 0\n"
                                                  << theClient.errorMsg());

    // reloading the same passwd file succeed.
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 0, CtsApi::reloadpasswdfile() << " should return 1\n");

    // Invoking a client request that requires authorisation
    BOOST_CHECK_MESSAGE(theClient.shutdownServer() == 0, "should return 0\n" << theClient.errorMsg());
    BOOST_CHECK_MESSAGE(theClient.getDefs() == 0, "should return 0\n" << theClient.errorMsg());
    BOOST_CHECK_MESSAGE(theClient.sync_local() == 0, "should return 0\n" << theClient.errorMsg());
    BOOST_CHECK_MESSAGE(theClient.news_local() == 0, "should return 0\n" << theClient.errorMsg());

    // clear the password file.
    errorMsg.clear();
    BOOST_REQUIRE_MESSAGE(PasswdFile::clear(passwd_file, errorMsg), errorMsg);

    // reload the password file, which is now empty
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 0, CtsApi::reloadpasswdfile() << " should return 1\n");

    // all client command should now *FAIL*.
    BOOST_CHECK_MESSAGE(theClient.shutdownServer() == 1, "should return 1\n");
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 1, CtsApi::reloadpasswdfile() << " should return 1\n");

    // Remove the white list file. Comment out for debug
    fs::remove(passwd_file);
}

BOOST_AUTO_TEST_CASE(test_loading_of_passwd_fail) {
    ECF_NAME_THIS_TEST();

    // TEST user *MUST* be in ECF_PASSWD file, into order to *ALLOW* reloadpasswdfile
    Host the_host;
    std::string host        = ClientEnvironment::hostSpecified();
    std::string port        = SCPort::next();
    std::string passwd_file = the_host.ecf_passwd_file(port);
    std::string passwd      = "xxxx";
    if (host.empty()) {
        // make sure NO passed file is present before the server is started.
        // Only do this locally, as passwd file on remote machine may not be accessible
        fs::remove(passwd_file);
    }
    else {
        // The test only works if server is started locally.
        std::cout << "...Client:: ...test_loading_of_passwd_fail ignoring when HOST specified\n";
        return;
    }

    // Set ECF_PASSWD environment variable. Use same file for client and server
    // add on construction, and remove at destruction.
    Add_ECF_PASSWD_env ecf_passwd(passwd_file);

    // This will remove check pt and backup file before server start,
    // to avoid the server from loading previous test data
    InvokeServer invokeServer("Client:: ...test_loading_of_passwd_fail", port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    /// Passwd file is specified but does not exist. Command to succeed
    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    theClient.set_throw_on_error(false);

    BOOST_REQUIRE_MESSAGE(theClient.delete_all() == 0,
                          CtsApi::to_string(CtsApi::delete_node()) << " should return 0\n"
                                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                          CtsApi::shutdownServer() << " should return 0\n"
                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                          CtsApi::haltServer() << " should return 0\n"
                                               << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                          CtsApi::restartServer() << " should return 0\n"
                                                  << theClient.errorMsg());

    // OK now test passwd file functionality
    // The passwd file should not exist, hence reload SHOULD fail. i.e because we deleted it earlier
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 1, CtsApi::reloadpasswdfile() << " should return 1\n");

    // Create a valid passwd file; For the FIRST time:
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(PasswdFile::createWithAccess(passwd_file, the_host.name(), port, passwd, errorMsg), errorMsg);

    //  Reload should STILL fail. Since reloadpasswdfile *ITSELF* requires authentication.
    //  Hence user *MUST* be in ECF_PASSWD file, into order to *ALLOW* reloadpasswdfile
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 1,
                          CtsApi::reloadpasswdfile() << " should return 1\n"
                                                     << theClient.errorMsg());

    // Remove the white list file. Comment out for debug
    fs::remove(passwd_file);
}

BOOST_AUTO_TEST_CASE(test_group_rejected_as_a_whole_is_a_single_coded_error) {
    ECF_NAME_THIS_TEST();

    Host the_host;
    if (!ClientEnvironment::hostSpecified().empty()) {
        return; // the passwd file of a remote server may not be accessible
    }
    std::string port        = SCPort::next();
    std::string passwd_file = the_host.ecf_passwd_file(port);
    fs::remove(passwd_file);

    // The client and the server share the file, so the client caches a password the server accepts
    Add_ECF_PASSWD_env ecf_passwd(passwd_file);
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(PasswdFile::createWithAccess(passwd_file, the_host.name(), port, "xxxx", errorMsg), errorMsg);

    InvokeServer invokeServer("Client:: ...test_group_rejected_as_a_whole_is_a_single_coded_error", port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 0, theClient.errorMsg());

    // With an emptied passwd file reloaded, the server rejects the whole group before any child runs,
    // replying with a single ErrorCmd rather than a group of child replies
    BOOST_REQUIRE_MESSAGE(PasswdFile::clear(passwd_file, errorMsg), errorMsg);
    BOOST_REQUIRE_MESSAGE(theClient.reloadpasswdfile() == 0, theClient.errorMsg());

    const std::string request = "suspend /no_such_suite; resume /no_such_suite";
    try {
        theClient.group(request);
        BOOST_FAIL("Expected the server to reject the whole group");
    }
    catch (const ecf::GroupError&) {
        BOOST_FAIL("A group rejected before its children run is not a GroupError");
    }
    catch (const ecf::CodedError& error) {
        BOOST_CHECK_EQUAL(error.code(), static_cast<int>(ecf::ErrorCode::UNCLASSIFIED));
        BOOST_CHECK_MESSAGE(error.message().find("Command not accepted") != std::string::npos, error.message());
    }

    theClient.set_throw_on_error(false);
    BOOST_CHECK_EQUAL(theClient.group(request), 1);
    BOOST_CHECK(theClient.server_reply().has_error_code());
    BOOST_CHECK(!theClient.server_reply().group_reply());
    BOOST_CHECK(theClient.server_reply().group_errors().empty());

    fs::remove(passwd_file);
}

BOOST_AUTO_TEST_CASE(test_default_passwd_file_of_client) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    ecf::Host the_host;
    if (!ClientEnvironment::hostSpecified().empty()) {
        // The test only works if server is started locally.
        std::cout << "...Client:: ...test_default_passwd_file_of_client ignoring when HOST specified\n";
        return;
    }

    // The password file of the server, in a fresh directory removed with it, whatever the outcome of the test; the
    // server is given the file explicitly, through ECF_PASSWD (see below)
    std::string port      = SCPort::next();
    auto server_directory = MakeDirectory{}.create();
    std::string passwd_file =
        (server_directory.path() / (the_host.name() + "." + port + "." + Ecf::PASSWD_FILE())).string();
    {
        std::string errorMsg;
        BOOST_REQUIRE_MESSAGE(PasswdFile::createWithAccess(passwd_file, the_host.name(), port, "xxxx", errorMsg),
                              errorMsg);
    }

    // The client reads only its default file, $HOME/.ecflowrc/ecf.passwd
    auto home = MakeDirectory{}.create();
    fs::create_directories(home.path() / ".ecflowrc");
    fs::copy_file(passwd_file, home.path() / ".ecflowrc" / "ecf.passwd");
    WithTestEnvironmentVariable with_home("HOME", home.path().string());
    WithoutTestEnvironmentVariable without_passwd("ECF_PASSWD");
    WithoutTestEnvironmentVariable without_custom_passwd("ECF_CUSTOM_PASSWD");
    WithoutTestEnvironmentVariable without_user("ECF_USER");

    {
        // The harness client, which starts and terminates the server, names the server file explicitly, so that
        // the start and the end of the server do not depend on the default file of the client
        std::list<WithTestEnvironmentVariable> explicit_files;
        auto name_the_server_file = [&]() {
            explicit_files.emplace_back("ECF_PASSWD", fs::absolute(passwd_file).string());
        };
        name_the_server_file();

        InvokeServer invokeServer("Client:: ...test_default_passwd_file_of_client", port);
        BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                              "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());
        explicit_files.clear(); // from here on, the client has only its default file

        ClientInvoker theClient(invokeServer.host(), invokeServer.port());
        theClient.set_throw_on_error(false);

        // Invoking client requests that require authorisation
        BOOST_CHECK_MESSAGE(theClient.delete_all() == 0, "should return 0\n" << theClient.errorMsg());
        BOOST_CHECK_MESSAGE(theClient.haltServer() == 0, "should return 0\n" << theClient.errorMsg());
        BOOST_CHECK_MESSAGE(theClient.restartServer() == 0, "should return 0\n" << theClient.errorMsg());

        name_the_server_file();
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
