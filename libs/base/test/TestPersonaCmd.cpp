// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "MockServer.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/base/ClientToServerRequest.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/cts/task/LabelCmd.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/base/cts/user/GroupCTSCmd.hpp"
#include "ecflow/base/cts/user/LoadDefsCmd.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/PersonaCmd.hpp"
#include "ecflow/base/cts/user/PlugCmd.hpp"
#include "ecflow/base/cts/user/ReplaceNodeCmd.hpp"
#include "ecflow/base/stc/SStringCmd.hpp"
#include "ecflow/base/stc/SSyncCmd.hpp"
#include "ecflow/base/stc/ServerToClientCmd.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/AbstractObserver.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Submittable.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/FakeAccountDatabase.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using Op = PersonaCmd::Op;

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_PersonaCmd)

namespace {

///
/// @brief Definitions /s/f/t, with an alias of t, handled by a mock server.
///
struct Fixture
{
    ecf::test::scaffold::TestLog test_log{"test_persona_cmd.log"};
    defs_ptr defs = Defs::create();
    MockServer server{defs};

    Fixture() {
        auto t = defs->add_suite("s")->add_family("f")->add_task("t");
        t->add_alias("alias0");
    }

    /// Handles the command, returning the reply text; refusals are reported as exceptions
    std::string handle(const PersonaCmd& cmd) {
        STC_Cmd_ptr reply = cmd.handleRequest(&server);
        ECF_REQUIRE(reply);
        ECF_REQUIREM(reply->ok(), reply->error());
        return reply->get_string();
    }

    std::string handle(Op op, const std::string& path, const std::string& user = "") {
        return handle(PersonaCmd(op, path, user));
    }

    /// Checks that the server refuses the command for the expected reason, leaving the definitions unchanged
    void check_refused(const PersonaCmd& cmd, const std::string& expected_in_reason) {
        const std::string before = ecf::as_string(*defs, PrintStyle::MIGRATE);
        ECF_CHECK_EXCEPTION(handle(cmd), std::runtime_error, [&](const std::runtime_error& e) {
            bool found = std::string(e.what()).find(expected_in_reason) != std::string::npos;
            ECF_CHECKM(found, {"Unexpected reason: ", e.what()});
            return found;
        });
        ECF_CHECK_EQUAL(ecf::as_string(*defs, PrintStyle::MIGRATE), before);
    }

    const PersonaAttr* persona_of(const std::string& path) const { return defs->findAbsNode(path)->get_persona(); }
};

///
/// @brief Returns a read of /s whose operation is outside the enumeration, decoded from a request as a server
///        receives it from any client.
///
PersonaCmd with_unknown_operation() {
    std::string json;
    ecf::save_as_string(json, PersonaCmd::make_unchecked(Op::READ, "/s", ""));
    const std::string read_op = "\"op_\": 1";
    ECF_REQUIRE(json.find(read_op) != std::string::npos);
    json.replace(json.find(read_op), read_op.size(), "\"op_\": 7");
    PersonaCmd cmd;
    ecf::restore_from_string(json, cmd);
    return cmd;
}

} // namespace

///
/// @brief Verifies that each Persona operation converts to its name and back, and that other names, such as delete or
///        CREATE, are not recognised.
///
ECF_TEST_CASE(test_operation_names) {
    for (auto op : {Op::CREATE, Op::READ, Op::UPDATE, Op::REMOVE}) {
        ECF_CHECK(PersonaCmd::to_op(PersonaCmd::to_string(op)) == std::optional<Op>(op));
    }
    ECF_CHECK_EQUAL(PersonaCmd::to_string(Op::REMOVE), "remove");
    for (const auto* name : {"delete", "change", "add", "CREATE", ""}) {
        ECF_CHECKM(!PersonaCmd::to_op(name).has_value(), name);
    }
}

