// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "MockServer.hpp"
#include "TestHelper.hpp"
#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/base/ClientToServerRequest.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/cts/user/AlterCmd.hpp"
#include "ecflow/base/cts/user/ForceCmd.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/RequeueNodeCmd.hpp"
#include "ecflow/base/stc/SSyncCmd.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Pid.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/AbstractObserver.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/SuiteChanged.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Pins the behaviour of `--alter change repeat <value>` (AlterCmd::REPEAT): handling by the server,
///        persistence of the request, and synchronisation of the result with clients.
///

namespace {

///
/// Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct LogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_alter_cmd_repeat.log"};
    ~LogFixture() { ecf::System::destroy(); }
};

///
/// @brief Creates a request to change the Repeat of the given nodes.
///
Cmd_ptr change_repeat(const std::vector<std::string>& paths, const std::string& value) {
    return std::make_shared<AlterCmd>(paths, AlterCmd::REPEAT, value, "");
}

Cmd_ptr change_repeat(const std::string& path, const std::string& value) {
    return change_repeat(std::vector<std::string>{path}, value);
}

///
/// @brief Handles a request that is expected to fail, and retrieves the error.
///
/// @return the error message, or an empty string if the request succeeded
///
std::string error_of(Defs& defs, Cmd_ptr cmd) {
    ClientToServerRequest request;
    request.set_cmd(cmd);
    MockServer server(&defs);
    try {
        request.handleRequest(&server);
    }
    catch (const std::runtime_error& e) {
        return e.what();
    }
    return std::string{};
}

///
/// @brief Checks that the error contains the given fragment.
///
void check_error(const std::string& error, const std::string& fragment) {
    ECF_CHECKM(error.find(fragment) != std::string::npos,
               {"expected '", fragment, "' in the error, but found: '", error, "'"});
}

///
/// @brief The outcome of an incremental sync of a client with a server.
///
struct Synced
{
    defs_ptr server;
    defs_ptr client;
    bool in_sync{false};
    bool full_sync{false};
};

///
/// @brief Creates two identical definitions, applies the change to the one of the server, and synchronises the
///        client with it.
///
template <typename MAKE, typename CHANGE>
Synced sync_after(MAKE make_defs, CHANGE change) {
    Synced synced;
    synced.server = make_defs();
    synced.client = make_defs();
    synced.server->server_state().set_state(SState::HALTED);
    synced.client->server_state().set_state(SState::HALTED);
    ECF_REQUIRE(*synced.server == *synced.client);

    ServerReply server_reply;
    server_reply.set_client_defs(synced.client);
    unsigned int client_state_change_no  = Ecf::state_change_no();
    unsigned int client_modify_change_no = Ecf::modify_change_no();

    Ecf::set_server(true);
    change(*synced.server);
    Ecf::set_server(false);
    ECF_REQUIRE(!(*synced.server == *synced.client));

    MockServer mock_server(synced.server);
    SSyncCmd cmd(0, client_state_change_no, client_modify_change_no, &mock_server);
    cmd.do_sync(server_reply);
    synced.in_sync   = server_reply.in_sync();
    synced.full_sync = server_reply.full_sync();
    return synced;
}

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE_WITH(T_AlterCmdRepeat, LogFixture)

/*
 * Test Suite: ::handling
 * ************************************************************ */

ECF_TEST_SUITE(handling)

///
/// @brief Verifies that a change repeat request sets a date-time repeat to the given instant.
///
ECF_TEST_CASE(change_repeat_datetime) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->addRepeat(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));

    TestHelper::invokeRequest(&defs, change_repeat(s->absNodePath(), "20240101T180000"));
    ECF_CHECK_EQUAL(s->repeat().valueAsString(), "20240101T180000");
}

///
/// @brief Verifies that a change repeat request sets a date-time list repeat to the given member.
///
ECF_TEST_CASE(change_repeat_datetimelist) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->addRepeat(RepeatDateTimeList(
        "DTL", {ecf::repeat::parse_instant("20240101T000000"), ecf::repeat::parse_instant("20240102T120000")}));

    TestHelper::invokeRequest(&defs, change_repeat(s->absNodePath(), "20240102T120000"));
    ECF_CHECK_EQUAL(s->repeat().valueAsString(), "20240102T120000");
    ECF_CHECK_EQUAL(s->repeat().index_or_value(), 1);
}

///
/// @brief Verifies that a change repeat request with a plain value succeeds on a day repeat and leaves its kind and
///        step unchanged.
///
ECF_TEST_CASE(change_repeat_day_is_ignored) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->addRepeat(RepeatDay(2));

    TestHelper::invokeRequest(&defs, change_repeat(s->absNodePath(), "5"), false);
    ECF_CHECK_EQUAL(s->repeat().step(), 2);
    ECF_CHECK(s->repeat().is_repeat_day());
}

///
/// @brief Verifies that one change repeat request for several paths is interpreted by each repeat, as an integer or as
///        a member of an enumeration.
///
ECF_TEST_CASE(change_repeat_on_several_paths) {
    Defs defs;
    suite_ptr s  = defs.add_suite("s");
    task_ptr t1  = s->add_task("t1");
    task_ptr t2  = s->add_task("t2");
    family_ptr f = s->add_family("f");
    t1->addRepeat(RepeatInteger("N", 0, 10, 1));
    t2->addRepeat(RepeatEnumerated("E", {"1", "3", "5", "7"}));
    f->addRepeat(RepeatDateList("DL", {20260101, 20260103}));

    // The value is interpreted by each Repeat in turn: an integer, a member of the enumeration, an index...
    TestHelper::invokeRequest(&defs,
                              change_repeat(std::vector<std::string>{t1->absNodePath(), t2->absNodePath()}, "3"));
    ECF_CHECK_EQUAL(t1->repeat().value(), 3);
    ECF_CHECK_EQUAL(t2->repeat().index_or_value(), 1); // the member "3"
}

