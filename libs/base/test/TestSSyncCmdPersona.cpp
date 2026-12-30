// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "MockServer.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/stc/SSyncCmd.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/AbstractObserver.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Memento.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/SuiteChanged.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/CerealReference.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_SSyncCmdPersona)

namespace {

struct AspectRecorder : public AbstractObserver
{
    std::vector<ecf::Aspect::Type> start_aspects;
    std::vector<ecf::Aspect::Type> aspects;

    void update_start(const Node*, const std::vector<ecf::Aspect::Type>& a) override {
        start_aspects.insert(start_aspects.end(), a.begin(), a.end());
    }
    void update_start(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}
    void update(const Node*, const std::vector<ecf::Aspect::Type>& a) override {
        aspects.insert(aspects.end(), a.begin(), a.end());
    }
    void update(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}

    [[nodiscard]] bool has(ecf::Aspect::Type a) const {
        return std::find(aspects.begin(), aspects.end(), a) != aspects.end();
    }
};

defs_ptr make_defs(bool with_persona) {
    auto defs    = Defs::create();
    family_ptr f = defs->add_suite("s")->add_family("f");
    f->add_task("t");
    if (with_persona) {
        f->addPersona(PersonaAttr::create("alice"));
    }
    defs->server_state().set_state(SState::HALTED);
    return defs;
}

/// Runs as the server for the lifetime of the object, restoring the previous mode afterwards, even on an exception
struct AsServer
{
    AsServer()
        : previous_(Ecf::server()) {
        Ecf::set_server(true);
    }
    AsServer(const AsServer&)            = delete;
    AsServer& operator=(const AsServer&) = delete;
    ~AsServer() { Ecf::set_server(previous_); }

    bool previous_;
};

/// Sets the process-wide change numbers for the lifetime of the object, and restores the previous values afterwards
struct ChangeNumbers
{
    ChangeNumbers(unsigned int state_change_no, unsigned int modify_change_no)
        : saved_state_(Ecf::state_change_no()),
          saved_modify_(Ecf::modify_change_no()) {
        Ecf::set_state_change_no(state_change_no);
        Ecf::set_modify_change_no(modify_change_no);
    }
    ChangeNumbers(const ChangeNumbers&)            = delete;
    ChangeNumbers& operator=(const ChangeNumbers&) = delete;
    ~ChangeNumbers() {
        Ecf::set_state_change_no(saved_state_);
        Ecf::set_modify_change_no(saved_modify_);
    }

    unsigned int saved_state_;
    unsigned int saved_modify_;
};

/// Applies a change to the server definitions, synchronises the client incrementally, and returns the aspects
/// notified on the client family /s/f; checks that the same aspects are announced before the update
std::vector<ecf::Aspect::Type>
sync_change(bool with_persona, const std::function<void(Family&)>& change, defs_ptr& server, defs_ptr& client) {
    server = make_defs(with_persona);
    client = make_defs(with_persona);
    ECF_REQUIRE(*server == *client);

    AspectRecorder on_f;
    client->findAbsNode("/s/f")->attach(&on_f);

    ServerReply reply;
    reply.set_client_defs(client);
    unsigned int state_change_no  = Ecf::state_change_no();
    unsigned int modify_change_no = Ecf::modify_change_no();

    {
        AsServer as_server;
        // As in the server commands, mark the suite as changed so that its changes are collected
        Family& f = *server->findAbsNode("/s/f")->isFamily();
        SuiteChanged1 changed(f.suite());
        change(f);
    }
    ECF_REQUIRE(!(*server == *client));

    MockServer mock_server(server);
    SSyncCmd cmd(0, state_change_no, modify_change_no, &mock_server);
    ECF_CHECK(cmd.do_sync(reply));
    ECF_CHECK(reply.in_sync());
    ECF_CHECKM(!reply.full_sync(), "Expected an incremental synchronisation");

    client->findAbsNode("/s/f")->detach(&on_f);
    ECF_CHECKM(*server == *client, "Server and client should be the same after the synchronisation");
    ECF_CHECK(on_f.start_aspects == on_f.aspects);
    return on_f.aspects;
}

/// Synchronises a client that last synchronised at the given change numbers, and returns the aspects notified on its
/// family /s/f; checks that the synchronisation is incremental and that the client equals the server afterwards
std::vector<ecf::Aspect::Type> sync_client(const defs_ptr& server,
                                           const defs_ptr& client,
                                           unsigned int state_change_no,
                                           unsigned int modify_change_no) {
    AspectRecorder on_f;
    client->findAbsNode("/s/f")->attach(&on_f);

    ServerReply reply;
    reply.set_client_defs(client);
    MockServer mock_server(server);
    SSyncCmd cmd(0, state_change_no, modify_change_no, &mock_server);
    ECF_CHECK(cmd.do_sync(reply));
    ECF_CHECKM(!reply.full_sync(), "Expected an incremental synchronisation");

    client->findAbsNode("/s/f")->detach(&on_f);
    ECF_CHECKM(*server == *client, "Server and client should be the same after the synchronisation");
    return on_f.aspects;
}

/// Applies a change to the family /s/f of the server definitions, as a server command does
void change_on_server(const defs_ptr& server, const std::function<void(Family&)>& change) {
    {
        AsServer as_server;
        Family& f = *server->findAbsNode("/s/f")->isFamily();
        SuiteChanged1 changed(f.suite());
        change(f);
    }
}

bool has(const std::vector<ecf::Aspect::Type>& aspects, ecf::Aspect::Type a) {
    return std::find(aspects.begin(), aspects.end(), a) != aspects.end();
}

} // namespace