///
/// @brief Verifies that a PersonaCmd requires an absolute path, a valid user for create and update, and no user for
///        read and remove.
///
ECF_TEST_CASE(test_construction_checks_the_arguments) {
    ECF_CHECK_NO_THROW(PersonaCmd(Op::CREATE, "/s", "alice"));
    ECF_CHECK_NO_THROW(PersonaCmd(Op::UPDATE, "/s", "alice"));
    ECF_CHECK_NO_THROW(PersonaCmd(Op::READ, "/s"));
    ECF_CHECK_NO_THROW(PersonaCmd(Op::REMOVE, "/s"));

    ECF_CHECK_THROW(PersonaCmd(Op::CREATE, "/s"), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::UPDATE, "/s"), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::READ, "/s", "alice"), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::REMOVE, "/s", "alice"), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::READ, ""), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::READ, "s"), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::CREATE, "/s", "1000"), std::runtime_error);
    ECF_CHECK_THROW(PersonaCmd(Op::CREATE, "/s", "alice:ops"), std::runtime_error);
}

///
/// @brief Verifies the arguments and the printed form of --persona, and that every operation except read, even an
///        unknown one, counts as a write.
///
ECF_TEST_CASE(test_tokens_and_print) {
    ECF_CHECK(CtsApi::persona("create", "/s", "alice") ==
              (std::vector<std::string>{"--persona=create", "/s", "alice"}));
    ECF_CHECK(CtsApi::persona("read", "/s", "") == (std::vector<std::string>{"--persona=read", "/s"}));

    std::string printed;
    PersonaCmd(Op::UPDATE, "/s/f", "bob").print_only(printed);
    ECF_CHECK_EQUAL(printed, "--persona=update /s/f bob");

    ECF_CHECK(!PersonaCmd(Op::READ, "/s").isWrite());
    for (auto op : {Op::CREATE, Op::UPDATE, Op::REMOVE}) {
        ECF_CHECK(PersonaCmd(op, "/s", op == Op::REMOVE ? "" : "alice").isWrite());
    }
    // An operation outside the enumeration, from a request built elsewhere, is treated as a change
    ECF_CHECK(with_unknown_operation().isWrite());
}

///
/// @brief Verifies that create, update and remove change the Persona of a family, that read reports it, and that an
///        update to the same user is accepted.
///
ECF_TEST_CASE_WITH(test_each_operation, Fixture) {
    ECF_CHECK_EQUAL(handle(Op::READ, "/s/f"), "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");

    handle(Op::CREATE, "/s/f", "alice");
    ECF_REQUIRE(persona_of("/s/f"));
    ECF_CHECK_EQUAL(persona_of("/s/f")->user(), "alice");
    ECF_CHECK_EQUAL(handle(Op::READ, "/s/f"), "persona=alice\neffective=alice\norigin=/s/f");

    handle(Op::UPDATE, "/s/f", "bob");
    ECF_REQUIRE(persona_of("/s/f"));
    ECF_CHECK_EQUAL(persona_of("/s/f")->user(), "bob");

    // An update to the same value is accepted
    ECF_CHECK_NO_THROW(handle(Op::UPDATE, "/s/f", "bob"));

    handle(Op::REMOVE, "/s/f");
    ECF_CHECK(persona_of("/s/f") == nullptr);
    ECF_CHECK_EQUAL(handle(Op::READ, "/s/f"), "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");
}

///
/// @brief Verifies that the reply to a read of a Persona is not changed by the read of another node.
///
ECF_TEST_CASE_WITH(test_each_read_has_a_reply_of_its_own, Fixture) {
    // Within a group, the replies of several reads are kept together: a reply must not be changed by the next read
    handle(Op::CREATE, "/s", "alice");
    handle(Op::CREATE, "/s/f/t", "bob");
    STC_Cmd_ptr first  = PersonaCmd(Op::READ, "/s").handleRequest(&server);
    STC_Cmd_ptr second = PersonaCmd(Op::READ, "/s/f/t").handleRequest(&server);
    ECF_REQUIRE(first && second);
    ECF_CHECK(first != second);
    ECF_CHECK_EQUAL(first->get_string(), "persona=alice\neffective=alice\norigin=/s");
    ECF_CHECK_EQUAL(second->get_string(), "persona=bob\neffective=bob\norigin=/s/f/t");
}