ECF_TEST_SUITE_END() // handling

/*
 * Test Suite: ::errors
 * ************************************************************ */

ECF_TEST_SUITE(errors)

///
/// @brief Verifies that a change repeat request for a node without a repeat is refused, with an error that names the
///        node.
///
ECF_TEST_CASE(change_repeat_on_node_without_repeat_is_refused) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");

    auto error = error_of(defs, change_repeat(t->absNodePath(), "1"));
    check_error(error, "Alter (change) failed for /s/t");
    check_error(error, "Could not find repeat on /s/t");
}

///
/// @brief Verifies that a change repeat request for a path that does not exist is refused, with an error that names the
///        path.
///
ECF_TEST_CASE(change_repeat_on_unknown_node_is_refused) {
    Defs defs;
    defs.add_suite("s");

    auto error = error_of(defs, change_repeat("/s/unknown", "1"));
    check_error(error, "Could not find node at path /s/unknown");
}

///
/// @brief Verifies that a change repeat request with a malformed, invalid, out of range or off-step date is refused by
///        the server, and leaves the date unchanged.
///
ECF_TEST_CASE(change_repeat_with_invalid_value_is_refused) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    t->addRepeat(RepeatDate("YMD", 20260101, 20261231, 7));

    struct Case
    {
        std::string value;
        std::string fragment;
    };
    const std::vector<Case> cases{
        {"", "expected 8 characters"},
        {"2026010", "expected 8 characters"},
        {"2026010x", "is not convertible to an long"},
        {"20260230", "is not valid"},
        {"20251225", "should be in the range"},
        {"20260102", "is not in line with the delta/step"},
    };
    for (const auto& c : cases) {
        auto error = error_of(defs, change_repeat(t->absNodePath(), c.value));
        check_error(error, "Alter (change) failed for /s/t");
        check_error(error, c.fragment);
        ECF_CHECK_EQUAL(t->repeat().value(), 20260101);
    }
}

///
/// @brief Verifies that a change repeat request with an unknown member or index is refused for date list, enumerated
///        and string repeats, and leaves them unchanged.
///
ECF_TEST_CASE(change_repeat_with_non_member_is_refused) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t1 = s->add_task("t1");
    task_ptr t2 = s->add_task("t2");
    task_ptr t3 = s->add_task("t3");
    t1->addRepeat(RepeatDateList("DL", {20260101, 20260103}));
    t2->addRepeat(RepeatEnumerated("E", {"a", "b"}));
    t3->addRepeat(RepeatString("S", {"a", "b"}));

    check_error(error_of(defs, change_repeat(t1->absNodePath(), "20260102")), "is not a valid member");
    check_error(error_of(defs, change_repeat(t2->absNodePath(), "c")), "is not a valid index or a member");
    check_error(error_of(defs, change_repeat(t2->absNodePath(), "2")), "is not a valid index");
    check_error(error_of(defs, change_repeat(t3->absNodePath(), "c")), "is not a valid index or member");
    check_error(error_of(defs, change_repeat(t3->absNodePath(), "2")), "is not a valid index");

    ECF_CHECK_EQUAL(t1->repeat().index_or_value(), 0);
    ECF_CHECK_EQUAL(t2->repeat().index_or_value(), 0);
    ECF_CHECK_EQUAL(t3->repeat().index_or_value(), 0);
}

///
/// @brief Verifies that a change repeat request refused by one of several nodes is still applied to the others, and
///        that the error names only the node that refused it.
///
ECF_TEST_CASE(change_repeat_on_several_paths_is_applied_per_path) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t1 = s->add_task("t1");
    task_ptr t2 = s->add_task("t2");
    task_ptr t3 = s->add_task("t3");
    t1->addRepeat(RepeatInteger("N", 0, 10, 1));
    t2->addRepeat(RepeatInteger("N", 0, 3, 1));
    t3->addRepeat(RepeatInteger("N", 0, 10, 1));

    // The request fails for the path whose Repeat refuses the value, and is still applied to the others
    auto error = error_of(
        defs, change_repeat(std::vector<std::string>{t1->absNodePath(), t2->absNodePath(), t3->absNodePath()}, "5"));
    check_error(error, "Alter (change) failed for /s/t2");
    ECF_CHECKM(error.find("/s/t1") == std::string::npos, {"unexpected error for /s/t1: ", error});
    ECF_CHECKM(error.find("/s/t3") == std::string::npos, {"unexpected error for /s/t3: ", error});

    ECF_CHECK_EQUAL(t1->repeat().value(), 5);
    ECF_CHECK_EQUAL(t2->repeat().value(), 0);
    ECF_CHECK_EQUAL(t3->repeat().value(), 5);
}

///
/// @brief Verifies that a change repeat request is built without checking its value, even when it is empty or
///        meaningless.
///
ECF_TEST_CASE(change_repeat_value_is_not_validated_by_the_client) {
    // Any value, empty included, is accepted when the request is built; only the server validates it
    const std::vector<std::string> paths{"/s/t"};
    ECF_CHECK_NO_THROW(AlterCmd(paths, "change", "repeat", "", ""));
    ECF_CHECK_NO_THROW(AlterCmd(paths, "change", "repeat", "garbage", ""));
    ECF_CHECK_NO_THROW(AlterCmd(paths, "change", "repeat", "--begin 20260101 --end 20261231", ""));
}

ECF_TEST_SUITE_END() // errors

/*
 * Test Suite: ::persistence
 * ************************************************************ */

ECF_TEST_SUITE(persistence)

