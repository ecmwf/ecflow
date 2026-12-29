// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "PermissionsServer.hpp"
#include "ReadableSet.hpp"
#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/NState.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/NodeState.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::test::Credentials;
using ecf::test::PermissionsServer;

///
/// The filtering of the replies carrying definitions or nodes, against a live server, over TCP and HTTP.
///

namespace {

const Credentials admin{"admin", "admin-secret"};
const Credentials alice{"alice", "alice-secret"};
const Credentials bob{"bob", "bob-secret"};
const Credentials carol{"carol", "carol-secret"};

const std::string server_attribute =
    R"([{"user": "admin", "permissions": "rwxlops"}, {"user": "alice", "permissions": "r"},)"
    R"( {"user": "bob", "permissions": "r"}, {"user": "carol", "permissions": "r"}])";

const std::set<std::string>
    everything{"/open", "/open/t", "/own", "/own/t", "/m", "/m/seen", "/m/seen/t", "/m/hidden", "/m/hidden/t"};
const std::set<std::string> without_alice_only{"/open", "/open/t", "/m", "/m/seen", "/m/seen/t"};

///
/// @brief Loads, from a definition file, suite open without attribute, suite own readable by alice only, and suite m
///        whose family hidden is readable by alice only.
///
void load_suites(const PermissionsServer& server) {
    // Every task has a script, so that the requests reading scripts succeed where allowed
    const auto home = server.home().string();
    for (const auto* task : {"open/t", "own/t", "m/seen/t", "m/hidden/t"}) {
        const auto script = server.home() / (std::string(task) + ".ecf");
        fs::create_directories(script.parent_path());
        std::ofstream(script) << "echo hello\n";
    }
    const auto file = server.directory() / "filtering.def";
    std::ofstream(file)
        << "suite open\n  edit ECF_HOME '" << home << "'\n  task t\nendsuite\n"
        << "suite own\n"
        << R"(  permissions [{"user": "admin", "permissions": "rwxlop"}, {"user": "alice", "permissions": "r"}])"
        << "\n  edit ECF_HOME '" << home << "'\n  task t\nendsuite\n"
        << "suite m\n  edit ECF_HOME '" << home << "'\n  family seen\n    task t\n  endfamily\n  family hidden\n"
        << R"(    permissions [{"user": "admin", "permissions": "rwxlop"}, {"user": "alice", "permissions": "r"}])"
        << "\n    task t\n  endfamily\nendsuite\n";
    auto client = server.administrator();
    ECF_REQUIRE_MESSAGE(client->loadDefs(file.string()) == 0, client->errorMsg());
}

std::string settings_of(bool http) {
    return http ? R"("http": true)" : "";
}

///
/// @brief Checks that two sets of node paths are equal.
///
/// @param actual   Set of the paths obtained; evaluated once
/// @param expected Set of the paths expected; evaluated once
///
#define CHECK_PATHS(actual, expected)                                        \
    do {                                                                     \
        const auto a = (actual);                                             \
        const auto e = (expected);                                           \
        ECF_CHECK_EQUAL_COLLECTIONS(a.begin(), a.end(), e.begin(), e.end()); \
    } while (false)

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_PermissionsFiltering)

///
/// @brief Verifies that two identities with different readable nodes each receive exactly their own through every
///        channel carrying full definitions, whatever the order of their requests.
///
ECF_TEST_CASE(test_full_replies_hold_the_readable_nodes) {
    for (const bool http : {false, true}) {
        ECF_TEST_CONTEXT("http: " << http) {
            PermissionsServer server(admin,
                                     {alice, bob, carol},
                                     server_attribute,
                                     std::chrono::seconds(30),
                                     std::nullopt,
                                     std::nullopt,
                                     false,
                                     settings_of(http));
            load_suites(server);

            const std::vector<std::pair<Credentials, std::set<std::string>>> expected{
                {alice, everything}, {bob, without_alice_only}, {carol, without_alice_only}, {alice, everything}};
            for (int round = 0; round < 2; ++round) {
                for (const auto& entry : expected) {
                    const auto& user  = entry.first;
                    const auto& nodes = entry.second;
                    const auto suites = user.user == "alice" ? std::vector<std::string>{"open", "own", "m"}
                                                             : std::vector<std::string>{"open", "m"};
                    for (const auto& channel : ecf::test::full_channels(suites)) {
                        ECF_TEST_CONTEXT(channel.name << " by " << user.user << ", round " << round) {
                            CHECK_PATHS(channel.receive([&] { return server.client(user); }), nodes);
                        }
                    }
                }
                // A change of state between the rounds, so that the second round rebuilds the cache entries
                auto client = server.administrator();
                ECF_REQUIRE_MESSAGE(client->suspend("/m/seen/t") == 0, client->errorMsg());
            }
        }
    }
}