///
/// @brief A read gives the Persona of the definitions, whatever the default Persona of the server: a node without one
///        reads as without one (R-CMD-1230).
///
ECF_TEST_CASE_WITH(test_read_ignores_the_default_persona, Fixture) {
    System::Configuration configuration;
    configuration.personas_enabled = true;
    configuration.default_persona  = "ecflow-default";
    System::instance()->set_configuration(configuration);
    struct Destroy
    {
        ~Destroy() { System::destroy(); }
    } destroy;

    STC_Cmd_ptr none = PersonaCmd(Op::READ, "/s/f/t").handleRequest(&server);
    ECF_REQUIRE(none);
    ECF_CHECK_EQUAL(none->get_string(), "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");
    handle(Op::CREATE, "/s", "alice");
    STC_Cmd_ptr inherited = PersonaCmd(Op::READ, "/s/f/t").handleRequest(&server);
    ECF_REQUIRE(inherited);
    ECF_CHECK_EQUAL(inherited->get_string(), "persona=<n/a>\neffective=alice\norigin=/s");
}

///
/// @brief Verifies that each creation, update and removal of a Persona reaches a client through an incremental
///        synchronisation, and notifies its observers.
///
ECF_TEST_CASE_WITH(test_changes_reach_synchronised_clients, Fixture) {
    // R-MOD-0120 and R-MOD-0130 through the command: each change reaches a synchronised client incrementally
    defs_ptr client = Defs::create();
    std::string error, warning;
    ECF_REQUIRE(client->restore_from_string(ecf::as_string(*defs, PrintStyle::MIGRATE), error, warning));

    struct Recorder : public AbstractObserver
    {
        std::vector<ecf::Aspect::Type> aspects;
        void update_start(const Node*, const std::vector<ecf::Aspect::Type>&) override {}
        void update_start(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}
        void update(const Node*, const std::vector<ecf::Aspect::Type>& a) override {
            aspects.insert(aspects.end(), a.begin(), a.end());
        }
        void update(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}
    };

    struct Change
    {
        Op op;
        std::string user;
    };
    for (const auto& change : {Change{Op::CREATE, "alice"}, Change{Op::UPDATE, "bob"}, Change{Op::REMOVE, ""}}) {
        const unsigned int state_change_no  = Ecf::state_change_no();
        const unsigned int modify_change_no = Ecf::modify_change_no();
        handle(change.op, "/s/f", change.user);

        Recorder recorder;
        client->findAbsNode("/s/f")->attach(&recorder);
        ServerReply reply;
        reply.set_client_defs(client);
        SSyncCmd sync(0, state_change_no, modify_change_no, &server);
        ECF_CHECK(sync.do_sync(reply));
        client->findAbsNode("/s/f")->detach(&recorder);

        ECF_CHECKM(!reply.full_sync(), {"Expected an incremental synchronisation after ", change.user});
        const auto* persona = client->findAbsNode("/s/f")->get_persona();
        ECF_CHECK_EQUAL(persona ? persona->user() : std::string(), change.user);
        ECF_CHECK(std::find(recorder.aspects.begin(), recorder.aspects.end(), ecf::Aspect::PERSONA) !=
                  recorder.aspects.end());
    }
}

///
/// @brief Verifies that a read reports the Persona of the node itself, or the inherited one and the node that it comes
///        from.
///
ECF_TEST_CASE_WITH(test_read_own_inherited_and_none, Fixture) {
    handle(Op::CREATE, "/s", "alice");
    handle(Op::CREATE, "/s/f/t", "bob");
    ECF_CHECK_EQUAL(handle(Op::READ, "/s"), "persona=alice\neffective=alice\norigin=/s");
    ECF_CHECK_EQUAL(handle(Op::READ, "/s/f"), "persona=<n/a>\neffective=alice\norigin=/s");
    ECF_CHECK_EQUAL(handle(Op::READ, "/s/f/t"), "persona=bob\neffective=bob\norigin=/s/f/t");
}

