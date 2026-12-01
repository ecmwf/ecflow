// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <memory>
#include <string>

#include <boost/test/unit_test.hpp>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

namespace {

// Personas naming accounts that do not exist: the server only checks their syntax when it receives them
const std::string persona_a = "nosuchpersona1";
const std::string persona_b = "nosuchpersona2";

///
/// @brief Creates definitions with a Persona on a suite and on a task.
///
/// @param[in] suite The name of the suite.
/// @param[in] user The user of the Persona of the suite.
/// @param[in] task_user The user of the Persona of the task.
/// @return The definitions: suite (Persona @p user) / family f / task t (Persona @p task_user).
///
defs_ptr make_defs(const std::string& suite, const std::string& user, const std::string& task_user = persona_b) {
    auto defs   = std::make_shared<Defs>();
    suite_ptr s = defs->add_suite(suite);
    s->addPersona(PersonaAttr::create(user));
    family_ptr f = s->add_family("f");
    f->add_task("t")->addPersona(PersonaAttr::create(task_user));
    return defs;
}

///
/// @brief Returns the Persona held by a node of the definitions of a server.
///
/// @param[in] client A client of the server.
/// @param[in] path The absolute path of the node.
/// @return The user of the Persona of the node, "<none>" without one, or "<no node>" when there is no such node.
///
std::string persona_on_server(ClientInvoker& client, const std::string& path) {
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, "get failed: " << client.errorMsg());
    BOOST_REQUIRE(client.defs());
    node_ptr node = client.defs()->findAbsNode(path);
    if (!node) {
        return "<no node>";
    }
    return node->get_persona() ? node->get_persona()->user() : "<none>";
}

///
/// @brief Returns the Persona of a node as the server reads it.
///
/// @param[in] client A client of the server.
/// @param[in] path The absolute path of the node.
/// @return The reply of --persona read: the Persona, the effective Persona and its origin, one per line (without a
///         final newline).
///
std::string read_on_server(ClientInvoker& client, const std::string& path) {
    BOOST_REQUIRE_MESSAGE(client.persona("read", path) == 0, "read of " << path << " failed: " << client.errorMsg());
    return client.server_reply().get_string();
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_PersonaDefinitions)

BOOST_AUTO_TEST_CASE(test_load_replace_and_local_plug_keep_personas) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_load_replace_and_local_plug_keep_personas ignored when HOST specified\n";
        return; // the test needs servers of its own, never one given by ECF_HOST
    }

    InvokeServer server("", SCPort::next());
    BOOST_REQUIRE_MESSAGE(server.server_started(),
                          "Server failed to start on " << server.host() << ":" << server.port());
    ClientInvoker client(server.host(), server.port());
    client.set_throw_on_error(false);

    // --load: Personas of accounts that do not exist are accepted and kept
    BOOST_REQUIRE_MESSAGE(client.load(make_defs("s", persona_a)) == 0, "load failed: " << client.errorMsg());
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s"), persona_a);
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s/f/t"), persona_b);
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s/f"), "<none>");

    // --replace: the Personas of the replacement are kept, on the replaced node and on its descendants
    BOOST_REQUIRE_MESSAGE(client.replace_1("/s", make_defs("s", persona_b, persona_a)) == 0,
                          "replace failed: " << client.errorMsg());
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s"), persona_b);
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s/f/t"), persona_a);
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s/f"), "<none>");

    // --plug (local, into another suite; a plug between siblings only reorders them): the Persona moves with the node
    auto other = std::make_shared<Defs>();
    other->add_suite("other");
    BOOST_REQUIRE_MESSAGE(client.load(other) == 0, "load failed: " << client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.plug("/s/f", "/other") == 0, "plug failed: " << client.errorMsg());
    BOOST_CHECK_EQUAL(persona_on_server(client, "/other/f/t"), persona_a);
    BOOST_CHECK_EQUAL(persona_on_server(client, "/other"), "<none>");
    BOOST_CHECK_EQUAL(persona_on_server(client, "/s/f"), "<no node>");
}

