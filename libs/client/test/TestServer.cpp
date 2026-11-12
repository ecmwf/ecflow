// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>

#include <boost/test/unit_test.hpp>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_Server)

BOOST_AUTO_TEST_CASE(test_replace_mirrored_and_local_tasks) {
    ECF_NAME_THIS_TEST();

    InvokeServer server("Client:: ...test_replace_mirrored_and_local_tasks:", SCPort::next());
    BOOST_REQUIRE(server.server_started());
    ClientInvoker client(server.host(), server.port());
    auto existing = Defs::create();
    auto suite    = existing->add_suite("replace_mirror");
    auto remote   = suite->add_task("remote");
    remote->addMirror(MirrorAttr{remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    suite->add_task("local");
    BOOST_REQUIRE_MESSAGE(client.load(existing) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.force("/replace_mirror/remote", "active") == 0, client.errorMsg());

    auto incoming    = Defs::create();
    auto next_suite  = incoming->add_suite("replace_mirror");
    auto next_remote = next_suite->add_task("remote");
    next_remote->addMirror(MirrorAttr{next_remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    next_suite->add_task("local");
    BOOST_REQUIRE_MESSAGE(client.replace_1("/replace_mirror", incoming, false, false) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    BOOST_CHECK(client.defs()->findAbsNode("/replace_mirror/remote")->isMirror());

    BOOST_REQUIRE_MESSAGE(client.force("/replace_mirror/remote", "active") == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.force("/replace_mirror/local", "active") == 0, client.errorMsg());
    auto replacement = Defs::create();
    replacement->add_suite("replace_mirror")->add_task("replacement");
    BOOST_CHECK_EXCEPTION(client.replace_1("/replace_mirror", replacement, false, false),
                          std::runtime_error,
                          [](const std::runtime_error& error) {
                              return std::string(error.what()).find("1 tasks or aliases") != std::string::npos;
                          });
    BOOST_REQUIRE_MESSAGE(client.replace_1("/replace_mirror", replacement, false, true) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.zombieGet() == 0, client.errorMsg());
    const auto& zombies = client.server_reply().zombies();
    BOOST_CHECK_EQUAL(
        std::count_if(zombies.begin(),
                      zombies.end(),
                      [](const Zombie& zombie) { return zombie.path_to_task() == "/replace_mirror/local"; }),
        1);
    BOOST_CHECK_EQUAL(
        std::count_if(zombies.begin(),
                      zombies.end(),
                      [](const Zombie& zombie) { return zombie.path_to_task() == "/replace_mirror/remote"; }),
        0);
}

BOOST_AUTO_TEST_CASE(test_mirror_removal_incrementally_syncs_unknown_state) {
    ECF_NAME_THIS_TEST();

    InvokeServer server("Client:: ...test_mirror_removal_incrementally_syncs_unknown_state:", SCPort::next());
    BOOST_REQUIRE(server.server_started());
    ClientInvoker client(server.host(), server.port());
    auto existing = Defs::create();
    auto task     = existing->add_suite("mirror_sync")->add_task("t");
    task->addMirror(MirrorAttr{task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    BOOST_REQUIRE_MESSAGE(client.load(existing) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.force("/mirror_sync/t", "active") == 0, client.errorMsg());

    defs_ptr snapshot;
    BOOST_REQUIRE_MESSAGE(client.sync(snapshot) == 0, client.errorMsg());
    BOOST_REQUIRE(snapshot->findAbsNode("/mirror_sync/t"));
    BOOST_CHECK(snapshot->findAbsNode("/mirror_sync/t")->isMirror());
    BOOST_CHECK_EQUAL(snapshot->findAbsNode("/mirror_sync/t")->state(), NState::ACTIVE);

    BOOST_REQUIRE_MESSAGE(client.alter("/mirror_sync/t", "delete", "mirror", "m") == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.sync(snapshot) == 0, client.errorMsg());
    auto updated = snapshot->findAbsNode("/mirror_sync/t");
    BOOST_REQUIRE(updated);
    BOOST_CHECK(!updated->isMirror());
    BOOST_CHECK_EQUAL(updated->state(), NState::UNKNOWN);
    BOOST_CHECK_EQUAL(snapshot->findAbsNode("/mirror_sync")->state(), NState::UNKNOWN);
}

BOOST_AUTO_TEST_CASE(test_file_error_code_state_across_requests) {
    ECF_NAME_THIS_TEST();

    InvokeServer server("Client:: ...test_file_error_code_state_across_requests:", SCPort::next());
    BOOST_REQUIRE(server.server_started());
    ClientInvoker client(server.host(), server.port());
    auto defs  = Defs::create();
    auto suite = defs->add_suite("coded_file_state");
    suite->add_variable("ECF_HOME", fs::current_path().string());
    suite->add_task("task");
    BOOST_REQUIRE_EQUAL(client.load(defs), 0);

    client.set_throw_on_error(false);
    BOOST_CHECK_EQUAL(client.file("/missing_node", "jobout", ""), 1);
    BOOST_REQUIRE(client.server_reply().has_error_code());
    BOOST_CHECK_EQUAL(client.server_reply().error_code(), static_cast<int>(ecf::ErrorCode::UNCLASSIFIED));

    BOOST_CHECK_EQUAL(client.file("/coded_file_state/task", "jobout", ""), 1);
    BOOST_REQUIRE(client.server_reply().has_error_code());
    BOOST_CHECK_EQUAL(client.server_reply().error_code(), static_cast<int>(ecf::ErrorCode::FILE_UNAVAILABLE));

    // Constructor failure occurs before invoke() can reset the reply.
    BOOST_CHECK_EQUAL(client.file("/coded_file_state/task", "invalid-type", ""), 1);
    BOOST_CHECK(!client.server_reply().has_error_code());
    BOOST_CHECK_EQUAL(client.pingServer(), 0);
    BOOST_CHECK(!client.server_reply().has_error_code());

    client.set_throw_on_error(true);
    try {
        client.file("/coded_file_state/task", "jobout", "");
        BOOST_FAIL("Expected missing job output");
    }
    catch (const ecf::FileHandlingError& error) {
        BOOST_CHECK_EQUAL(error.code(), static_cast<int>(ecf::ErrorCode::FILE_UNAVAILABLE));
    }
}

// ************************************************************************************
// Note: If you make edits to node tree, they will have no effect until the server is rebuilt
//
// Note: To test HPUX->Linux, invoke serve on (Linux/HPUX) and the client cmds on other system
//       On the client side set ECF_HOST to machine name. To allow further testing if ECF_HOST
//       is specified then *do not* shutdown the server
// ************************************************************************************

BOOST_AUTO_TEST_CASE(test_server_version) {
    ECF_NAME_THIS_TEST();

    /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
    InvokeServer invokeServer("Client:: ...test_server_version:", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    BOOST_REQUIRE_MESSAGE(theClient.server_version() == 0, "server version\n" << theClient.errorMsg());

    auto client_version = theClient.get_string();
    auto server_version = Version::full();

    // Important:
    //   The test only requires a specific server version when both client and server are local.
    //   When contacting a remote server, only a warning is issued if the versions do not match.

    if (ClientEnvironment::hostSpecified().empty()) {
        BOOST_REQUIRE_MESSAGE(client_version == server_version,
                              "Client version (" << client_version << ") does not match server version ("
                                                 << server_version << ")");
    }
    else {
        BOOST_WARN_MESSAGE(client_version == server_version,
                           "Client version (" << client_version << ") does not match server version (" << server_version
                                              << ")");
    }
}

BOOST_AUTO_TEST_CASE(test_server_state_changes) {
    ECF_NAME_THIS_TEST();

    /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
    InvokeServer invokeServer("Client:: ...test_server_state_changes:", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    BOOST_REQUIRE_MESSAGE(theClient.loadDefs(path) == 0, "load defs failed \n" << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                          CtsApi::get() << " failed should return 0\n"
                                        << theClient.errorMsg());
    if (ClientEnvironment::hostSpecified().empty()) {
        // server started locally
        BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::HALTED,
                              "Expected INITIAL server state HALTED but found "
                                  << SState::to_string(theClient.defs()->server_state().get_state()));
    }

    BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                          CtsApi::shutdownServer() << " should return 0\n"
                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                          CtsApi::get() << " failed should return 0\n"
                                        << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::SHUTDOWN,
                          "Expected server state SHUTDOWN but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                          CtsApi::haltServer() << " should return 0\n"
                                               << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                          CtsApi::get() << " failed should return 0\n"
                                        << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::HALTED,
                          "Expected server state HALTED but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                          CtsApi::restartServer() << " should return 0\n"
                                                  << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                          CtsApi::get() << " failed should return 0\n"
                                        << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::RUNNING,
                          "Expected server state RUNNING but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    /// Repeat test using sync_local() to test incremental changes of server
    BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                          CtsApi::shutdownServer() << " should return 0\n"
                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, " failed should return 0\n" << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::SHUTDOWN,
                          "Expected server state SHUTDOWN but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                          CtsApi::haltServer() << " should return 0\n"
                                               << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, " failed should return 0\n" << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::HALTED,
                          "Expected server state HALTED but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                          CtsApi::restartServer() << " should return 0\n"
                                                  << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, " failed should return 0\n" << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::RUNNING,
                          "Expected server state RUNNING but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    if (ClientEnvironment::hostSpecified().empty()) {
        // This check only valid if server was invoked locally. Ignore for remote servers

        // make sure edit history updated
        BOOST_REQUIRE_MESSAGE(theClient.edit_history(ecf::string_constants::root_path) == 0,
                              CtsApi::to_string(CtsApi::edit_history(ecf::string_constants::root_path))
                                  << " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.server_reply().get_string_vec().size() == 7,
                              "Expected edit history of size 7, but found "
                                  << theClient.server_reply().get_string_vec().size());

        // make sure edit history was *NOT* serialized, It is only serialized when check pointing
        BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                              CtsApi::get() << " failed should return 0\n"
                                            << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.defs()->get_edit_history(ecf::string_constants::root_path).size() == 0,
                              "Expected edit history of size 0, but found "
                                  << theClient.defs()->get_edit_history(ecf::string_constants::root_path).size());

        // clear edit history
        BOOST_REQUIRE_MESSAGE(theClient.edit_history("clear") == 0,
                              CtsApi::to_string(CtsApi::edit_history("clear")) << " should return 0\n"
                                                                               << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.edit_history(ecf::string_constants::root_path) == 0,
                              CtsApi::to_string(CtsApi::edit_history(ecf::string_constants::root_path))
                                  << " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.server_reply().get_string_vec().size() == 0,
                              "Expected no edit history " << theClient.server_reply().get_string_vec().size());
    }
}

BOOST_AUTO_TEST_CASE(test_server_state_changes_with_auto_sync) {
    ECF_NAME_THIS_TEST();

    /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
    InvokeServer invokeServer("Client:: ...test_server_state_changes_with_auto_sync:", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    theClient.set_auto_sync(true);

    BOOST_REQUIRE_MESSAGE(theClient.loadDefs(path) == 0, "load defs failed \n" << theClient.errorMsg());
    if (ClientEnvironment::hostSpecified().empty()) {
        // server started locally
        BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::HALTED,
                              "Expected INITIAL server state HALTED but found "
                                  << SState::to_string(theClient.defs()->server_state().get_state()));
    }

    BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                          CtsApi::shutdownServer() << " should return 0\n"
                                                   << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::SHUTDOWN,
                          "Expected server state SHUTDOWN but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                          CtsApi::haltServer() << " should return 0\n"
                                               << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::HALTED,
                          "Expected server state HALTED but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                          CtsApi::restartServer() << " should return 0\n"
                                                  << theClient.errorMsg());
    BOOST_REQUIRE_MESSAGE(theClient.defs()->server_state().get_state() == SState::RUNNING,
                          "Expected server state RUNNING but found "
                              << SState::to_string(theClient.defs()->server_state().get_state()));

    if (ClientEnvironment::hostSpecified().empty()) {
        // This check only valid if server was invoked locally. Ignore for remote servers

        // make sure edit history updated
        BOOST_REQUIRE_MESSAGE(theClient.edit_history(ecf::string_constants::root_path) == 0,
                              CtsApi::to_string(CtsApi::edit_history(ecf::string_constants::root_path))
                                  << " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.server_reply().get_string_vec().size() == 8 &&
                                  theClient.server_reply().get_string_vec().size() <=
                                      Defs::max_edit_history_size_per_node(),
                              "Expected edit history of size 8, but found "
                                  << theClient.server_reply().get_string_vec().size() << "\n"
                                  << ecf::algorithm::as_string(theClient.server_reply().get_string_vec()));

        // make sure edit history was *NOT* serialized, It is only serialized when check pointing
        BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                              CtsApi::get() << " failed should return 0\n"
                                            << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.defs()->get_edit_history(ecf::string_constants::root_path).size() == 0,
                              "Expected edit history of size 0, but found "
                                  << theClient.defs()->get_edit_history(ecf::string_constants::root_path).size());
    }
}

BOOST_AUTO_TEST_CASE(test_server_stress_test) {
    ECF_NAME_THIS_TEST();

    /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
    InvokeServer invokeServer("Client:: ...test_server_stress_test:", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");

    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    int load = 125;
#ifdef ECF_OPENSSL
    if (ecf::environment::has(ecf::environment::ECF_SSL)) {
        load = 30;
    }
#endif

    {
        PerformanceTimer timer;
        DurationTimer duration_timer;
        Timer<std::chrono::milliseconds> chrono_timer;
        for (int i = 0; i < load; i++) {

            BOOST_REQUIRE_MESSAGE(theClient.delete_all() == 0,
                                  CtsApi::to_string(CtsApi::delete_node()) << " should return 0\n"
                                                                           << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.loadDefs(path) == 0, "load defs failed \n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.suspend("/suite1") == 0, "should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.resume("/suite1") == 0, "should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                                  CtsApi::shutdownServer() << " should return 0\n"
                                                           << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                                  CtsApi::haltServer() << " should return 0\n"
                                                       << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                                  CtsApi::restartServer() << " should return 0\n"
                                                          << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "unknown", true) == 0,
                                  "check should return 0\n"
                                      << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());

            BOOST_REQUIRE_MESSAGE(theClient.defs().get(), "Server returned a NULL defs");
            BOOST_REQUIRE_MESSAGE(theClient.defs()->suites().size() >= 1, "  no suite ?");
        }
        std::cout << " Server handled " << load * 16 << " requests in CPU timer(" << timer << ")" << " Duration timer("
                  << DurationTimer::to_simple_string(duration_timer.elapsed()) << ")" << " Chrono timer("
                  << std::chrono::duration<double, std::milli>(chrono_timer.elapsed()).count() << " milli)"
                  << std::endl;
    }
    {
        theClient.set_auto_sync(true);
        PerformanceTimer timer;
        DurationTimer duration_timer;
        Timer<std::chrono::milliseconds> chrono_timer;
        for (int i = 0; i < load; i++) {

            BOOST_REQUIRE_MESSAGE(theClient.delete_all() == 0,
                                  CtsApi::to_string(CtsApi::delete_node()) << " should return 0\n"
                                                                           << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.loadDefs(path) == 0, "load defs failed \n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.suspend("/suite1") == 0, "should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.resume("/suite1") == 0, "should return 0\n" << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                                  CtsApi::shutdownServer() << " should return 0\n"
                                                           << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                                  CtsApi::haltServer() << " should return 0\n"
                                                       << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                                  CtsApi::restartServer() << " should return 0\n"
                                                          << theClient.errorMsg());
            BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "unknown", true) == 0,
                                  "check should return 0\n"
                                      << theClient.errorMsg());

            BOOST_REQUIRE_MESSAGE(theClient.defs().get(), "Server returned a NULL defs");
            BOOST_REQUIRE_MESSAGE(theClient.defs()->suites().size() >= 1, "  no suite ?");
        }
        std::cout << " Server handled " << load * 8 << " requests in boost_timer(" << timer << ")" << " DurationTimer("
                  << DurationTimer::to_simple_string(duration_timer.elapsed()) << ")" << " Chrono_timer("
                  << std::chrono::duration<double, std::milli>(chrono_timer.elapsed()).count() << " milli)"
                  << " *with* AUTO SYNC" << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(test_server_group_stress_test) {
    ECF_NAME_THIS_TEST();

    /// This is exactly the same test as above, but uses the group command
    /// This should be faster as the network traffic should be a lot less
    InvokeServer invokeServer("Client:: ...test_server_group_stress_test:", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");

    PerformanceTimer timer;
    DurationTimer duration_timer;
    ClientInvoker theClient(invokeServer.host(), invokeServer.port());

    std::string groupRequest = CtsApi::to_string(CtsApi::delete_node());
    groupRequest += ";";
    groupRequest += CtsApi::to_string(CtsApi::loadDefs(path, true /*force*/, false /*check_only*/, false /*print*/));
    groupRequest += ";";
    groupRequest += CtsApi::shutdownServer();
    groupRequest += ";";
    groupRequest += CtsApi::haltServer();
    groupRequest += ";";
    groupRequest += CtsApi::restartServer();
    groupRequest += ";";
    groupRequest += CtsApi::restartServer();
    groupRequest += ";";
    groupRequest += CtsApi::checkPtDefs();
    groupRequest += ";";
    groupRequest += CtsApi::get();

    // cout << "groupRequest = " << groupRequest << "\n";

    int load = 125;
#ifdef ECF_OPENSSL
    if (ecf::environment::has(ecf::environment::ECF_SSL)) {
        load = 30;
    }
#endif

    for (int i = 0; i < load; i++) {
        BOOST_REQUIRE_MESSAGE(theClient.group(groupRequest) == 0,
                              "Group request " << CtsApi::group(groupRequest) << " failed should return 0\n"
                                               << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.defs().get(), "Server returned a NULL defs");
        BOOST_REQUIRE_MESSAGE(theClient.defs()->suites().size() >= 1, "  no suite ?");
    }
    std::cout << " Server handled " << load * 8 << " commands using " << load << " group requests in boost_timer("
              << timer << ") DurationTimer(" << DurationTimer::to_simple_string(duration_timer.elapsed()) << ")"
              << std::endl;
}

BOOST_AUTO_TEST_CASE(test_server_stress_test_2) {
    ECF_NAME_THIS_TEST();

    /// More extensive stress test, using as many user based command as possible.
    ///
    /// This will remove checkpt and backup , to avoid server from loading it. (i.e from previous test)
    InvokeServer invokeServer("Client:: ...test_server_stress_test_2:", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");

    Zombie z(Child::USER,
             ecf::Child::INIT,
             ZombieAttr::get_default_attr(Child::USER),
             "path_to_task",
             "DUMMY_JOBS_PASSWORD",
             "DUMMY_PROCESS_OR_REMOTE_ID",
             1,
             "host");
    std::vector<std::string> suites;
    suites.emplace_back("suite1");
    suites.emplace_back("made_up_suite");

    std::vector<std::string> nodes_to_delete;
    nodes_to_delete.emplace_back("/suite1/family2/aa"); // these should exist in lifecycle.txt
    nodes_to_delete.emplace_back("/suite1/family2/bb");

#if defined(HPUX)
    int load = 10; // On non linux systems use different load otherwise it takes to long
#elif defined(_AIX)
    int load = 65; // On non linux systems use different load otherwise it takes to long
#else
    int load = 130;
#endif

#ifdef ECF_OPENSSL
    if (ecf::environment::has(ecf::environment::ECF_SSL)) {
        load = 10;
    }
#endif

    PerformanceTimer timer;
    DurationTimer duration_timer;
    ClientInvoker theClient(invokeServer.host(), invokeServer.port());
    theClient.set_throw_on_error(false);

    for (int i = 0; i < load; i++) {

        BOOST_REQUIRE_MESSAGE(theClient.pingServer() == 0, " ping should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.delete_all() == 0,
                              CtsApi::to_string(CtsApi::delete_node()) << " should return 0\n"
                                                                       << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.loadDefs(path) == 0, "load defs failed \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.shutdownServer() == 0,
                              CtsApi::shutdownServer() << " should return 0\n"
                                                       << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.haltServer() == 0,
                              CtsApi::haltServer() << " should return 0\n"
                                                   << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.restartServer() == 0,
                              CtsApi::restartServer() << " should return 0\n"
                                                      << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.news_local() == 0,
                              " new local failed should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.sync_local() == 0, "failed should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.stats() == 0, CtsApi::stats() << " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.stats_server() == 0,
                              CtsApi::stats_server() << " should return 0\n"
                                                     << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.suites() == 0,
                              CtsApi::suites() << " should return 0\n"
                                               << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.server_version() == 0,
                              CtsApi::server_version() << " should return 0\n"
                                                       << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.debug_server_off() == 0,
                              CtsApi::debug_server_off() << " should return 0\n"
                                                         << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.check("/suite1") == 0, "check should return 0\n" << theClient.errorMsg()); // 13

        BOOST_REQUIRE_MESSAGE(theClient.logMsg("start") == 0, "log msg should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.get_log_path() == 0, "get_log_path should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.getLog(1) == 0, "get_log last line should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.flushLog() == 0, "flushLog should return 0\n" << theClient.errorMsg());

        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "unknown", true) == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "complete", true) == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "submitted", true) == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "active", true) == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "aborted", true) == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1", "queued", true) == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1/family1/a:myEvent", "set") == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.force("/suite1/family1/a:myEvent", "clear") == 0,
                              "check should return 0\n"
                                  << theClient.errorMsg());

        BOOST_REQUIRE_MESSAGE(theClient.zombieGet() == 0,
                              CtsApi::zombieGet() << " should return 0\n"
                                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.zombieFob(z) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.zombieFail(z) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.zombieAdopt(z) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.zombieBlock(z) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.zombieRemove(z) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.zombieKill(z) == 0, " should return 0\n" << theClient.errorMsg()); // 19

        BOOST_REQUIRE_MESSAGE(theClient.suspend("/suite1") == 0,
                              CtsApi::to_string(CtsApi::suspend("/suite1")) << " should return 0\n"
                                                                            << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.resume("/suite1") == 0,
                              CtsApi::to_string(CtsApi::resume("/suite1")) << " should return 0\n"
                                                                           << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.edit_history("/suite1") == 0,
                              CtsApi::to_string(CtsApi::edit_history("/suite1")) << " should return 0\n"
                                                                                 << theClient.errorMsg());

        BOOST_REQUIRE_MESSAGE(theClient.replace("/suite1", path) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.replace("/suite1", path, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.replace("/suite1", path, true, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.replace("/suite1", path, false, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg()); // 26

        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs() == 0,
                              CtsApi::checkPtDefs() << " should return 0\n"
                                                    << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs(ecf::CheckPt::NEVER) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs(ecf::CheckPt::ALWAYS) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs(ecf::CheckPt::ON_TIME, 180) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs(ecf::CheckPt::ON_TIME) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs(ecf::CheckPt::UNDEFINED) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg()); // 32
        BOOST_REQUIRE_MESSAGE(theClient.checkPtDefs(ecf::CheckPt::ON_TIME, CheckPt::default_interval()) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());

        BOOST_REQUIRE_MESSAGE(theClient.freeDep("/suite1") == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.freeDep("/suite1", true, true, true, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.freeDep("/suite1", true) == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.freeDep("/suite1", false, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.freeDep("/suite1", false, false, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.freeDep("/suite1", false, false, false, true) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg()); // 38

        BOOST_REQUIRE_MESSAGE(theClient.ch_register(true, suites) == 0, "--ch_register \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch_suites() == 0, "--ch_suites should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch_add(1, suites) == 0, "--ch_add \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch_remove(1, suites) == 0, "--ch_remove \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch_auto_add(1, true) == 0, "--ch_auto_add \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch_auto_add(1, false) == 0, "--ch_auto_add \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch_drop(1) == 0, "--ch_drop should return 0\n" << theClient.errorMsg()); // 45

        BOOST_REQUIRE_MESSAGE(theClient.ch_register(true, suites) == 0, "--ch_register \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch1_add(suites) == 0, "--ch1_add \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch1_auto_add(true) == 0, "--ch1_auto_add \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch1_auto_add(false) == 0, "--ch1_auto_add \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch1_remove(suites) == 0, "--ch1_remove \n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.ch1_drop() == 0, "--ch1_drop \n" << theClient.errorMsg()); // 51

        BOOST_REQUIRE_MESSAGE(theClient.order("/suite1", "top") == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.order("/suite1", "bottom") == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.order("/suite1", "alpha") == 0, " should return 0\n" << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.order("/suite1", NOrder::ORDER) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.order("/suite1", NOrder::UP) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.order("/suite1", NOrder::DOWN) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg()); // 57

        BOOST_REQUIRE_MESSAGE(theClient.delete_node("/suite1/family1/a") == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());
        BOOST_REQUIRE_MESSAGE(theClient.delete_nodes(nodes_to_delete) == 0,
                              " should return 0\n"
                                  << theClient.errorMsg());

        BOOST_REQUIRE_MESSAGE(theClient.getDefs() == 0,
                              CtsApi::get() << " failed should return 0\n"
                                            << theClient.errorMsg()); // 60
        BOOST_REQUIRE_MESSAGE(theClient.defs().get(), "Server returned a NULL defs");
        BOOST_REQUIRE_MESSAGE(theClient.defs()->suites().size() >= 1, "  no suite ?");
    }

    int no_of_client_calls = 74;

    std::cout << " Server handled " << load * no_of_client_calls << " requests in boost_timer(" << timer
              << ") DurationTimer(" << DurationTimer::to_simple_string(duration_timer.elapsed()) << ")" << std::endl;
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