///
/// @brief Verifies that a Persona can be created for a user without an account on the system.
///
ECF_TEST_CASE_WITH(test_a_user_without_an_account_is_accepted, Fixture) {
    // R-MOD-0050: only the syntax is checked, the account database is not consulted
    handle(Op::CREATE, "/s", "ecfnosuchaccount1958");
    ECF_REQUIRE(persona_of("/s"));
    ECF_CHECK_EQUAL(persona_of("/s")->user(), "ecfnosuchaccount1958");
}

///
/// @brief Verifies that update and remove are refused on a node without a Persona, and create on a node that already
///        has one, without any change.
///
ECF_TEST_CASE_WITH(test_create_update_and_remove_need_the_right_state, Fixture) {
    // R-CMD-0270: nothing to update or remove
    check_refused(PersonaCmd(Op::UPDATE, "/s", "alice"), "no Persona");
    check_refused(PersonaCmd(Op::REMOVE, "/s"), "no Persona");

    // R-CMD-0260: a node holds at most one Persona
    handle(Op::CREATE, "/s", "alice");
    check_refused(PersonaCmd(Op::CREATE, "/s", "bob"), "already");
    ECF_CHECK_EQUAL(persona_of("/s")->user(), "alice");
}

///
/// @brief Verifies that every Persona operation is refused for a missing node, for the root and for an alias.
///
ECF_TEST_CASE_WITH(test_paths_not_naming_a_suite_family_or_task, Fixture) {
    // R-CMD-0250, for each operation
    for (auto op : {Op::CREATE, Op::READ, Op::UPDATE, Op::REMOVE}) {
        const std::string user = (op == Op::CREATE || op == Op::UPDATE) ? "alice" : "";
        check_refused(PersonaCmd(op, "/s/f/nosuchtask", user), "Cannot find node");
        check_refused(PersonaCmd(op, "/", user), "Cannot find node");
        check_refused(PersonaCmd(op, "/s/f/t/alias0", user), "alias");
    }
}

///
/// @brief Verifies that the server itself refuses Persona requests with an unknown operation, a path that is not
///        absolute, or a missing, unexpected or invalid user.
///
ECF_TEST_CASE_WITH(test_requests_built_without_the_client_checks, Fixture) {
    // R-CMD-0230: the server checks again everything the client checks
    check_refused(with_unknown_operation(), "unknown operation");
    check_refused(PersonaCmd::make_unchecked(Op::READ, "", ""), "absolute");
    check_refused(PersonaCmd::make_unchecked(Op::CREATE, "", "alice"), "absolute");
    // a relative path that the lookup of the server would otherwise resolve
    ECF_REQUIRE(defs->findAbsNode("s/f"));
    check_refused(PersonaCmd::make_unchecked(Op::CREATE, "s/f", "alice"), "absolute");
    check_refused(PersonaCmd::make_unchecked(Op::READ, "s/f", ""), "absolute");
    check_refused(PersonaCmd::make_unchecked(Op::CREATE, "/s", ""), "requires a user");
    check_refused(PersonaCmd::make_unchecked(Op::UPDATE, "/s", ""), "requires a user");
    check_refused(PersonaCmd::make_unchecked(Op::READ, "/s", "alice"), "does not take a user");
    check_refused(PersonaCmd::make_unchecked(Op::REMOVE, "/s", "alice"), "does not take a user");
    // R-CMD-0240: the syntax of the user
    for (const auto* user : {"1000", "-alice", "alice:ops", "al ice", "a/b", "<n/a>"}) {
        check_refused(PersonaCmd::make_unchecked(Op::CREATE, "/s", user), "ersona");
    }
    handle(Op::CREATE, "/s", "alice");
    check_refused(PersonaCmd::make_unchecked(Op::UPDATE, "/s", "1000"), "ersona");
    ECF_CHECK_EQUAL(persona_of("/s")->user(), "alice");
}