///
/// @brief Verifies that a change repeat request keeps its paths and value, spaces and options included, after being
///        saved and restored.
///
ECF_TEST_CASE(change_repeat_request_survives_a_round_trip) {
    for (const std::string value : {"20260101", "a value with spaces", "--begin 20260101 --end 20261231"}) {
        ClientToServerRequest request;
        request.set_cmd(change_repeat(std::vector<std::string>{"/s/t1", "/s/t2"}, value));

        std::string text;
        ecf::save_as_string(text, request);

        ClientToServerRequest restored;
        ecf::restore_from_string(text, restored);
        ECF_CHECKM(restored == request, {"expected the request to survive a round trip: ", text});

        auto* cmd = dynamic_cast<AlterCmd*>(restored.get_cmd().get());
        ECF_REQUIRE(cmd);
        ECF_CHECK_EQUAL(cmd->name(), value);
        ECF_CHECK_EQUAL(cmd->value(), "");
        ECF_CHECK_EQUAL(cmd->change_attr_type(), AlterCmd::REPEAT);
    }
}

///
/// @brief Verifies that two change repeat requests are equal when path and value are the same, and differ when only the
///        value differs.
///
ECF_TEST_CASE(change_repeat_requests_differing_by_value_differ) {
    ClientToServerRequest a;
    a.set_cmd(change_repeat("/s/t", "1"));
    ClientToServerRequest b;
    b.set_cmd(change_repeat("/s/t", "2"));
    ClientToServerRequest c;
    c.set_cmd(change_repeat("/s/t", "1"));

    ECF_CHECK(!(a == b));
    ECF_CHECK(a == c);
}

///
/// @brief Verifies that a change repeat request is printed as the matching --alter command, without quotes around the
///        value, for one or more paths.
///
ECF_TEST_CASE(change_repeat_request_is_printed_unquoted) {
    {
        AlterCmd cmd(std::vector<std::string>{"/s/t"}, AlterCmd::REPEAT, "20260101", "");
        std::string printed;
        cmd.print_only(printed);
        ECF_CHECK_EQUAL(printed, "--alter change repeat 20260101 /s/t");
    }
    {
        AlterCmd cmd(std::vector<std::string>{"/s/t"}, AlterCmd::REPEAT, "--begin 20260101 --end 20261231", "");
        std::string printed;
        cmd.print_only(printed);
        ECF_CHECK_EQUAL(printed, "--alter change repeat --begin 20260101 --end 20261231 /s/t");
    }
    {
        AlterCmd cmd(std::vector<std::string>{"/s/t1", "/s/t2"}, AlterCmd::REPEAT, "20260101", "");
        std::string printed;
        cmd.print(printed);
        const std::string expected = "--alter change repeat 20260101 /s/t1 /s/t2 :";
        ECF_CHECKM(printed.rfind(expected, 0) == 0, {"expected '", expected, "...' but found ", printed});
    }
}

ECF_TEST_SUITE_END() // persistence

/*
 * Test Suite: ::synchronisation
 * ************************************************************ */

ECF_TEST_SUITE(synchronisation)

///
/// @brief Verifies that a change of the value of a family repeat and of a task repeat reaches the client by an
///        incremental sync, which keeps the other attributes.
///
ECF_TEST_CASE(change_repeat_reaches_client_through_incremental_sync) {
    auto make_defs = []() {
        auto defs    = Defs::create();
        suite_ptr s  = defs->add_suite("s");
        family_ptr f = s->add_family("f");
        f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
        f->addEvent(Event("e"));
        f->addMeter(Meter("m", 0, 100));
        f->addLabel(Label("l", "value"));
        f->add_task("t")->addRepeat(RepeatInteger("N", 0, 10, 2));
        defs->beginAll();
        return defs;
    };

    defs_ptr server_defs = make_defs();
    defs_ptr client_defs = make_defs();
    server_defs->server_state().set_state(SState::HALTED);
    client_defs->server_state().set_state(SState::HALTED);

    ServerReply server_reply;
    server_reply.set_client_defs(client_defs);
    ECF_REQUIRE(*server_defs == *client_defs);

    unsigned int client_state_change_no  = Ecf::state_change_no();
    unsigned int client_modify_change_no = Ecf::modify_change_no();

    TestHelper::invokeRequest(server_defs.get(), change_repeat("/s/f", "20260315"));
    TestHelper::invokeRequest(server_defs.get(), change_repeat("/s/f/t", "4"));
    ECF_REQUIRE(!(*server_defs == *client_defs));

    MockServer mock_server(server_defs);
    SSyncCmd cmd(0, client_state_change_no, client_modify_change_no, &mock_server);
    ECF_CHECK(cmd.do_sync(server_reply));
    ECF_CHECK(server_reply.in_sync());
    ECF_CHECK(!server_reply.full_sync());

    auto client_f = client_defs->findAbsNode("/s/f");
    auto client_t = client_defs->findAbsNode("/s/f/t");
    ECF_REQUIRE(client_f && client_t);
    ECF_CHECK_EQUAL(client_f->repeat().value(), 20260315);
    ECF_CHECK_EQUAL(client_t->repeat().value(), 4);
    ECF_CHECK_EQUAL(client_f->repeat().start(), 20260101);
    ECF_CHECK_EQUAL(client_f->repeat().end(), 20261231);
    ECF_CHECK_EQUAL(client_f->repeat().step(), 1);
    ECF_CHECK_EQUAL(client_f->events().size(), 1u);
    ECF_CHECK_EQUAL(client_f->meters().size(), 1u);
    ECF_CHECK_EQUAL(client_f->labels().size(), 1u);

    DebugEquality debug_equality; // only has effect in DEBUG build
    ECF_CHECKM(*server_defs == *client_defs, "expected client and server to be the same after sync");
}