///
/// @brief Verifies that, after a change, the cache entry rebuilt by a full synchronisation alone (no --get before it)
///        carries the change to each identity.
///
ECF_TEST_CASE(test_full_synchronisation_carries_changes) {
    PermissionsServer server(admin, {alice, bob}, server_attribute);
    load_suites(server);
    for (const auto& user : {alice, bob}) {
        auto client = server.client(user);
        ECF_REQUIRE_MESSAGE(client->sync_local() == 0, client->errorMsg());
    }

    auto administrator = server.administrator();
    ECF_REQUIRE_MESSAGE(administrator->suspend("/m/seen/t") == 0, administrator->errorMsg());

    for (const auto& user : {bob, alice}) {
        ECF_TEST_CONTEXT(user.user) {
            auto client = server.client(user);
            ECF_REQUIRE_MESSAGE(client->sync_local() == 0, client->errorMsg());
            ECF_REQUIRE(client->defs()->findAbsNode("/m/seen/t"));
            ECF_CHECK(client->defs()->findAbsNode("/m/seen/t")->isSuspended());
        }
    }
}

///
/// @brief Verifies that, after changes of attributes, of order and of children under readable nodes holding hidden
///        ones, an incremental synchronisation leaves the copy of each identity equal to a fresh full one.
///
ECF_TEST_CASE(test_incremental_synchronisation_holds_the_readable_nodes) {
    for (const bool http : {false, true}) {
        ECF_TEST_CONTEXT("http: " << http) {
            PermissionsServer server(admin,
                                     {alice, bob},
                                     server_attribute,
                                     std::chrono::seconds(30),
                                     std::nullopt,
                                     std::nullopt,
                                     false,
                                     settings_of(http));
            load_suites(server);
            {
                const auto file = server.directory() / "src.def";
                std::ofstream(file)
                    << "suite src\n  family extra\n    task t\n    family inner\n"
                    << R"(      permissions [{"user": "admin", "permissions": "rwxlop"}, {"user": "alice", "permissions": "r"}])"
                    << "\n      task t\n    endfamily\n  endfamily\nendsuite\n";
                auto administrator = server.administrator();
                ECF_REQUIRE_MESSAGE(administrator->loadDefs(file.string()) == 0, administrator->errorMsg());
            }
            std::vector<std::pair<Credentials, std::unique_ptr<ClientInvoker>>> clients;
            for (const auto& user : {alice, bob}) {
                clients.emplace_back(user, server.client(user));
                ECF_REQUIRE_MESSAGE(clients.back().second->sync_local() == 0, clients.back().second->errorMsg());
            }

            auto administrator = server.administrator();
            const auto request = [&](const std::vector<std::string>& args) {
                ECF_REQUIRE_MESSAGE(administrator->invoke(args) == 0, administrator->errorMsg());
            };
            request({"--alter", "add", "variable", "H", "1", "/m/hidden/t"});
            request({"--alter", "add", "variable", "V", "1", "/m/seen/t"});
            request({"--order=/m/seen", "bottom"});
            request({"--order=/open", "bottom"}); // the order of the suites
            request({"--suspend=/own/t"});
            // A family moved by a local plug below a readable suite, holding a hidden family: a change of state,
            // sent as the children of /m, the hidden family left out
            ECF_REQUIRE_MESSAGE(administrator->plug("/src/extra", "/m") == 0, administrator->errorMsg());

            for (auto& [user, client] : clients) {
                ECF_TEST_CONTEXT(user.user) {
                    ECF_REQUIRE_MESSAGE(client->sync_local() == 0, client->errorMsg());
                    ECF_CHECK(!client->server_reply().full_sync());
                    auto fresh = server.client(user);
                    ECF_REQUIRE_MESSAGE(fresh->sync_local() == 0, fresh->errorMsg());
                    CHECK_PATHS(ecf::test::node_paths(*client->defs()), ecf::test::node_paths(*fresh->defs()));
                    std::vector<std::string> received;
                    std::vector<std::string> expected;
                    for (const auto& s : client->defs()->suites()) {
                        received.push_back(s->name());
                    }
                    for (const auto& s : fresh->defs()->suites()) {
                        expected.push_back(s->name());
                    }
                    ECF_CHECK_EQUAL_COLLECTIONS(received.begin(), received.end(), expected.begin(), expected.end());
                    ECF_CHECK(client->defs()->findAbsNode("/m/seen/t")->findVariable("V").value() == "1");
                    std::vector<std::string> received_children;
                    std::vector<std::string> expected_children;
                    for (const auto& n : client->defs()->findSuite("m")->children()) {
                        received_children.push_back(n->name());
                    }
                    for (const auto& n : fresh->defs()->findSuite("m")->children()) {
                        expected_children.push_back(n->name());
                    }
                    ECF_CHECK_EQUAL_COLLECTIONS(received_children.begin(),
                                                received_children.end(),
                                                expected_children.begin(),
                                                expected_children.end());
                    ECF_CHECK(client->defs()->findAbsNode("/m/extra/t"));
                    ECF_CHECK_EQUAL(static_cast<bool>(client->defs()->findAbsNode("/m/extra/inner")),
                                    user.user == "alice");
                }
            }
        }
    }
}

