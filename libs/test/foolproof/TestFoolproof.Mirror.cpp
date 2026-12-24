// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ServerStartup.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

BOOST_AUTO_TEST_SUITE(S_Foolproof)

BOOST_AUTO_TEST_SUITE(T_Mirror)

BOOST_AUTO_TEST_CASE(test_e2e_disallows_loading_mirror_to_own_server) {
    ECF_NAME_THIS_TEST();

    /*
     * Description
     *
     * This test case verifies a suite with mirrors pointing to own server is marked as invalid and cannot be loaded.
     *
     * Requirements
     *
     * - ecFlow disallows loading suite with mirror attribute pointing to own server.
     *
     */

    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    {
        BOOST_REQUIRE(server.ok());
        auto& s = server.value();
        BOOST_CHECK(s.pid() > 0);
        BOOST_CHECK(s.port().value() == port.value());
        BOOST_CHECK(s.host().is_valid());
    }

    std::ostringstream suite;
    suite << "suite mirror" << "\n";
    suite << "  edit ECF_MIRROR_REMOTE_HOST " << host.value() << "\n"; // Mirror points to own host
    suite << "  edit ECF_MIRROR_REMOTE_PORT " << port.value() << "\n"; // Mirror points to own port
    suite << "  edit ECF_MIRROR_REMOTE_POLLING '30'\n";
    suite << "  edit ECF_MIRROR_REMOTE_AUTH ''\n";
    suite << "  family f\n";
    suite << "    task t\n";
    suite << "      mirror --name mirror --remote_path /x/y/z\n";
    suite << "  endfamily\n";
    suite << "endsuite\n";

    auto defs = MakeTestFile{}.with(SpecificFileLocation{"suite.mirror.def", cwd}).with(suite.str()).create();

    { // load the full suite definition
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        BOOST_REQUIRE(!client.ok());

        auto expect = [](std::string_view s) -> bool {
            std::regex re{"Server reply: Mirror '[^']*' on node '[^']*' mirrors own server '[^']*'"};
            return std::regex_search(s.data(), re);
        };
        BOOST_CHECK(expect(client.reason()));
    }
}

namespace {

///
/// @brief Polls a condition until it holds or the timeout expires.
///
/// @tparam Condition Callable type, taking no argument and returning a value convertible to bool
/// @param[in] condition Callable returning true when the awaited state is reached
/// @param[in] timeout Upper bound of the wait
/// @return True when the condition held before the timeout.
///
template <typename Condition>
bool eventually(Condition condition, std::chrono::seconds timeout = std::chrono::seconds{30}) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    do {
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    } while (std::chrono::steady_clock::now() < deadline);
    return condition();
}

///
/// @brief Lists the suites registered by each client handle of a server.
///
/// @param[in] client Client connected to the server
/// @return One entry per registered handle, holding the names of its suites; nullopt when the request fails.
///
std::optional<std::vector<std::vector<std::string>>> registered_suites(ClientInvoker& client) {
    if (client.ch_suites() != 0) {
        return std::nullopt;
    }
    std::vector<std::vector<std::string>> registered;
    for (const auto& [handle, suites] : client.server_reply().get_client_handle_suites()) {
        registered.push_back(suites);
    }
    return registered;
}

///
/// @brief Retrieves the state of a node on a server.
///
/// @param[in] client Client connected to the server
/// @param[in] path Absolute path of the node
/// @return The state of the node; nullopt when the request fails or the node does not exist.
///
std::optional<NState::State> state_of(ClientInvoker& client, const std::string& path) {
    if (client.sync_local() != 0 || !client.defs()) {
        return std::nullopt;
    }
    if (auto node = client.defs()->findAbsNode(path); node) {
        return node->state();
    }
    return std::nullopt;
}

///
/// @brief Describes the suites registered by each client handle, for a failure message.
///
/// @param[in] registered The registrations, as returned by registered_suites
/// @return A readable description, such as "2 handle(s): [ rs1 ] [ rs2 ]", or "(request failed)".
///
std::string describe(const std::optional<std::vector<std::vector<std::string>>>& registered) {
    if (!registered) {
        return "(request failed)";
    }
    std::ostringstream os;
    os << registered->size() << " handle(s):";
    for (const auto& suites : *registered) {
        os << " [";
        for (const auto& suite : suites) {
            os << ' ' << suite;
        }
        os << " ]";
    }
    return os.str();
}

} // namespace