///
/// @brief Verifies that a repeat replaced by one with other limits, or of another kind, reaches the client by an
///        incremental sync.
///
ECF_TEST_CASE(replaced_repeat_reaches_client_through_incremental_sync) {
    auto make_defs = []() {
        auto defs    = Defs::create();
        family_ptr f = defs->add_suite("s")->add_family("f");
        f->addRepeat(RepeatInteger("N", 0, 10, 1));
        f->addEvent(Event("e"));
        f->add_task("t");
        defs->beginAll();
        return defs;
    };

    {
        // other bounds, and another value
        auto synced = sync_after(make_defs, [](Defs& defs) {
            auto f = defs.findAbsNode("/s/f");
            ecf::SuiteChanged1 changed(f->suite());
            f->deleteRepeat();
            f->addRepeat(RepeatInteger("N", 0, 20, 2));
            f->changeRepeat("6");
        });
        ECF_CHECK(synced.in_sync);
        ECF_CHECK(!synced.full_sync);
        const auto& rep = synced.client->findAbsNode("/s/f")->repeat();
        ECF_CHECK_EQUAL(rep.end(), 20);
        ECF_CHECK_EQUAL(rep.step(), 2);
        ECF_CHECK_EQUAL(rep.value(), 6);
        ECF_CHECK_EQUAL(synced.client->findAbsNode("/s/f")->events().size(), 1u);
        ECF_CHECK(*synced.server == *synced.client);
    }
    {
        // another kind
        auto synced = sync_after(make_defs, [](Defs& defs) {
            auto f = defs.findAbsNode("/s/f");
            ecf::SuiteChanged1 changed(f->suite());
            f->deleteRepeat();
            f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
        });
        ECF_CHECK(!synced.full_sync);
        const auto& rep = synced.client->findAbsNode("/s/f")->repeat();
        ECF_CHECK(rep.repeatBase()->isDate());
        ECF_CHECK_EQUAL(synced.client->findAbsNode("/s/f")->findGenVariable("YMD_YYYY").value(), "2026");
        ECF_CHECK(*synced.server == *synced.client);
    }
}

///
/// @brief Verifies that incremental sync transfers changed values for all repeat kinds except day repeats, including
///        expired integer and date repeats.
///
ECF_TEST_CASE(value_change_of_every_kind_reaches_client_through_incremental_sync) {
    auto make_defs = []() {
        auto defs   = Defs::create();
        suite_ptr s = defs->add_suite("s");
        s->add_family("datetime")->addRepeat(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
        s->add_family("datelist")->addRepeat(RepeatDateList("DL", {20260101, 20260102}));
        s->add_family("datetimelist")
            ->addRepeat(RepeatDateTimeList(
                "DTL", {ecf::repeat::parse_instant("20260101T000000"), ecf::repeat::parse_instant("20260102T000000")}));
        s->add_family("enumerated")->addRepeat(RepeatEnumerated("E", {"a", "b"}));
        s->add_family("string")->addRepeat(RepeatString("S", {"a", "b"}));
        s->add_family("integer")->addRepeat(RepeatInteger("N", 0, 2, 1));
        s->add_family("date")->addRepeat(RepeatDate("YMD", 20260101, 20260102, 1));
        defs->beginAll();
        return defs;
    };

    auto synced = sync_after(make_defs, [](Defs& defs) {
        TestHelper::invokeRequest(&defs, change_repeat("/s/datetime", "20260101T180000"));
        TestHelper::invokeRequest(&defs, change_repeat("/s/datelist", "20260102"));
        TestHelper::invokeRequest(&defs, change_repeat("/s/datetimelist", "20260102T000000"));
        TestHelper::invokeRequest(&defs, change_repeat("/s/enumerated", "b"));
        TestHelper::invokeRequest(&defs, change_repeat("/s/string", "b"));
        // completed Repeats: the value lies past the end
        for (const std::string path : {"/s/integer", "/s/date"}) {
            auto node = defs.findAbsNode(path);
            ecf::SuiteChanged1 changed(node->suite());
            while (node->repeat().valid()) {
                node->increment_repeat();
            }
        }
    });

    ECF_CHECK(synced.in_sync);
    ECF_CHECK(!synced.full_sync);
    for (const std::string path :
         {"/s/datetime", "/s/datelist", "/s/datetimelist", "/s/enumerated", "/s/string", "/s/integer", "/s/date"}) {
        const auto& client = synced.client->findAbsNode(path)->repeat();
        const auto& server = synced.server->findAbsNode(path)->repeat();
        ECF_CHECKM(client == server, {path, ": expected ", server.dump(), " but found ", client.dump()});
    }
    ECF_CHECK_EQUAL(synced.client->findAbsNode("/s/integer")->repeat().value(), 3);
    ECF_CHECK(!synced.client->findAbsNode("/s/date")->repeat().valid());
}

ECF_TEST_SUITE_END() // synchronisation

/*
 * Test Suite: ::life_cycle
 * ************************************************************ */

ECF_TEST_SUITE(life_cycle)

///
/// @brief Verifies that a requeue of a task, or of its family, resets a changed repeat to its start.
///
ECF_TEST_CASE(requeue_resets_a_changed_repeat_to_its_start) {
    Defs defs;
    suite_ptr s  = defs.add_suite("s");
    family_ptr f = s->add_family("f");
    f->addRepeat(RepeatInteger("I", 0, 1, 1));
    task_ptr t = f->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));
    defs.beginAll();
    defs.server_state().set_state(SState::HALTED); // no job submission, so that the tasks stay queued

    // the requeue of the node resets its own Repeat
    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "5"));
    TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(t->absNodePath())));
    ECF_CHECK_EQUAL(t->repeat().value(), 0);

    // the requeue of a parent resets the Repeats of its children
    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "5"));
    TestHelper::invokeRequest(&defs, change_repeat(f->absNodePath(), "1"));
    TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(f->absNodePath())));
    ECF_CHECK_EQUAL(t->repeat().value(), 0);
    ECF_CHECK_EQUAL(f->repeat().value(), 0);
}