///
/// @brief Verifies that a Persona added to a family reaches the client incrementally, and notifies its observers.
///
ECF_TEST_CASE(test_persona_added_reaches_client) {
    ecf::test::scaffold::TestLog test_log("test_persona_added_reaches_client.log");

    defs_ptr server, client;
    auto aspects = sync_change(false, [](Family& f) { f.addPersona(PersonaAttr::create("bob")); }, server, client);

    auto persona = client->findAbsNode("/s/f")->get_persona();
    ECF_REQUIRE(persona != nullptr);
    ECF_CHECK_EQUAL(persona->user(), "bob");
    ECF_CHECK(has(aspects, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(has(aspects, ecf::Aspect::PERSONA));
}

///
/// @brief Verifies that a changed Persona reaches the client incrementally, and notifies its observers.
///
ECF_TEST_CASE(test_persona_changed_reaches_client) {
    ecf::test::scaffold::TestLog test_log("test_persona_changed_reaches_client.log");

    defs_ptr server, client;
    auto aspects =
        sync_change(true, [](Family& f) { f.changePersona(PersonaAttr::create("charlie")); }, server, client);

    auto persona = client->findAbsNode("/s/f")->get_persona();
    ECF_REQUIRE(persona != nullptr);
    ECF_CHECK_EQUAL(persona->user(), "charlie");
    ECF_CHECK(has(aspects, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(has(aspects, ecf::Aspect::PERSONA));
}

///
/// @brief Verifies that the removal of the only Persona of a definition reaches the client incrementally, and notifies
///        its observers.
///
ECF_TEST_CASE(test_persona_deleted_reaches_client) {
    ecf::test::scaffold::TestLog test_log("test_persona_deleted_reaches_client.log");

    defs_ptr server, client;
    // The only Persona of the definitions is removed: the client is told although no node holds a Persona any more
    auto aspects = sync_change(true, [](Family& f) { f.deletePersona(); }, server, client);

    ECF_CHECK(client->findAbsNode("/s/f")->get_persona() == nullptr);
    ECF_CHECK(has(aspects, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(has(aspects, ecf::Aspect::PERSONA));
}

///
/// @brief Verifies that the client keeps the Persona of a family when another attribute is added to it, and that the
///        Persona is notified again.
///
ECF_TEST_CASE(test_persona_survives_resend_of_other_attributes) {
    ecf::test::scaffold::TestLog test_log("test_persona_survives_resend_of_other_attributes.log");

    // Adding another attribute resends all attributes of the node, the Persona included
    defs_ptr server, client;
    auto aspects = sync_change(true, [](Family& f) { f.addEvent(Event("e")); }, server, client);

    auto persona = client->findAbsNode("/s/f")->get_persona();
    ECF_REQUIRE(persona != nullptr);
    ECF_CHECK_EQUAL(persona->user(), "alice");
    ECF_CHECK(has(aspects, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(has(aspects, ecf::Aspect::PERSONA));
}

///
/// @brief Verifies that adding an event to a family without a Persona sends no Persona change to the client.
///
ECF_TEST_CASE(test_no_persona_memento_without_persona) {
    ecf::test::scaffold::TestLog test_log("test_no_persona_memento_without_persona.log");

    // Adding another attribute resends all attributes of the node: none is a Persona
    defs_ptr server, client;
    auto aspects = sync_change(false, [](Family& f) { f.addEvent(Event("e")); }, server, client);

    ECF_CHECK(client->findAbsNode("/s/f")->get_persona() == nullptr);
    ECF_CHECK(has(aspects, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(!has(aspects, ecf::Aspect::PERSONA));
}

///
/// @brief Verifies that assigning a new task over one whose Persona was removed leaves no Persona removal to send to
///        the client.
///
ECF_TEST_CASE(test_assignment_leaves_no_persona_removal_to_send) {
    ecf::test::scaffold::TestLog test_log("test_assignment_leaves_no_persona_removal_to_send.log");

    // A task whose Persona was added and removed, then assigned from a task that never had one: the removal belongs to
    // the state replaced by the assignment, and is not sent to a client
    defs_ptr server            = make_defs(false);
    defs_ptr client            = make_defs(false);
    unsigned int before_state  = Ecf::state_change_no();
    unsigned int before_modify = Ecf::modify_change_no();
    change_on_server(server, [](Family& f) {
        task_ptr t = f.findTask("t");
        t->addPersona(PersonaAttr::create("alice"));
        t->deletePersona();
        *t = Task("t");
        t->addEvent(Event("e")); // a change of the task, after which its attributes are resent
    });

    AspectRecorder on_t;
    client->findAbsNode("/s/f/t")->attach(&on_t);
    ServerReply reply;
    reply.set_client_defs(client);
    MockServer mock_server(server);
    SSyncCmd cmd(0, before_state, before_modify, &mock_server);
    ECF_CHECK(cmd.do_sync(reply));
    client->findAbsNode("/s/f/t")->detach(&on_t);

    ECF_CHECKM(!reply.full_sync(), "Expected an incremental synchronisation");
    ECF_CHECK(client->findAbsNode("/s/f/t")->get_persona() == nullptr);
    ECF_CHECK(!client->findAbsNode("/s/f/t")->findEvent(Event("e")).empty());
    ECF_CHECKM(!on_t.has(ecf::Aspect::PERSONA), "A Persona removal was sent after the assignment");
}

///
/// @brief Verifies that the removal of a Persona is notified once to a client already up to date, and still reaches a
///        client that synchronises later.
///
ECF_TEST_CASE(test_persona_removal_reaches_each_client_once) {
    ecf::test::scaffold::TestLog test_log("test_persona_removal_reaches_each_client_once.log");

    // Two clients synchronised before the removal; the first synchronises after it, the second only later
    defs_ptr server            = make_defs(true);
    defs_ptr client_a          = make_defs(true);
    defs_ptr client_b          = make_defs(true);
    unsigned int before_state  = Ecf::state_change_no();
    unsigned int before_modify = Ecf::modify_change_no();

    change_on_server(server, [](Family& f) { f.deletePersona(); });
    auto aspects_a = sync_client(server, client_a, before_state, before_modify);
    ECF_CHECK(client_a->findAbsNode("/s/f")->get_persona() == nullptr);
    ECF_CHECK(has(aspects_a, ecf::Aspect::PERSONA));
    unsigned int after_state  = Ecf::state_change_no();
    unsigned int after_modify = Ecf::modify_change_no();

    // Another attribute of the node changes: all its attributes are resent to both clients
    change_on_server(server, [](Family& f) { f.addEvent(Event("e")); });

    // The first client was told of the removal already: it is not told again
    aspects_a = sync_client(server, client_a, after_state, after_modify);
    ECF_CHECK(has(aspects_a, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECKM(!has(aspects_a, ecf::Aspect::PERSONA), "The removal was sent again to an up-to-date client");

    // The second client is still told of the removal, with the other change
    auto aspects_b = sync_client(server, client_b, before_state, before_modify);
    ECF_CHECK(client_b->findAbsNode("/s/f")->get_persona() == nullptr);
    ECF_CHECK(!client_b->findAbsNode("/s/f")->findEvent(Event("e")).empty());
    ECF_CHECK(has(aspects_b, ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(has(aspects_b, ecf::Aspect::PERSONA));
}

///
/// The incremental synchronisation of definitions without any Persona is the same as on the base commit
/// (R-CMP-1030): the serialised reply is compared with a reference file holding the
/// synchronisation of the parent of the commit adding the Persona memento; it is not to be regenerated. The change
/// numbers are fixed before the definitions are built, and both sides are compared in their canonical form, which
/// leaves out what depends on the build and pins the times of the calendars (see
/// ecf::test::scaffold::canonical_cereal).
///
ECF_TEST_CASE(test_sync_without_persona_is_unchanged) {
    ecf::test::scaffold::TestLog test_log("test_sync_without_persona_is_unchanged.log");

    ChangeNumbers change_numbers(1000, 2000);
    defs_ptr server               = make_defs(false);
    unsigned int state_change_no  = Ecf::state_change_no();
    unsigned int modify_change_no = Ecf::modify_change_no();

    {
        AsServer as_server;
        Family& f = *server->findAbsNode("/s/f")->isFamily();
        SuiteChanged1 changed(f.suite());
        f.addEvent(Event("e"));
        f.addVariable(Variable("V", "x"));
    }

    MockServer mock_server(server);
    STC_Cmd_ptr cmd = std::make_shared<SSyncCmd>(0, state_change_no, modify_change_no, &mock_server);
    std::string json;
    ecf::save_as_string(json, cmd);

    std::string path = File::test_data("libs/base/test/data/persona/sync_without_persona.cereal.json", "libs/base");
    std::ifstream in(path);
    ECF_REQUIREM(in, {"Missing reference ", path});
    std::stringstream expected;
    expected << in.rdbuf();
    ECF_CHECKM(ecf::test::scaffold::canonical_cereal(json) == ecf::test::scaffold::canonical_cereal(expected.str()),
               {"The synchronisation differs from ", path, ":\n", json});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