namespace {

/// Returns the entries of the edit history of the node that mention the Persona command
std::vector<std::string> persona_history(const Defs& defs, const std::string& path) {
    std::vector<std::string> entries;
    for (const auto& entry : defs.get_edit_history(path)) {
        if (entry.find("--persona") != std::string::npos) {
            entries.push_back(entry);
        }
    }
    return entries;
}

/// Handles a group of commands as the server does, returning the reply of the group
STC_Cmd_ptr group_reply(MockServer& server, const std::vector<Cmd_ptr>& commands, Cmd_ptr* group_cmd = nullptr) {
    auto group = std::make_shared<GroupCTSCmd>();
    for (const auto& command : commands) {
        group->addChild(command);
    }
    if (group_cmd) {
        *group_cmd = group;
    }
    ClientToServerRequest request;
    request.set_cmd(group);
    STC_Cmd_ptr reply = request.handleRequest(&server);
    ECF_REQUIRE(reply);
    return reply;
}

/// Handles a group of commands as the server does, returning whether every command succeeded
bool handle_group(MockServer& server, const std::vector<Cmd_ptr>& commands) {
    return group_reply(server, commands)->ok();
}

} // namespace

///
/// @brief Verifies that an accepted change of a Persona sets the message flag of its node only, and that reads and
///        refused changes do not.
///
ECF_TEST_CASE_WITH(test_message_flag_of_a_change, Fixture) {
    // An accepted change sets the message flag of its node, as any edit recorded in its history; a read and a
    // refused change leave it as it is
    auto flagged = [this](const std::string& path) {
        return defs->findAbsNode(path)->get_flag().is_set(ecf::Flag::MESSAGE);
    };
    ECF_REQUIRE(!flagged("/s") && !flagged("/s/f"));

    handle(Op::READ, "/s");
    check_refused(PersonaCmd(Op::REMOVE, "/s"), "no Persona");
    ECF_CHECK(!flagged("/s"));

    for (auto op : {Op::CREATE, Op::UPDATE, Op::REMOVE}) {
        defs->findAbsNode("/s")->get_flag().clear(ecf::Flag::MESSAGE);
        handle(op, "/s", op == Op::REMOVE ? "" : "alice");
        ECF_CHECKM(flagged("/s"), PersonaCmd::to_string(op));
    }
    ECF_CHECK(!flagged("/s/f"));
}