///
/// @brief Returns the names of the suites held by the copy of a client.
///
std::set<std::string> suites_of(const ClientInvoker& client) {
    std::set<std::string> result;
    for (const auto& s : client.defs()->suites()) {
        result.insert(s->name());
    }
    return result;
}

///
/// @brief Verifies the client handles of two users: a suite the requester cannot read cannot be registered; a
///        registered suite that loses read through --replace is no longer sent, and is sent again once readable;
///        suites added automatically are sent only when readable.
///
ECF_TEST_CASE(test_client_handles) {
    PermissionsServer server(admin, {alice, bob}, server_attribute);
    load_suites(server);

    auto for_bob = server.client(bob);
    ECF_CHECK(for_bob->ch_register(false, {"open", "own"}) != 0);
    ECF_CHECK(for_bob->server_reply().permission_denied());

    ECF_REQUIRE_MESSAGE(for_bob->ch_register(true, {"open", "m"}) == 0, for_bob->errorMsg());
    ECF_REQUIRE_MESSAGE(for_bob->sync_local() == 0, for_bob->errorMsg());
    auto for_alice = server.client(alice);
    ECF_REQUIRE_MESSAGE(for_alice->ch_register(false, {"open", "own", "m"}) == 0, for_alice->errorMsg());
    ECF_REQUIRE_MESSAGE(for_alice->sync_local() == 0, for_alice->errorMsg());
    ECF_CHECK(suites_of(*for_bob) == (std::set<std::string>{"open", "m"}));
    ECF_CHECK(suites_of(*for_alice) == (std::set<std::string>{"open", "own", "m"}));

    auto administrator   = server.administrator();
    const auto replace_m = [&](bool hidden) {
        const auto file = server.directory() / "m.def";
        std::ofstream(file)
            << "suite m\n"
            << (hidden
                    ? R"(  permissions [{"user": "admin", "permissions": "rwxlop"}, {"user": "alice", "permissions": "r"}])"
                      "\n"
                    : "")
            << "  task t\nendsuite\n";
        ECF_REQUIRE_MESSAGE(administrator->replace("/m", file.string(), false, true) == 0, administrator->errorMsg());
    };

    replace_m(true); // bob loses read on m
    ECF_REQUIRE_MESSAGE(for_bob->sync_local() == 0, for_bob->errorMsg());
    ECF_CHECK(suites_of(*for_bob) == (std::set<std::string>{"open"}));
    ECF_REQUIRE_MESSAGE(for_alice->sync_local() == 0, for_alice->errorMsg());
    ECF_CHECK(suites_of(*for_alice) == (std::set<std::string>{"open", "own", "m"}));

    replace_m(false); // bob regains read on m
    ECF_REQUIRE_MESSAGE(for_bob->sync_local() == 0, for_bob->errorMsg());
    ECF_CHECK(suites_of(*for_bob) == (std::set<std::string>{"open", "m"}));

    // Suites added automatically to bob's handle
    const auto file = server.directory() / "more.def";
    std::ofstream(file)
        << "suite newpub\n  task t\nendsuite\nsuite newpriv\n"
        << R"(  permissions [{"user": "admin", "permissions": "rwxlop"}, {"user": "alice", "permissions": "r"}])"
        << "\n  task t\nendsuite\n";
    ECF_REQUIRE_MESSAGE(administrator->loadDefs(file.string()) == 0, administrator->errorMsg());
    ECF_REQUIRE_MESSAGE(for_bob->sync_local() == 0, for_bob->errorMsg());
    ECF_CHECK(suites_of(*for_bob) == (std::set<std::string>{"open", "m", "newpub"}));
}