BOOST_AUTO_TEST_CASE(test_e2e_replacing_mirrored_node_restarts_polling) {
    ECF_NAME_THIS_TEST();

    /*
     * Description
     *
     * This test case verifies, against a live remote server, that replacing a mirrored node, directly or as part of
     * the subtree replaced, stops the polling of the node replaced and starts the polling of the node that replaces
     * it. The family holding the mirrored task is replaced first, then the mirrored task itself.
     *
     * Each mirror poller registers, on the remote server, a client handle holding the suite of its remote node, and
     * drops the handle when it stops; the handles registered on the remote server therefore show which pollers are
     * alive. The two remote nodes are in different suites, so that each handle tells its poller apart, whatever
     * identifier the server assigns to it. The first poll of a poller happens when it starts, so the test does not
     * wait for the polling interval.
     *
     * Requirements
     *
     * - Replacing a mirrored node, or a subtree holding it, stops the poller of the node replaced.
     * - The node that replaces it polls its own remote node.
     *
     */

    using namespace ecf::test::scaffold;

    // The servers and the clients run with the settings of the test only, not with those of the calling environment
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    WithoutTestEnvironmentVariable no_ecf("NO_ECF");                   // would make every request a no-op
    WithoutTestEnvironmentVariable host_protocol("ECF_HOST_PROTOCOL"); // would select another transport

    // Both servers traverse their suites every second, so that the local server applies a poll without delay
    WithTestEnvironmentVariable interval("ECF_INTERVAL", "1");

    auto host = MakeHost{}.create();

    // The remote server, holding the mirrored tasks
    auto remote_cwd   = MakeDirectory{}.create();
    auto remote_port  = MakePort{}.with(AutomaticPortValue{}).create();
    const auto remote = MakeServer{}.with(host).with(remote_port).with(remote_cwd).launch();
    BOOST_REQUIRE(remote.ok());

    // The local server, mirroring the remote tasks
    auto local_cwd   = MakeDirectory{}.create();
    auto local_port  = MakePort{}.with(AutomaticPortValue{}).create();
    const auto local = MakeServer{}.with(host).with(local_port).with(local_cwd).launch();
    BOOST_REQUIRE(local.ok());

    ClientInvoker remote_client;
    ecf::test::foolproof::configure_client(remote_client, host.value(), remote_port.value());
    ClientInvoker local_client;
    ecf::test::foolproof::configure_client(local_client, host.value(), local_port.value());

    // The remote tasks, in different suites, hold distinct states, set before any poller starts
    {
        std::ostringstream suites;
        suites << "suite rs1\n";
        suites << "  defstatus suspended\n";
        suites << "  task t\n";
        suites << "endsuite\n";
        suites << "suite rs2\n";
        suites << "  defstatus suspended\n";
        suites << "  task t\n";
        suites << "endsuite\n";
        auto defs = MakeTestFile{}.with(SpecificFileLocation{"remote.def", remote_cwd}).with(suites.str()).create();
        BOOST_REQUIRE_MESSAGE(remote_client.loadDefs(defs.path().string()) == 0, remote_client.errorMsg());
        BOOST_REQUIRE_MESSAGE(remote_client.begin_all_suites() == 0, remote_client.errorMsg());
        BOOST_REQUIRE_MESSAGE(remote_client.force("/rs1/t", "aborted") == 0, remote_client.errorMsg());
        BOOST_REQUIRE_MESSAGE(remote_client.force("/rs2/t", "complete") == 0, remote_client.errorMsg());
        const auto registered = registered_suites(remote_client);
        BOOST_REQUIRE_MESSAGE(registered && registered->empty(),
                              "Expected no handle on the remote server, found " << describe(registered));
    }

    auto local_suite = [&](const std::string& remote_path) {
        std::ostringstream suite;
        suite << "suite ls\n";
        suite << "  edit ECF_MIRROR_REMOTE_HOST " << host.value() << "\n";
        suite << "  edit ECF_MIRROR_REMOTE_PORT " << remote_port.value() << "\n";
        suite << "  edit ECF_MIRROR_REMOTE_POLLING '60'\n";
        suite << "  edit ECF_MIRROR_REMOTE_AUTH ''\n";
        suite << "  family f\n";
        suite << "    task t\n";
        suite << "      mirror --name m --remote_path " << remote_path << "\n";
        suite << "  endfamily\n";
        suite << "endsuite\n";
        return suite.str();
    };

    using Registrations = std::vector<std::vector<std::string>>;

    // The local task mirrors /rs1/t
    auto first = MakeTestFile{}.with(SpecificFileLocation{"first.def", local_cwd}).with(local_suite("/rs1/t")).create();
    BOOST_REQUIRE_MESSAGE(local_client.loadDefs(first.path().string()) == 0, local_client.errorMsg());
    BOOST_REQUIRE_MESSAGE(local_client.begin("ls") == 0, local_client.errorMsg());
    BOOST_REQUIRE_MESSAGE(local_client.restartServer() == 0, local_client.errorMsg());

    BOOST_REQUIRE_MESSAGE(eventually([&] { return state_of(local_client, "/ls/f/t") == NState::ABORTED; }),
                          "The mirror did not synchronise with /rs1/t");
    std::optional<Registrations> before;
    BOOST_REQUIRE_MESSAGE(eventually([&] {
                              before = registered_suites(remote_client);
                              return before == Registrations{{"rs1"}};
                          }),
                          "Expected only the poller of /rs1/t on the remote server, found " << describe(before));

    // The family holding the mirrored task is replaced; the new task mirrors /rs2/t
    auto second =
        MakeTestFile{}.with(SpecificFileLocation{"second.def", local_cwd}).with(local_suite("/rs2/t")).create();
    BOOST_REQUIRE_MESSAGE(local_client.replace("/ls/f", second.path().string()) == 0, local_client.errorMsg());

    // The new node polls its own remote node
    BOOST_CHECK_MESSAGE(eventually([&] { return state_of(local_client, "/ls/f/t") == NState::COMPLETE; }),
                        "The replacing mirror did not synchronise with /rs2/t");

    // The poller of the node replaced has dropped its handle, and only the new poller remains
    std::optional<Registrations> after;
    BOOST_CHECK_MESSAGE(eventually([&] {
                            after = registered_suites(remote_client);
                            return after == Registrations{{"rs2"}};
                        }),
                        "Expected only the poller of /rs2/t on the remote server, found " << describe(after));

    // The mirrored task itself is replaced; the new task mirrors /rs1/t again
    auto third = MakeTestFile{}.with(SpecificFileLocation{"third.def", local_cwd}).with(local_suite("/rs1/t")).create();
    BOOST_REQUIRE_MESSAGE(local_client.replace("/ls/f/t", third.path().string()) == 0, local_client.errorMsg());

    BOOST_CHECK_MESSAGE(eventually([&] { return state_of(local_client, "/ls/f/t") == NState::ABORTED; }),
                        "The replacing mirror did not synchronise with /rs1/t");

    std::optional<Registrations> last;
    BOOST_CHECK_MESSAGE(eventually([&] {
                            last = registered_suites(remote_client);
                            return last == Registrations{{"rs1"}};
                        }),
                        "Expected only the poller of /rs1/t on the remote server, found " << describe(last));
}