///
/// @brief Verifies that Persona changes within a group are recorded in the edit history of their node only, and that
///        reads and refused changes are not recorded.
///
ECF_TEST_CASE_WITH(test_edit_history_of_changes_within_groups, Fixture) {
    // R-CMD-0330: an accepted change is recorded on its node; a read and a refused change are recorded nowhere
    defs->findAbsNode("/s/f/t")->addLabel(Label("lbl", "value"));
    defs->beginAll();

    // A change followed by a refused change: the first is kept and recorded, the second recorded nowhere
    ECF_CHECK(!handle_group(
        server,
        {std::make_shared<PersonaCmd>(Op::CREATE, "/s", "alice"), std::make_shared<PersonaCmd>(Op::REMOVE, "/s/f")}));
    ECF_REQUIRE(persona_of("/s"));
    ECF_CHECK(defs->findAbsNode("/s")->get_flag().is_set(ecf::Flag::MESSAGE));
    ECF_CHECK(!defs->findAbsNode("/s/f")->get_flag().is_set(ecf::Flag::MESSAGE));
    ECF_REQUIRE_EQUAL(persona_history(*defs, "/s").size(), 1U);
    ECF_CHECK(persona_history(*defs, "/s").front().find("--persona=create /s alice") != std::string::npos);
    ECF_CHECK(persona_history(*defs, "/s/f").empty());
    ECF_CHECK(persona_history(*defs, "/").empty());

    // A change with a read
    ECF_CHECK(handle_group(
        server,
        {std::make_shared<PersonaCmd>(Op::CREATE, "/s/f", "bob"), std::make_shared<PersonaCmd>(Op::READ, "/s")}));
    ECF_CHECK_EQUAL(persona_history(*defs, "/s/f").size(), 1U);
    ECF_CHECK_EQUAL(persona_history(*defs, "/s").size(), 1U);
    ECF_CHECK(persona_history(*defs, "/").empty());

    // A change within a group holding a task command
    defs->findAbsNode("/s")->get_flag().clear(ecf::Flag::MESSAGE);
    ECF_CHECK(handle_group(server,
                           {std::make_shared<PersonaCmd>(Op::UPDATE, "/s", "charlie"),
                            std::make_shared<LabelCmd>("/s/f/t",
                                                       Submittable::DUMMY_JOBS_PASSWORD(),
                                                       Submittable::DUMMY_PROCESS_OR_REMOTE_ID(),
                                                       1,
                                                       "lbl",
                                                       "new")}));
    ECF_CHECK_EQUAL(persona_of("/s")->user(), "charlie");
    ECF_CHECK(defs->findAbsNode("/s")->get_flag().is_set(ecf::Flag::MESSAGE));
    ECF_REQUIRE_EQUAL(persona_history(*defs, "/s").size(), 2U);
    ECF_CHECK(persona_history(*defs, "/s").back().find("--persona=update /s charlie") != std::string::npos);
    ECF_CHECK(persona_history(*defs, "/").empty());
}

///
/// @brief Verifies that the client prints the result of each read of a group, so that a change between two reads shows
///        in the second.
///
ECF_TEST_CASE_WITH(test_client_prints_every_read_of_a_group, Fixture) {
    // R-CMD-0290 and R-CMD-0360: two reads of a group, with a change between, are each printed with their own result
    handle(Op::CREATE, "/s", "alice");
    Cmd_ptr group;
    STC_Cmd_ptr reply = group_reply(server,
                                    {std::make_shared<PersonaCmd>(Op::READ, "/s/f/t"),
                                     std::make_shared<PersonaCmd>(Op::CREATE, "/s/f", "charlie"),
                                     std::make_shared<PersonaCmd>(Op::READ, "/s/f/t")},
                                    &group);
    ECF_REQUIREM(reply->ok(), reply->error());

    ServerReply server_reply;
    server_reply.clear_for_invoke(true);
    std::ostringstream captured;
    auto* previous = std::cout.rdbuf(captured.rdbuf());
    reply->handle_server_response(server_reply, group, false);
    std::cout.rdbuf(previous);

    ECF_CHECK_EQUAL(captured.str(),
                    "persona=<n/a>\neffective=alice\norigin=/s\n"
                    "persona=<n/a>\neffective=charlie\norigin=/s/f\n");
}

///
/// @brief Verifies that the client prints the reply to a Persona read unchanged, followed by a newline.
///
ECF_TEST_CASE(test_client_prints_the_reply_of_read) {
    // R-CMD-0290: three lines, in this order
    SStringCmd reply("persona=<n/a>\neffective=alice\norigin=/s");
    ServerReply server_reply;
    server_reply.clear_for_invoke(true);

    std::ostringstream captured;
    auto* previous = std::cout.rdbuf(captured.rdbuf());
    reply.handle_server_response(server_reply, Cmd_ptr(), false);
    std::cout.rdbuf(previous);

    ECF_CHECK_EQUAL(captured.str(), "persona=<n/a>\neffective=alice\norigin=/s\n");
}