///
/// @brief Verifies that beginning a suite resets a repeat changed beforehand to its start.
///
ECF_TEST_CASE(begin_resets_a_changed_repeat_to_its_start) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));

    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "5"));
    ECF_REQUIRE_EQUAL(t->repeat().value(), 5);
    defs.beginAll();
    ECF_CHECK_EQUAL(t->repeat().value(), 0);
}

///
/// @brief Verifies that a recursive force complete that sets repeats to their last value moves a task repeat past its
///        end, but leaves the task queued.
///
ECF_TEST_CASE(force_complete_sets_a_changed_repeat_past_its_end_but_leaves_the_task_queued) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 3));
    defs.beginAll();
    defs.server_state().set_state(SState::HALTED); // no job submission, so that the task stays queued

    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "3"));
    // setting the Repeat to its last value applies to a recursive force only
    TestHelper::invokeRequest(
        &defs, Cmd_ptr(new ForceCmd(t->absNodePath(), "complete", true, true /* set Repeat to last value */)));
    // the last value is the end (10, off the step grid), then incremented once
    ECF_CHECK_EQUAL(t->repeat().value(), 13);
    ECF_CHECK(!t->repeat().valid());
    // the completion requeues the task while its Repeat is still valid, before the Repeat is set past its end
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
}

ECF_TEST_SUITE_END() // life_cycle

/*
 * Test Suite: ::side_effects
 * ************************************************************ */

ECF_TEST_SUITE(side_effects)

///
/// @brief Verifies that changing an integer repeat to the word event is refused but still sorts the events of the node.
///
ECF_TEST_CASE(value_named_like_an_attribute_kind_sorts_the_attributes) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addEvent(Event("b"));
    t->addEvent(Event("a"));
    t->addRepeat(RepeatInteger("N", 0, 10, 1));

    // the request is refused, but the events are sorted, since the value names an attribute kind
    auto error = error_of(defs, change_repeat(t->absNodePath(), "event"));
    check_error(error, "is not convertible to an long");
    ECF_REQUIRE_EQUAL(t->events().size(), 2u);
    ECF_CHECK_EQUAL(t->events()[0].name_or_number(), "a");
    ECF_CHECK_EQUAL(t->events()[1].name_or_number(), "b");
}

///
/// @brief Verifies that a root path in a change repeat request ends it without an error: later paths are not changed,
///        and errors of earlier paths are lost.
///
ECF_TEST_CASE(root_path_ends_the_request) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));

    // the paths after the root are not altered
    ECF_CHECK_EQUAL(error_of(defs, change_repeat(std::vector<std::string>{"/", t->absNodePath()}, "5")), "");
    ECF_CHECK_EQUAL(t->repeat().value(), 0);

    // the errors of the paths before the root are dropped
    ECF_CHECK_EQUAL(error_of(defs, change_repeat(std::vector<std::string>{"/s/unknown", "/"}, "5")), "");
}

///
/// @brief Verifies that a refused change of a repeat is still recorded in the edit history of the node and sets its
///        message flag.
///
ECF_TEST_CASE(edit_history_records_refused_paths) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t1 = s->add_task("t1");
    task_ptr t2 = s->add_task("t2");
    t1->addRepeat(RepeatInteger("N", 0, 10, 1));
    t2->addRepeat(RepeatInteger("N", 0, 3, 1));

    auto error = error_of(defs, change_repeat(std::vector<std::string>{t1->absNodePath(), t2->absNodePath()}, "5"));
    check_error(error, "Alter (change) failed for /s/t2");

    ECF_CHECK_EQUAL(defs.get_edit_history(t1->absNodePath()).size(), 1u);
    // the refused path is recorded too, and flagged, although its Repeat is unchanged
    ECF_CHECK_EQUAL(t2->repeat().value(), 0);
    ECF_CHECK_EQUAL(defs.get_edit_history(t2->absNodePath()).size(), 1u);
    ECF_CHECK(t2->get_flag().is_set(ecf::Flag::MESSAGE));
}

ECF_TEST_SUITE_END() // side_effects

/*
 * Test Suite: ::other_operations
 * ************************************************************ */

ECF_TEST_SUITE(other_operations)

///
/// @brief Verifies that deleting a repeat ignores the supplied name and succeeds when the node has no repeat.
///
ECF_TEST_CASE(delete_repeat) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");

    // without a Repeat, the request succeeds without effect
    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::DEL_REPEAT)), false);
    ECF_CHECK(t->repeat().empty());

    // the name, if any, is ignored
    t->addRepeat(RepeatInteger("N", 0, 10, 1));
    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::DEL_REPEAT, "other")));
    ECF_CHECK(t->repeat().empty());
}

///
/// @brief Verifies that a request to add a repeat with --alter is refused.
///
ECF_TEST_CASE(add_repeat_is_not_supported) {
    const std::vector<std::string> paths{"/s/t"};
    ECF_CHECK_THROW(AlterCmd(paths, "add", "repeat", "integer N 0 10", ""), std::runtime_error);
}

ECF_TEST_SUITE_END() // other_operations

/*
 * Test Suite: ::options
 * ************************************************************ */

ECF_TEST_SUITE(options)