///
/// @brief Verifies, channel by channel, what two identities receive: the full replies and the listings
///        hold or count exactly the readable suites and nodes, and the requests reading an unreadable node are
///        denied, over TCP and HTTP.
///
/// The incremental synchronisation, client handles, zombies and the aggregated state of the root are verified by
/// the tests above and by u_base (T_IncrementalFiltering, T_HandleFiltering, T_ListingFiltering).
///
ECF_TEST_CASE(test_channel_matrix) {
    for (const bool http : {false, true}) {
        ECF_TEST_CONTEXT("http: " << http) {
            PermissionsServer server(admin,
                                     {alice, bob},
                                     server_attribute,
                                     std::chrono::seconds(30),
                                     std::nullopt,
                                     std::nullopt,
                                     false,
                                     settings_of(http));
            load_suites(server);
            {
                // Zombies: tasks made active, then completed by hand
                auto administrator = server.administrator();
                for (const auto* task : {"/open/t", "/own/t", "/m/hidden/t"}) {
                    ECF_REQUIRE_MESSAGE(administrator->force(task, "active") == 0, administrator->errorMsg());
                    ECF_REQUIRE_MESSAGE(administrator->force(task, "complete") == 0, administrator->errorMsg());
                }
            }

            const std::vector<std::tuple<Credentials, std::set<std::string>, std::set<std::string>>> identities{
                {alice, everything, {"/open", "/own", "/m", "/#3"}}, {bob, without_alice_only, {"/open", "/m", "/#2"}}};
            for (const auto& [user, nodes, suites] : identities) {
                const auto make = [&, u = user] { return server.client(u); };
                for (const auto& channel : ecf::test::full_channels({"open", "m"})) {
                    ECF_TEST_CONTEXT(channel.name << " by " << user.user) {
                        auto expected = nodes;
                        if (channel.name == "handle") {
                            expected.erase("/own");
                            expected.erase("/own/t");
                        }
                        CHECK_PATHS(channel.receive(make), expected);
                    }
                }
                for (const auto& channel : ecf::test::listing_channels()) {
                    ECF_TEST_CONTEXT(channel.name << " by " << user.user) {
                        auto received = channel.receive(make);
                        std::set<std::string> expected;
                        for (const auto& s : suites) {
                            if ((channel.name == "--stats") == (s.rfind("/#", 0) == 0)) {
                                expected.insert(s);
                            }
                        }
                        CHECK_PATHS(received, expected);
                    }
                }
                for (const auto& request : ecf::test::node_reading_requests()) {
                    for (const auto* path : {"/own/t", "/m/hidden/t"}) {
                        ECF_TEST_CONTEXT(request.name << " " << path << " by " << user.user) {
                            auto client       = make();
                            const auto status = request.send(*client, path);
                            if (user.user == "bob") {
                                ECF_CHECK(status != 0);
                                ECF_CHECK(client->server_reply().permission_denied());
                            }
                            else {
                                ECF_REQUIRE_MESSAGE(status == 0, client->errorMsg());
                                std::string content = client->get_string();
                                for (const auto& line : client->server_reply().get_string_vec()) {
                                    content += line + "\n";
                                }
                                if (const auto node = client->server_reply().client_node(); node) {
                                    content += node->name();
                                }
                                ECF_CHECK_MESSAGE(content.find(request.expected) != std::string::npos, content);
                            }
                        }
                    }
                }

                // --zombie_get lists the zombies of the readable tasks only
                ECF_TEST_CONTEXT("--zombie_get by " << user.user) {
                    auto client = make();
                    ECF_REQUIRE_MESSAGE(client->zombieGet() == 0, client->errorMsg());
                    std::set<std::string> listed;
                    for (const auto& zombie : client->server_reply().zombies()) {
                        listed.insert(zombie.path_to_task());
                    }
                    const auto zombies = user.user == "bob" ? std::set<std::string>{"/open/t"}
                                                            : std::set<std::string>{"/open/t", "/own/t", "/m/hidden/t"};
                    CHECK_PATHS(listed, zombies);
                }
            }
        }
    }
}