///
/// @brief Verifies that a decoding error from a server older than 5.20.0 is explained by its version, and that other
///        errors and implausible versions are not.
///
ECF_TEST_CASE(test_older_server_is_explained_from_its_version) {
    ECF_CHECK_EQUAL(std::string(PersonaCmd::minimum_server_version()), "5.20.0");

    // R-CLI-0850: a server older than the minimum version cannot decode the request
    for (const auto* version : {"5.19.0", "5.19.1", "5.8.4", "4.17.0"}) {
        const std::string error = std::string(" ->Server:host@3141 (") + version + ") replied with: Invalid argument";
        const std::string explained = PersonaCmd::explain_older_server(error).value_or("");
        ECF_CHECKM(explained.find("5.20.0 or later") != std::string::npos, {version, ": ", explained});
        ECF_CHECK(explained.find(std::string("(") + version + ") does not support") != std::string::npos);
        ECF_CHECK(explained.find(error) != std::string::npos);
    }

    // The decoding error is the one of the server, at the end of the error, not a text within the request
    const std::string from_request = "Error: request( --persona=read /x->Server:h (5.1.0) replied with: Invalid "
                                     "argument ) failed! Server reply:  ->Server:host@3141 (5.20.0) replied with: "
                                     "End of file";
    ECF_CHECK(!PersonaCmd::explain_older_server(from_request).has_value());
    // A version that cannot be a real one is left as it is, without failing
    ECF_CHECK(!PersonaCmd::explain_older_server(
                   " ->Server:host@3141 (99999999999999999999.1.0) replied with: Invalid argument")
                   .has_value());
    ECF_CHECK(!PersonaCmd::explain_older_server(" ->Server:host@3141 (5.19.01234567890) replied with: Invalid argument")
                   .has_value());

    // A server supporting the command, or an error that is not a decoding error, is reported as it is
    for (const auto* error : {" ->Server:host@3141 (5.20.0) replied with: Invalid argument",
                              " ->Server:host@3141 (6.0.0) replied with: Invalid argument",
                              " ->Server:host@3141 (5.19.0) replied with: End of file",
                              "Cannot find node at path '/s'",
                              "Server replied with: invalid_argument(Could not decode client protocol)"}) {
        ECF_CHECKM(!PersonaCmd::explain_older_server(error).has_value(), error);
    }
}

///
/// @brief Verifies that a failure is explained by a reported server version older than 5.20.0, and not by 5.20.0 or
///        later, or by an unknown or malformed version.
///
ECF_TEST_CASE(test_older_server_is_explained_from_the_version_it_reports) {
    // R-CLI-0850 over HTTP: the version is asked separately, after the connection closed without a reply
    const std::string error = "Error: request( --persona=read /s ) failed! closed without a reply";
    for (const auto* version : {"5.19.0", "5.19.1", "4.17.0", "5.8.4.alpha"}) {
        const std::string explained = PersonaCmd::explain_older_server_version(version, error).value_or("");
        ECF_CHECKM(explained.find("5.20.0 or later") != std::string::npos, {version, ": ", explained});
        ECF_CHECK(explained.find(error) != std::string::npos);
    }
    // A current server, an unknown version, or one that cannot be a real one: the failure is reported as it is
    for (const auto* version :
         {"5.20.0", "6.0.0", "", "unknown", "5.19", "99999999999999999999.1.0", "5.19.01234567890"}) {
        ECF_CHECKM(!PersonaCmd::explain_older_server_version(version, error).has_value(), version);
    }
}