///
/// @brief Verifies that a change repeat request with options changes the limits, step or value of date, date-time,
///        integer, day and string repeats.
///
ECF_TEST_CASE(change_repeat_with_options_of_each_kind) {
    Defs defs;
    suite_ptr s       = defs.add_suite("s");
    task_ptr date     = s->add_task("date");
    task_ptr datetime = s->add_task("datetime");
    task_ptr integer  = s->add_task("integer");
    task_ptr day      = s->add_task("day");
    task_ptr string   = s->add_task("string");
    date->addRepeat(RepeatDate("YMD", 20250101, 20251231, 1));
    datetime->addRepeat(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
    integer->addRepeat(RepeatInteger("N", 0, 10, 1));
    day->addRepeat(RepeatDay(1));
    string->addRepeat(RepeatString("S", {"a", "b"}));

    TestHelper::invokeRequest(&defs,
                              change_repeat(date->absNodePath(), "--begin 20260101 --end 20261231 --current 20261012"));
    ECF_CHECK_EQUAL(date->repeat().start(), 20260101);
    ECF_CHECK_EQUAL(date->repeat().end(), 20261231);
    ECF_CHECK_EQUAL(date->repeat().value(), 20261012);

    TestHelper::invokeRequest(&defs, change_repeat(datetime->absNodePath(), "--step 12:00:00"));
    ECF_CHECK_EQUAL(datetime->repeat().step(), 12 * 3600);

    TestHelper::invokeRequest(&defs, change_repeat(integer->absNodePath(), "--end 20 --step 2 --current 8"));
    ECF_CHECK_EQUAL(integer->repeat().end(), 20);
    ECF_CHECK_EQUAL(integer->repeat().value(), 8);

    TestHelper::invokeRequest(&defs, change_repeat(day->absNodePath(), "--step 2"));
    ECF_CHECK_EQUAL(day->repeat().step(), 2);

    TestHelper::invokeRequest(&defs, change_repeat(string->absNodePath(), "--current b"));
    ECF_CHECK_EQUAL(string->repeat().index_or_value(), 1);
}

///
/// @brief Verifies that a change repeat request with options that give an invalid repeat is refused, and that no option
///        is applied.
///
ECF_TEST_CASE(change_repeat_with_options_is_refused_as_a_whole) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 11, 1));

    auto error = error_of(defs, change_repeat(t->absNodePath(), "--begin 10 --current 12"));
    check_error(error, "Alter (change) failed for /s/t");
    check_error(error, "should be in the range");
    ECF_CHECK_EQUAL(t->repeat().start(), 0);
    ECF_CHECK_EQUAL(t->repeat().value(), 0);

    check_error(error_of(defs, change_repeat(t->absNodePath(), "--foo 1")), "unknown option '--foo'");
    check_error(error_of(defs, change_repeat(t->absNodePath(), "--step 0")), "the step cannot be zero");
}

///
/// @brief Verifies that a change repeat request with --end for several nodes is applied to the integer repeats, and
///        refused only by the string repeat.
///
ECF_TEST_CASE(change_repeat_with_options_on_several_paths_is_applied_per_repeat) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t1 = s->add_task("t1");
    task_ptr t2 = s->add_task("t2");
    task_ptr t3 = s->add_task("t3");
    t1->addRepeat(RepeatInteger("N", 0, 10, 1));
    t2->addRepeat(RepeatString("S", {"a", "b"}));
    t3->addRepeat(RepeatInteger("N", 0, 30, 1));

    auto error = error_of(
        defs,
        change_repeat(std::vector<std::string>{t1->absNodePath(), t2->absNodePath(), t3->absNodePath()}, "--end 20"));
    check_error(error, "Alter (change) failed for /s/t2");
    check_error(error, "the option --end does not apply to repeat string");
    ECF_CHECK_EQUAL(t1->repeat().end(), 20);
    ECF_CHECK_EQUAL(t2->repeat().index_or_value(), 0);
    ECF_CHECK_EQUAL(t3->repeat().end(), 20);
}

///
/// @brief Verifies that a change repeat request with its options split into two values is refused, and accepted when
///        they form a single value.
///
ECF_TEST_CASE(change_repeat_with_a_second_value_is_refused) {
    const std::vector<std::string> paths{"/s/t"};
    std::string error;
    try {
        AlterCmd(paths, "change", "repeat", "--begin 20260101", "--end 20261231");
    }
    catch (const std::runtime_error& e) {
        error = e.what();
    }
    check_error(error, "change repeat: expected a single value");
    check_error(error, "but also found '--end 20261231'");

    ECF_CHECK_NO_THROW(AlterCmd(paths, "change", "repeat", "--begin 20260101 --end 20261231", ""));
}

///
/// @brief Verifies that the log shows the change repeat request, and the old and new definition or value of the repeat.
///
ECF_TEST_CASE(change_repeat_is_logged) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 2));

    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "--end 20 --current 4"));
    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "6"));

    std::ifstream file("test_alter_cmd_repeat.log");
    std::stringstream log;
    log << file.rdbuf();
    const auto text = log.str();
    for (const std::string expected :
         {"Repeat at /s/t updating from 'repeat integer N 0 10 2 (current 0)' to 'repeat integer N 0 20 2 (current 4)'",
          "Repeat N at /s/t updating value from '4' to '6'",
          "--alter change repeat --end 20 --current 4 /s/t"}) {
        ECF_CHECKM(text.find(expected) != std::string::npos, {"expected '", expected, "' in\n", text});
    }
}

///
/// @brief Verifies that a requeue after a change of the begin and the value of a repeat restarts it at the new begin.
///
ECF_TEST_CASE(requeue_restarts_at_the_new_begin) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));
    defs.beginAll();
    defs.server_state().set_state(SState::HALTED); // no job submission, so that the task stays queued

    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "--begin 3 --current 6"));
    TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(t->absNodePath())));
    ECF_CHECK_EQUAL(t->repeat().value(), 3);
}