BOOST_AUTO_TEST_CASE(test_archive_and_restore_keep_personas) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_archive_and_restore_keep_personas ignored when HOST specified\n";
        return; // the test needs servers of its own, never one given by ECF_HOST
    }

    InvokeServer server("", SCPort::next());
    BOOST_REQUIRE_MESSAGE(server.server_started(),
                          "Server failed to start on " << server.host() << ":" << server.port());
    ClientInvoker client(server.host(), server.port());
    client.set_throw_on_error(false);

    // s (persona_a) / f (persona_b) / t (its own) and u (inheriting f); s / g / v (inheriting s)
    const std::string suite = "persona_archive";
    auto defs               = make_defs(suite, persona_a, "nosuchpersona3");
    node_ptr f              = defs->findAbsNode("/" + suite + "/f");
    f->addPersona(PersonaAttr::create(persona_b));
    f->isFamily()->add_task("u");
    defs->findSuite(suite)->add_family("g")->add_task("v");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, "load failed: " << client.errorMsg());

    const std::string s = "/" + suite;
    for (const auto* family : {"/f", "/g"}) {
        BOOST_REQUIRE_MESSAGE(client.archive(s + family, true) == 0, "archive failed: " << client.errorMsg());
        BOOST_REQUIRE_EQUAL(persona_on_server(client, s + family + (family[1] == 'f' ? "/t" : "/v")), "<no node>");
    }

    // The ancestor changes while the families are archived: the restored nodes inherit its Persona of now
    BOOST_REQUIRE_MESSAGE(client.persona("update", s, persona_b) == 0, "update failed: " << client.errorMsg());

    for (const auto* family : {"/f", "/g"}) {
        BOOST_REQUIRE_MESSAGE(client.restore(s + family) == 0, "restore failed: " << client.errorMsg());
    }
    BOOST_CHECK_EQUAL(read_on_server(client, s + "/f"),
                      "persona=" + persona_b + "\neffective=" + persona_b + "\norigin=" + s + "/f");
    BOOST_CHECK_EQUAL(read_on_server(client, s + "/f/t"),
                      "persona=nosuchpersona3\neffective=nosuchpersona3\norigin=" + s + "/f/t");
    BOOST_CHECK_EQUAL(read_on_server(client, s + "/f/u"),
                      "persona=<n/a>\neffective=" + persona_b + "\norigin=" + s + "/f");
    BOOST_CHECK_EQUAL(read_on_server(client, s + "/g/v"),
                      "persona=<n/a>\neffective=" + persona_b + "\norigin=" + s + "");

    // Archived and restored again, after a change of its own Persona (held by the family, which stays in place): its
    // children inherit it once restored
    BOOST_REQUIRE_MESSAGE(client.persona("update", s + "/f", persona_a) == 0, "update failed: " << client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.archive(s + "/f", true) == 0, "archive failed: " << client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.restore(s + "/f") == 0, "restore failed: " << client.errorMsg());
    BOOST_CHECK_EQUAL(persona_on_server(client, s + "/f"), persona_a);
    BOOST_CHECK_EQUAL(read_on_server(client, s + "/f/u"),
                      "persona=<n/a>\neffective=" + persona_a + "\norigin=" + s + "/f");
}

BOOST_AUTO_TEST_CASE(test_remote_plug_keeps_personas) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_remote_plug_keeps_personas ignored when HOST specified\n";
        return; // the test needs servers of its own, never one given by ECF_HOST
    }

    InvokeServer server1("", SCPort::next());
    InvokeServer server2("", SCPort::next());
    BOOST_REQUIRE_MESSAGE(server1.server_started(), "Server 1 failed to start on " << server1.port());
    BOOST_REQUIRE_MESSAGE(server2.server_started(), "Server 2 failed to start on " << server2.port());
    ClientInvoker client1(server1.host(), server1.port());
    client1.set_throw_on_error(false);
    ClientInvoker client2(server2.host(), server2.port());
    client2.set_throw_on_error(false);

    BOOST_REQUIRE_MESSAGE(client1.load(make_defs("s", persona_a)) == 0, "load failed: " << client1.errorMsg());

    // Move the suite from the first server to the second one
    BOOST_REQUIRE_MESSAGE(client1.plug("/s", "//localhost:" + server2.port()) == 0,
                          "plug failed: " << client1.errorMsg());

    BOOST_CHECK_EQUAL(persona_on_server(client1, "/s"), "<no node>");
    BOOST_CHECK_EQUAL(persona_on_server(client2, "/s"), persona_a);
    BOOST_CHECK_EQUAL(persona_on_server(client2, "/s/f/t"), persona_b);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