///
/// @brief Verifies that the state shown at the root is aggregated from the readable suites a client receives, with
///        and without a handle, and that the news reports its changes.
///
ECF_TEST_CASE(test_root_state) {
    PermissionsServer server(admin, {alice, bob}, server_attribute);
    load_suites(server);
    auto administrator = server.administrator();
    ECF_REQUIRE_MESSAGE(administrator->force("/own/t", "aborted") == 0, administrator->errorMsg());
    ECF_REQUIRE_MESSAGE(administrator->force("/open/t", "complete") == 0, administrator->errorMsg());

    const auto aggregate = [](const ClientInvoker& client) {
        return ecf::theComputedNodeState(client.defs()->suites(), true);
    };
    auto for_alice = server.client(alice);
    ECF_REQUIRE_MESSAGE(for_alice->sync_local() == 0, for_alice->errorMsg());
    ECF_CHECK_EQUAL(for_alice->defs()->state(), NState::ABORTED);

    auto for_bob = server.client(bob);
    ECF_REQUIRE_MESSAGE(for_bob->sync_local() == 0, for_bob->errorMsg());
    ECF_CHECK_NE(for_bob->defs()->state(), NState::ABORTED);
    ECF_CHECK_EQUAL(for_bob->defs()->state(), aggregate(*for_bob));

    // --query state / gives the same root
    for (const auto& user : {alice, bob}) {
        auto client = server.client(user);
        ECF_REQUIRE_MESSAGE(client->query("state", "/", "") == 0, client->errorMsg());
        ECF_CHECK_EQUAL(client->get_string(),
                        user.user == "alice" ? std::string("aborted") : NState::toString(for_bob->defs()->state()));
    }

    auto bob_handle = server.client(bob);
    ECF_REQUIRE_MESSAGE(bob_handle->ch_register(false, {"open"}) == 0, bob_handle->errorMsg());
    ECF_REQUIRE_MESSAGE(bob_handle->sync_local() == 0, bob_handle->errorMsg());
    ECF_CHECK_EQUAL(bob_handle->defs()->state(), NState::COMPLETE);

    // A change of a readable suite of the handle: news, then the root follows
    ECF_REQUIRE_MESSAGE(administrator->force("/open/t", "aborted") == 0, administrator->errorMsg());
    for (auto* client : {for_bob.get(), bob_handle.get()}) {
        ECF_REQUIRE_MESSAGE(client->news_local() == 0, client->errorMsg());
        ECF_CHECK(client->get_news());
        ECF_REQUIRE_MESSAGE(client->sync_local() == 0, client->errorMsg());
        ECF_CHECK_EQUAL(client->defs()->state(), NState::ABORTED);
        ECF_CHECK_EQUAL(client->defs()->state(), aggregate(*client));
    }
}

///
/// @brief Verifies that --get, --get_state and --migrate of a readable node omit its unreadable descendants.
///
ECF_TEST_CASE(test_node_replies_omit_unreadable_descendants) {
    PermissionsServer server(admin, {alice, bob}, server_attribute);
    load_suites(server);

    for (const auto& request : {CtsApi::get("/m"), CtsApi::get_state("/m"), CtsApi::migrate("/m")}) {
        ECF_TEST_CONTEXT(request) {
            for (const auto& [user, nodes] : std::vector<std::pair<Credentials, std::set<std::string>>>{
                     {bob, {"/m", "/m/seen", "/m/seen/t"}},
                     {alice, {"/m", "/m/seen", "/m/seen/t", "/m/hidden", "/m/hidden/t"}}}) {
                auto client = server.client(user);
                ECF_REQUIRE_MESSAGE(client->invoke(request) == 0, client->errorMsg());
                ECF_REQUIRE(client->server_reply().client_node());
                CHECK_PATHS(ecf::test::node_paths(*client->server_reply().client_node()), nodes);
            }
        }
    }
}