///
/// @brief Verifies that triggers on a date repeat and its generated variables are evaluated with the new date after
///        --begin moves it.
///
ECF_TEST_CASE(triggers_follow_a_change_of_the_range) {
    Defs defs;
    suite_ptr s  = defs.add_suite("s");
    family_ptr f = s->add_family("f");
    f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
    task_ptr t1 = s->add_task("t1");
    t1->add_trigger("f:YMD eq 20260201 and f:YMD_DD eq 1 and f:YMD_MM eq 2");
    task_ptr t2 = s->add_task("t2");
    t2->add_trigger("f:YMD gt 20261130");
    defs.beginAll();
    ECF_REQUIRE(!t1->triggerAst()->evaluate());
    ECF_REQUIRE(!t2->triggerAst()->evaluate());

    TestHelper::invokeRequest(&defs, change_repeat(f->absNodePath(), "--begin 20260201"));
    ECF_CHECK(t1->triggerAst()->evaluate());
    ECF_CHECK(!t2->triggerAst()->evaluate());

    TestHelper::invokeRequest(&defs, change_repeat(f->absNodePath(), "--begin 20261201"));
    ECF_CHECK(!t1->triggerAst()->evaluate());
    ECF_CHECK(t2->triggerAst()->evaluate());
}

///
/// @brief Verifies that a change of the limits and step of a repeat reaches the client by an incremental sync, with its
///        generated variables updated.
///
ECF_TEST_CASE(change_of_the_range_reaches_client_through_incremental_sync) {
    auto make_defs = []() {
        auto defs    = Defs::create();
        family_ptr f = defs->add_suite("s")->add_family("f");
        f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
        f->addEvent(Event("e"));
        f->addMeter(Meter("m", 0, 100));
        f->add_task("t")->addRepeat(RepeatInteger("N", 0, 10, 1));
        defs->beginAll();
        return defs;
    };

    auto synced = sync_after(make_defs, [](Defs& defs) {
        TestHelper::invokeRequest(&defs, change_repeat("/s/f", "--begin 20260201 --end 20260331 --step 7"));
        TestHelper::invokeRequest(&defs, change_repeat("/s/f/t", "--current 5"));
    });
    ECF_CHECK(synced.in_sync);
    ECF_CHECK(!synced.full_sync);

    const auto& client_f = *synced.client->findAbsNode("/s/f");
    ECF_CHECK_EQUAL(client_f.repeat().start(), 20260201);
    ECF_CHECK_EQUAL(client_f.repeat().end(), 20260331);
    ECF_CHECK_EQUAL(client_f.repeat().step(), 7);
    ECF_CHECK_EQUAL(client_f.repeat().value(), 20260201);
    ECF_CHECK_EQUAL(client_f.findGenVariable("YMD_MM").value(), "02");
    ECF_CHECK_EQUAL(client_f.events().size(), 1u);
    ECF_CHECK_EQUAL(client_f.meters().size(), 1u);
    ECF_CHECK_EQUAL(synced.client->findAbsNode("/s/f/t")->repeat().value(), 5);

    DebugEquality debug_equality; // only has effect in DEBUG build
    ECF_CHECKM(*synced.server == *synced.client, "expected client and server to be the same after sync");
}

namespace {

///
/// @brief Records the aspects notified for a node, as ecFlowUI does.
///
struct AspectRecorder : public AbstractObserver
{
    std::vector<ecf::Aspect::Type> aspects;

    void update_start(const Node*, const std::vector<ecf::Aspect::Type>&) override {}
    void update_start(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}
    void update(const Node*, const std::vector<ecf::Aspect::Type>& a) override {
        aspects.insert(aspects.end(), a.begin(), a.end());
    }
    void update(const Defs*, const std::vector<ecf::Aspect::Type>&) override {}

    [[nodiscard]] bool has(ecf::Aspect::Type a) const {
        return std::find(aspects.begin(), aspects.end(), a) != aspects.end();
    }
};

} // namespace

///
/// @brief Verifies that syncing a range change reports attribute replacement and a repeat change, while syncing a value
///        change reports the repeat index without reporting attribute replacement.
///
ECF_TEST_CASE(clients_are_notified_of_the_changed_aspects) {
    auto make_defs = []() {
        auto defs    = Defs::create();
        family_ptr f = defs->add_suite("s")->add_family("f");
        f->addRepeat(RepeatInteger("N", 0, 10, 1));
        f->add_task("t")->addRepeat(RepeatInteger("N", 0, 10, 1));
        defs->beginAll();
        return defs;
    };

    defs_ptr server = make_defs();
    defs_ptr client = make_defs();
    server->server_state().set_state(SState::HALTED);
    client->server_state().set_state(SState::HALTED);

    AspectRecorder on_f, on_t;
    client->findAbsNode("/s/f")->attach(&on_f);
    client->findAbsNode("/s/f/t")->attach(&on_t);

    ServerReply reply;
    reply.set_client_defs(client);
    unsigned int state_change_no  = Ecf::state_change_no();
    unsigned int modify_change_no = Ecf::modify_change_no();

    TestHelper::invokeRequest(server.get(), change_repeat("/s/f", "--end 20"));      // a range
    TestHelper::invokeRequest(server.get(), change_repeat("/s/f/t", "--current 5")); // a value

    MockServer mock_server(server);
    SSyncCmd cmd(0, state_change_no, modify_change_no, &mock_server);
    cmd.do_sync(reply);

    // a range: all the attributes of the node are replaced, the Repeat included
    ECF_CHECK(on_f.has(ecf::Aspect::ADD_REMOVE_ATTR));
    ECF_CHECK(on_f.has(ecf::Aspect::REPEAT));
    // a value: the index of the Repeat only
    ECF_CHECK(on_t.has(ecf::Aspect::REPEAT_INDEX));
    ECF_CHECK(!on_t.has(ecf::Aspect::ADD_REMOVE_ATTR));

    client->findAbsNode("/s/f")->detach(&on_f);
    client->findAbsNode("/s/f/t")->detach(&on_t);
    ECF_CHECK_EQUAL(client->findAbsNode("/s/f")->repeat().end(), 20);
    ECF_CHECK_EQUAL(client->findAbsNode("/s/f/t")->repeat().value(), 5);
}