///
/// @brief Setting a Persona checks its syntax only: with Personas enabled, and an account database that fails if
///        consulted, the server accepts through --persona, --load and --replace a Persona of an account that does not
///        exist (R-MOD-0050).
///
ECF_TEST_CASE(test_setting_a_persona_never_consults_the_accounts) {
    Fixture fixture;
    auto db = std::make_shared<ecf::test::scaffold::FakeAccountDatabase>();
    db->fail_lookups(true, true);
    System::Configuration configuration;
    configuration.personas_enabled = true;
    configuration.accounts         = db;
    System::instance()->set_configuration(configuration);
    struct Destroy
    {
        ~Destroy() { System::destroy(); }
    } destroy;

    const std::string account = "ecfnosuchaccount1958";
    ECF_CHECK_NO_THROW(fixture.handle(Op::CREATE, "/s/f/t", account));
    ECF_REQUIRE(fixture.persona_of("/s/f/t"));
    ECF_CHECK_EQUAL(fixture.persona_of("/s/f/t")->user(), account);

    // --load and --replace of definitions holding the Persona
    auto client_defs = Defs::create();
    client_defs->add_suite("s2")->add_task("t")->addPersona(PersonaAttr::create(account));
    STC_Cmd_ptr loaded = LoadDefsCmd(client_defs, true).handleRequest(&fixture.server);
    ECF_REQUIRE(loaded);
    ECF_CHECKM(loaded->ok(), loaded->error());
    ECF_REQUIRE(fixture.persona_of("/s2/t"));

    auto replacement = Defs::create();
    replacement->add_suite("s")->add_family("f")->add_task("t")->addPersona(PersonaAttr::create(account + "b"));
    STC_Cmd_ptr replaced = ReplaceNodeCmd("/s/f", false, replacement, true).handleRequest(&fixture.server);
    ECF_REQUIRE(replaced);
    ECF_CHECKM(replaced->ok(), replaced->error());
    ECF_REQUIRE(fixture.persona_of("/s/f/t"));
    ECF_CHECK_EQUAL(fixture.persona_of("/s/f/t")->user(), account + "b");
}

///
/// @brief With Personas enabled, a --kill and a --status whose command cannot run as its Persona return the reason to
///        the client, the active task keeping its state (R-EXE-0720, R-EXE-0730, R-EXE-0740); an active task under a
///        Persona cannot be moved by --plug, as today.
///
ECF_TEST_CASE(test_refused_kill_and_status_reach_the_client) {
    Fixture fixture;
    auto db = std::make_shared<ecf::test::scaffold::FakeAccountDatabase>();
    System::Configuration configuration;
    configuration.personas_enabled = true;
    configuration.accounts         = db;
    System::instance()->set_configuration(configuration);
    struct Destroy
    {
        ~Destroy() { System::destroy(); }
    } destroy;

    const auto suite = fixture.defs->findSuite("s");
    suite->addPersona(PersonaAttr::create("ecfnosuchaccount1958"));
    suite->addVariable(Variable("ECF_KILL_CMD", "true %ECF_RID%"));
    suite->addVariable(Variable("ECF_STATUS_CMD", "true %ECF_RID%"));
    fixture.defs->beginAll();
    auto* task = fixture.defs->findAbsNode("/s/f/t")->isSubmittable();
    task->init("4242");
    task->set_state(NState::ACTIVE);

    // The error returned to the client: an error reply, or the exception the server turns into one
    auto error_of = [&](const ClientToServerCmd& cmd) -> std::string {
        try {
            STC_Cmd_ptr reply = cmd.handleRequest(&fixture.server);
            return reply && !reply->ok() ? reply->error() : std::string();
        }
        catch (const std::exception& e) {
            return e.what();
        }
    };
    for (auto api : {PathsCmd::KILL, PathsCmd::STATUS}) {
        ECF_TEST_CONTEXT(api) {
            const auto error = error_of(PathsCmd(api, "/s/f/t"));
            ECF_CHECKM(error.find("as Persona ecfnosuchaccount1958") != std::string::npos, error);
            ECF_CHECKM(error.find("unknown") != std::string::npos, error);
            ECF_CHECK(task->state() == NState::ACTIVE);
        }
    }
    ECF_CHECK(task->get_flag().is_set(ecf::Flag::KILLCMD_FAILED));
    ECF_CHECK(task->get_flag().is_set(ecf::Flag::STATUSCMD_FAILED));

    // Moving the active task under another Persona is refused, as for any active task
    fixture.defs->add_suite("other")->addPersona(PersonaAttr::create("bob"));
    const auto plugged = error_of(PlugCmd("/s/f/t", "/other"));
    ECF_CHECKM(plugged.find("is active") != std::string::npos, plugged);
    ECF_CHECK(fixture.defs->findAbsNode("/s/f/t"));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