///
/// @brief Verifies that the errors refusing to delete, archive or begin a suite with active tasks never name a task the
///        requester cannot read.
///
ECF_TEST_CASE(test_precondition_errors_name_readable_tasks_only) {
    PermissionsServer server(
        admin, {alice}, R"([{"user": "admin", "permissions": "rwxlops"}, {"user": "alice", "permissions": "rwxop"}])");
    auto defs = Defs::create();
    auto s    = defs->add_suite("s");
    s->add_family("f")->add_task("t");
    auto g = s->add_family("g");
    g->add_task("t");
    g->add_permissions(ecf::Permissions::parse_cli("admin:rwxlop"));
    auto administrator = server.administrator();
    ECF_REQUIRE_MESSAGE(administrator->load(defs) == 0, administrator->errorMsg());
    ECF_REQUIRE_MESSAGE(administrator->force("/s/g/t", "active") == 0, administrator->errorMsg());

    auto client = server.client(alice);
    ECF_CHECK(client->delete_node("/s") != 0);
    ECF_CHECK_MESSAGE(client->errorMsg().find("active tasks") != std::string::npos, client->errorMsg());
    ECF_CHECK_MESSAGE(client->errorMsg().find("/s/g/t") == std::string::npos, client->errorMsg());
    ECF_CHECK(client->begin("s") != 0);
    ECF_CHECK_MESSAGE(client->errorMsg().find("not readable") != std::string::npos, client->errorMsg());
    ECF_CHECK_MESSAGE(client->errorMsg().find("/s/g/t") == std::string::npos, client->errorMsg());

    // The administrator, who can read the task, is told which it is
    ECF_CHECK(administrator->delete_node("/s") != 0);
    ECF_CHECK_MESSAGE(administrator->errorMsg().find("/s/g/t") != std::string::npos, administrator->errorMsg());

    // A suite the requester cannot read, with an active task, is neither named nor described by --begin
    ECF_REQUIRE_MESSAGE(administrator->force("/s/g/t", "complete") == 0, administrator->errorMsg());
    auto hidden = Defs::create();
    auto h      = hidden->add_suite("hidden_suite");
    h->add_task("t");
    h->add_permissions(ecf::Permissions::parse_cli("admin:rwxlop"));
    ECF_REQUIRE_MESSAGE(administrator->load(hidden) == 0, administrator->errorMsg());
    ECF_REQUIRE_MESSAGE(administrator->force("/hidden_suite/t", "active") == 0, administrator->errorMsg());
    ECF_CHECK(client->begin_all_suites() != 0);
    ECF_CHECK_MESSAGE(client->errorMsg().find("not readable") != std::string::npos, client->errorMsg());
    ECF_CHECK_MESSAGE(client->errorMsg().find("hidden_suite") == std::string::npos, client->errorMsg());
}

///
/// @brief Verifies that a user reading a node below a partly hidden ancestor sees its effective Persona, inherited from
///        that ancestor, both through --persona read and in the definitions sent, and never the Persona of a hidden
///        node.
///
ECF_TEST_CASE(test_effective_persona_below_a_partly_hidden_ancestor) {
    PermissionsServer server(admin, {alice, bob, carol}, server_attribute);
    load_suites(server);
    auto administrator = server.administrator();
    ECF_REQUIRE_MESSAGE(administrator->persona("create", "/m", "alice") == 0, administrator->errorMsg());
    ECF_REQUIRE_MESSAGE(administrator->persona("create", "/m/hidden", "hiddenacct") == 0, administrator->errorMsg());

    // bob reads /m and /m/seen, not /m/hidden
    auto client = server.client(bob);
    ECF_REQUIRE_MESSAGE(client->persona("read", "/m/seen/t") == 0, client->errorMsg());
    ECF_CHECK_EQUAL(client->get_string(), "persona=<n/a>\neffective=alice\norigin=/m");
    ECF_CHECK(client->persona("read", "/m/hidden/t") != 0);
    ECF_CHECK(client->server_reply().permission_denied());

    // The definitions sent hold the Persona of /m, from which /m/seen/t inherits, and nothing of /m/hidden
    ECF_REQUIRE_MESSAGE(client->getDefs() == 0, client->errorMsg());
    const auto defs = client->defs();
    const auto m    = defs->findAbsNode("/m");
    ECF_REQUIRE(m);
    ECF_REQUIRE(m->get_persona());
    ECF_CHECK_EQUAL(m->get_persona()->user(), "alice");
    ECF_CHECK(!defs->findAbsNode("/m/hidden"));
    ECF_CHECK(ecf::as_string(*defs, PrintStyle::MIGRATE).find("hiddenacct") == std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