///
/// @brief Verifies that a repeat range change and a subsequent value change reach the client together in one
///        incremental sync.
///
ECF_TEST_CASE(range_then_value_between_two_syncs) {
    auto make_defs = []() {
        auto defs = Defs::create();
        defs->add_suite("s")->add_task("t")->addRepeat(RepeatInteger("N", 0, 10, 1));
        defs->beginAll();
        return defs;
    };
    auto synced = sync_after(make_defs, [](Defs& defs) {
        TestHelper::invokeRequest(&defs, change_repeat("/s/t", "--end 20 --step 2"));
        TestHelper::invokeRequest(&defs, change_repeat("/s/t", "14"));
    });
    ECF_CHECK(!synced.full_sync);
    const auto& rep = synced.client->findAbsNode("/s/t")->repeat();
    ECF_CHECK_EQUAL(rep.end(), 20);
    ECF_CHECK_EQUAL(rep.step(), 2);
    ECF_CHECK_EQUAL(rep.value(), 14);
    ECF_CHECK(*synced.server == *synced.client);
}

///
/// @brief Verifies that changing the step of a family repeat keeps an active task running, and that the family moves to
///        its next date when the task completes.
///
ECF_TEST_CASE(family_repeat_changed_while_a_child_runs) {
    Defs defs;
    family_ptr f = defs.add_suite("s")->add_family("f");
    f->addRepeat(RepeatDate("YMD", 20260101, 20260131, 1));
    task_ptr t = f->add_task("t");
    defs.beginAll();
    defs.server_state().set_state(SState::HALTED); // no job submission, so that the states only change as forced

    TestHelper::invokeRequest(&defs, change_repeat(f->absNodePath(), "20260105"));
    t->set_state(NState::ACTIVE);

    // the value 5 lies off the new grid: moved towards the begin, while the child keeps running
    TestHelper::invokeRequest(&defs, change_repeat(f->absNodePath(), "--step 7"));
    ECF_CHECK_EQUAL(f->repeat().value(), 20260101);
    ECF_CHECK_EQUAL(t->state(), NState::ACTIVE);

    // the completion of the child completes the family, which moves to its next value and runs again
    TestHelper::invokeRequest(&defs, Cmd_ptr(new ForceCmd(t->absNodePath(), "complete", false, false)));
    ECF_CHECK_EQUAL(f->repeat().value(), 20260108);
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
}

///
/// @brief Verifies that requeue advances the hybrid calendar by the new day repeat step and adjusts a previously set
///        clock date by the new step minus the old step.
///
ECF_TEST_CASE(repeat_day_step_moves_the_hybrid_clock_on_requeue) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    ClockAttr clock(true); // hybrid
    clock.date(1, 1, 2026);
    s->addClock(clock);
    s->addRepeat(RepeatDay(1));
    s->add_task("t");
    defs.beginAll();
    defs.server_state().set_state(SState::HALTED);
    ECF_REQUIRE_EQUAL(s->calendar().day_of_month(), 1);

    // the suite date moves by the new step on each requeue
    TestHelper::invokeRequest(&defs, change_repeat(s->absNodePath(), "--step 3"));
    TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(s->absNodePath())));
    ECF_CHECK_EQUAL(s->calendar().day_of_month(), 4);

    // a clock date set before a change of the step is offset by the old step (subtracted when the date is set)
    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_DATE, "10.1.2026", "")));
    TestHelper::invokeRequest(&defs, change_repeat(s->absNodePath(), "--step 1"));
    TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(s->absNodePath())));
    ECF_CHECK_EQUAL(s->calendar().day_of_month(), 8); // 10 - 3 (old step) + 1 (new step)
}

///
/// @brief Verifies that the changed end, step and value of a repeat are kept when its family is archived and restored.
///
ECF_TEST_CASE(changed_repeat_survives_archive_and_restore) {
    Defs defs;
    std::string ecf_home = ecf::File::test_data("libs/base/test", "libs/base");
    defs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr s  = defs.add_suite(Pid::unique_name("test_changed_repeat_survives_archive_and_restore"));
    family_ptr f = s->add_family("f");
    task_ptr t   = f->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));
    TestHelper::invokeRequest(&defs, change_repeat(t->absNodePath(), "--end 20 --step 2 --current 4"));
    const auto task_path = t->absNodePath();

    TestHelper::invokeRequest(&defs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, f->absNodePath())));
    ECF_REQUIRE(f->children().empty());
    TestHelper::invokeRequest(&defs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, f->absNodePath())));

    auto restored = defs.findAbsNode(task_path);
    ECF_REQUIRE(restored);
    ECF_CHECK_EQUAL(restored->repeat().end(), 20);
    ECF_CHECK_EQUAL(restored->repeat().step(), 2);
    ECF_CHECK_EQUAL(restored->repeat().value(), 4);
}

ECF_TEST_SUITE_END() // options

ECF_TEST_SUITE_END() // T_AlterCmdRepeat

ECF_TEST_SUITE_END() // U_Base