BOOST_AUTO_TEST_CASE(test_e2e_mirror_ignores_password_file_of_account_running_the_test) {
    ECF_NAME_THIS_TEST();

    /*
     * Description
     *
     * This test case verifies that a server launched by the tests does not read the default client password file of
     * the account running them. The client of a mirror runs inside the server, which is launched without ECF_PASSWD,
     * and therefore looks for $HOME/.ecflowrc/ecf.passwd. An entry of that file for the remote server would make the
     * client send a password, refused by the remote server, since it has no password file.
     *
     * The account is represented by a HOME whose password file holds an entry for the remote server.
     *
     * Requirements
     *
     * - A server launched by the tests reads no default client password file of the account running them.
     *
     */

    using namespace ecf::test::scaffold;

    ecf::test::foolproof::ClearedServerEnvironment cleared;
    WithoutTestEnvironmentVariable no_ecf("NO_ECF");                   // would make every request a no-op
    WithoutTestEnvironmentVariable host_protocol("ECF_HOST_PROTOCOL"); // would select another transport
    WithoutTestEnvironmentVariable policy("ECF_HOSTFILE_POLICY");      // would retry a request on other hosts
    WithoutTestEnvironmentVariable debug_level("ECF_DEBUG_LEVEL");     // would stop a client when invalid

    auto host        = MakeHost{}.create();
    auto remote_port = MakePort{}.with(AutomaticPortValue{}).create();
    auto local_port  = MakePort{}.with(AutomaticPortValue{}).create();

    // The account running the test, with a password for the remote server
    auto account = MakeDirectory{}.create();
    fs::create_directories(account.path() / ".ecflowrc");
    const User user{ecf::get_login_name(), "unexpected", ""};
    const auto content = PasswordsFile{host, remote_port, user}.data();
    auto passwords =
        MakeTestFile{}.with(SpecificFileLocation{"ecf.passwd", account.path() / ".ecflowrc"}).with(content).create();
    // Without the entry, the test would pass whatever HOME the server has
    BOOST_REQUIRE_EQUAL(ecf::test::foolproof::read_file_bytes(passwords.path()), content);
    WithTestEnvironmentVariable home("HOME", fs::absolute(account.path()).string());

    auto remote_cwd   = MakeDirectory{}.create();
    const auto remote = MakeServer{}.with(host).with(remote_port).with(remote_cwd).launch();
    BOOST_REQUIRE_MESSAGE(remote.ok(), (remote.ok() ? std::string{} : remote.reason()));

    auto local_cwd   = MakeDirectory{}.create();
    const auto local = MakeServer{}.with(host).with(local_port).with(local_cwd).launch();
    BOOST_REQUIRE_MESSAGE(local.ok(), (local.ok() ? std::string{} : local.reason()));

    ClientInvoker remote_client;
    ecf::test::foolproof::configure_client(remote_client, host.value(), remote_port.value());
    ClientInvoker local_client;
    ecf::test::foolproof::configure_client(local_client, host.value(), local_port.value());

    auto remote_defs = MakeTestFile{}
                           .with(SpecificFileLocation{"remote.def", remote_cwd})
                           .with(std::string{"suite rs\n  defstatus suspended\n  task t\nendsuite\n"})
                           .create();
    BOOST_REQUIRE_MESSAGE(remote_client.loadDefs(remote_defs.path().string()) == 0, remote_client.errorMsg());
    BOOST_REQUIRE_MESSAGE(remote_client.begin_all_suites() == 0, remote_client.errorMsg());
    BOOST_REQUIRE_MESSAGE(remote_client.force("/rs/t", "aborted") == 0, remote_client.errorMsg());

    std::ostringstream suite;
    suite << "suite ls\n";
    suite << "  edit ECF_MIRROR_REMOTE_HOST " << host.value() << "\n";
    suite << "  edit ECF_MIRROR_REMOTE_PORT " << remote_port.value() << "\n";
    suite << "  edit ECF_MIRROR_REMOTE_POLLING '60'\n";
    suite << "  edit ECF_MIRROR_REMOTE_AUTH ''\n";
    suite << "  task t\n";
    suite << "    mirror --name m --remote_path /rs/t\n";
    suite << "endsuite\n";
    auto local_defs = MakeTestFile{}.with(SpecificFileLocation{"local.def", local_cwd}).with(suite.str()).create();
    BOOST_REQUIRE_MESSAGE(local_client.loadDefs(local_defs.path().string()) == 0, local_client.errorMsg());
    BOOST_REQUIRE_MESSAGE(local_client.begin("ls") == 0, local_client.errorMsg());
    BOOST_REQUIRE_MESSAGE(local_client.restartServer() == 0, local_client.errorMsg());

    BOOST_CHECK_MESSAGE(eventually([&] { return state_of(local_client, "/ls/t") == NState::ABORTED; }),
                        "The mirror did not synchronise with /rs/t");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
