// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <boost/test/unit_test.hpp>

#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

class ExpectStateChange {
public:
    ExpectStateChange()
        : state_change_no_(Ecf::state_change_no()) {
        Ecf::set_server(true);
    }
    ~ExpectStateChange() {
        BOOST_CHECK_MESSAGE(state_change_no_ != Ecf::state_change_no(), "Expected state change");
        Ecf::set_server(false);
    }

private:
    unsigned int state_change_no_;
};

class ExpectModifyChange {
public:
    ExpectModifyChange()
        : modify_change_no_(Ecf::modify_change_no()) {
        Ecf::set_server(true);
    }
    ~ExpectModifyChange() {
        BOOST_CHECK_MESSAGE(modify_change_no_ != Ecf::modify_change_no(), "Expected Modify change");
        Ecf::set_server(false);
    }

private:
    unsigned int modify_change_no_;
};

class ExpectNoChange {
public:
    ExpectNoChange()
        : state_change_no_(Ecf::state_change_no()),
          modify_change_no_(Ecf::modify_change_no()) {
        Ecf::set_server(true);
    }
    ~ExpectNoChange() {
        BOOST_CHECK_MESSAGE(state_change_no_ == Ecf::state_change_no() && modify_change_no_ == Ecf::modify_change_no(),
                            "Expected no change");
        Ecf::set_server(false);
    }

private:
    unsigned int state_change_no_;
    unsigned int modify_change_no_;
};

BOOST_AUTO_TEST_SUITE(U_Node)

BOOST_AUTO_TEST_SUITE(T_Replace)

BOOST_AUTO_TEST_CASE(test_replace_direct_mirrors_without_force) {
    ECF_NAME_THIS_TEST();

    for (const auto state : {NState::ACTIVE, NState::SUBMITTED}) {
        for (const std::string path : {"/s", "/s/f", "/s/f/t"}) {
            Defs server;
            auto suite = server.add_suite("s");
            auto task  = suite->add_family("f")->add_task("t");
            auto alias = task->add_alias_only();
            task->addMirror(MirrorAttr{task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
            alias->addMirror(MirrorAttr{alias.get(), "m", "/remote/a", "host", "3141", "60", false, "", "", false});
            task->set_state(state);
            alias->set_state(state);

            auto incoming  = Defs::create();
            auto new_task  = incoming->add_suite("s")->add_family("f")->add_task("t");
            auto new_alias = new_task->add_alias_only();
            new_task->addMirror(
                MirrorAttr{new_task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
            new_alias->addMirror(
                MirrorAttr{new_alias.get(), "m", "/remote/a", "host", "3141", "60", false, "", "", false});

            std::string error;
            BOOST_REQUIRE_MESSAGE(server.replaceChild(path, incoming, false, false, error), path << ": " << error);
            auto replaced = server.findAbsNode(path);
            BOOST_REQUIRE(replaced);
            auto replacement_task  = server.findAbsNode("/s/f/t");
            auto replacement_alias = server.findAbsNode("/s/f/t/alias0");
            BOOST_REQUIRE(replacement_task);
            BOOST_REQUIRE(replacement_alias);
            BOOST_CHECK(replacement_task->isMirror());
            BOOST_CHECK(replacement_alias->isMirror());
            BOOST_CHECK_EQUAL(replacement_task->state(), NState::UNKNOWN);
            BOOST_CHECK_EQUAL(replacement_alias->state(), NState::QUEUED);
            BOOST_CHECK_NE(replacement_task.get(), task.get());
        }
    }
}

BOOST_AUTO_TEST_CASE(test_replace_rejects_alias_path) {
    ECF_NAME_THIS_TEST();

    for (bool create_nodes_as_needed : {false, true}) {
        for (bool force : {false, true}) {
            Defs server;
            auto task  = server.add_suite("s")->add_family("f")->add_task("t");
            auto alias = task->add_alias_only();

            auto incoming  = Defs::create();
            auto new_alias = incoming->add_suite("s")->add_family("f")->add_task("t")->add_alias_only();

            std::string error;
            BOOST_CHECK(!server.replaceChild("/s/f/t/alias0", incoming, create_nodes_as_needed, force, error));
            BOOST_CHECK_MESSAGE(error.find("is an alias") != std::string::npos, error);

            // Nothing is changed: the alias is kept on the server, and the incoming alias stays on the client
            BOOST_CHECK_EQUAL(server.findAbsNode("/s/f/t/alias0").get(), alias.get());
            BOOST_CHECK_EQUAL(incoming->findAbsNode("/s/f/t/alias0").get(), new_alias.get());
        }
    }
}

BOOST_AUTO_TEST_CASE(test_replace_rejects_alias_path_on_the_server_only) {
    ECF_NAME_THIS_TEST();

    for (bool create_nodes_as_needed : {false, true}) {
        for (bool force : {false, true}) {
            Defs server;
            auto task  = server.add_suite("s")->add_family("f")->add_task("t");
            auto alias = task->add_alias_only();

            // On the client, the same path is a task, under a family of the name of the server task
            auto incoming = Defs::create();
            auto new_task = incoming->add_suite("s")->add_family("f")->add_family("t")->add_task("alias0");

            std::string error;
            BOOST_CHECK(!server.replaceChild("/s/f/t/alias0", incoming, create_nodes_as_needed, force, error));
            BOOST_CHECK_MESSAGE(error.find("is an alias") != std::string::npos, error);

            BOOST_CHECK_EQUAL(server.findAbsNode("/s/f/t/alias0").get(), alias.get());
            BOOST_CHECK_EQUAL(incoming->findAbsNode("/s/f/t/alias0").get(), new_task.get());
        }
    }
}

BOOST_AUTO_TEST_CASE(test_replace_rejects_alias_path_on_the_client_only) {
    ECF_NAME_THIS_TEST();

    for (bool create_nodes_as_needed : {false, true}) {
        for (bool force : {false, true}) {
            // On the server, the path is a task, under a family of the name of the client task
            Defs server;
            auto task = server.add_suite("s")->add_family("f")->add_family("t")->add_task("alias0");

            auto incoming  = Defs::create();
            auto new_alias = incoming->add_suite("s")->add_family("f")->add_task("t")->add_alias_only();

            std::string error;
            BOOST_CHECK(!server.replaceChild("/s/f/t/alias0", incoming, create_nodes_as_needed, force, error));
            BOOST_CHECK_MESSAGE(error.find("is an alias") != std::string::npos, error);

            BOOST_CHECK_EQUAL(server.findAbsNode("/s/f/t/alias0").get(), task.get());
            BOOST_CHECK_EQUAL(incoming->findAbsNode("/s/f/t/alias0").get(), new_alias.get());
        }
    }
}

BOOST_AUTO_TEST_CASE(test_replace_rejects_creating_nodes_beneath_an_alias) {
    ECF_NAME_THIS_TEST();

    for (bool force : {false, true}) {
        Defs server;
        auto alias = server.add_suite("s")->add_task("t")->add_alias_only();

        // On the client, /s/t/alias0 is a family holding the node to add
        auto incoming = Defs::create();
        auto new_task = incoming->add_suite("s")->add_family("t")->add_family("alias0")->add_task("x");

        std::string error;
        BOOST_CHECK(!server.replaceChild("/s/t/alias0/x", incoming, true, force, error));
        BOOST_CHECK_MESSAGE(error.find("is an alias") != std::string::npos, error);

        BOOST_CHECK_EQUAL(server.findAbsNode("/s/t/alias0").get(), alias.get());
        BOOST_CHECK(!server.findAbsNode("/s/t/alias0/x"));
        BOOST_CHECK_EQUAL(incoming->findAbsNode("/s/t/alias0/x").get(), new_task.get());
    }
}

BOOST_AUTO_TEST_CASE(test_replace_protects_local_jobs_in_mixed_mirror_tree) {
    ECF_NAME_THIS_TEST();

    Defs server;
    auto suite  = server.add_suite("s");
    auto family = suite->add_family("f");
    auto remote = family->add_task("remote");
    remote->addMirror(MirrorAttr{remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    remote->set_state(NState::ACTIVE);
    auto other_remote = family->add_task("other_remote");
    other_remote->addMirror(
        MirrorAttr{other_remote.get(), "m", "/remote/other", "host", "3141", "60", false, "", "", false});
    other_remote->set_state(NState::SUBMITTED);
    auto local = family->add_task("local");
    auto alias = local->add_alias_only();
    local->set_state(NState::ACTIVE);
    alias->set_state(NState::SUBMITTED);

    auto incoming = Defs::create();
    incoming->add_suite("s")->add_family("f")->add_task("replacement");
    std::string error;
    BOOST_CHECK(!server.replaceChild("/s", incoming, false, false, error));
    BOOST_CHECK(error.find("2 tasks or aliases") != std::string::npos);
    BOOST_CHECK(server.findAbsNode("/s/f/local"));
}

BOOST_AUTO_TEST_CASE(test_replace_mirrored_container_protects_local_children) {
    ECF_NAME_THIS_TEST();

    for (bool mirror_suite : {false, true}) {
        Defs server;
        auto suite     = server.add_suite("s");
        auto family    = suite->add_family("f");
        Node* mirrored = mirror_suite ? static_cast<Node*>(suite.get()) : static_cast<Node*>(family.get());
        mirrored->addMirror(MirrorAttr{mirrored, "m", "/remote/f", "host", "3141", "60", false, "", "", false});
        auto local = family->add_task("local");
        auto alias = local->add_alias_only();
        local->set_state(NState::ACTIVE);
        alias->set_state(NState::SUBMITTED);

        auto incoming = Defs::create();
        incoming->add_suite("s")->add_family("f")->add_task("replacement");
        std::string error;
        const auto path = mirror_suite ? "/s" : "/s/f";
        BOOST_CHECK(!server.replaceChild(path, incoming, false, false, error));
        BOOST_CHECK(error.find("2 tasks or aliases") != std::string::npos);
        BOOST_CHECK(server.findAbsNode("/s/f/local"));
    }
}

BOOST_AUTO_TEST_CASE(test_replace_active_local_alias_requires_force) {
    ECF_NAME_THIS_TEST();

    Defs server;
    auto alias = server.add_suite("s")->add_task("t")->add_alias_only();
    alias->set_state(NState::ACTIVE);
    auto incoming = Defs::create();
    incoming->add_suite("s")->add_task("t")->add_alias_only();
    std::string error;
    BOOST_CHECK(!server.replaceChild("/s/t", incoming, false, false, error));
    BOOST_CHECK(error.find("1 tasks or aliases") != std::string::npos);
    BOOST_CHECK(server.findAbsNode("/s/t/alias0"));
}

BOOST_AUTO_TEST_CASE(test_replace_mirror_with_unmirrored_definition) {
    ECF_NAME_THIS_TEST();

    Defs server;
    auto old = server.add_suite("s")->add_task("t");
    old->addMirror(MirrorAttr{old.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    old->set_state(NState::ACTIVE);
    auto incoming = Defs::create();
    incoming->add_suite("s")->add_task("t");
    std::string error;
    BOOST_REQUIRE_MESSAGE(server.replaceChild("/s/t", incoming, false, false, error), error);
    auto replacement = server.findAbsNode("/s/t");
    BOOST_REQUIRE(replacement);
    BOOST_CHECK(!replacement->isMirror());
    BOOST_CHECK_EQUAL(replacement->state(), NState::UNKNOWN);
    BOOST_CHECK_NE(replacement.get(), old.get());
}

BOOST_AUTO_TEST_CASE(test_replace_mirror_in_begun_suite) {
    ECF_NAME_THIS_TEST();

    Defs server;
    auto suite = server.add_suite("s");
    auto old   = suite->add_task("t");
    server.beginAll();
    old->addMirror(MirrorAttr{old.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    old->set_state(NState::ACTIVE);
    auto incoming = Defs::create();
    incoming->add_suite("s")->add_task("t");
    std::string error;
    BOOST_REQUIRE_MESSAGE(server.replaceChild("/s/t", incoming, false, false, error), error);
    auto replacement = server.findAbsNode("/s/t");
    BOOST_REQUIRE(replacement);
    BOOST_CHECK(suite->begun());
    BOOST_CHECK(!replacement->isMirror());
    BOOST_CHECK_EQUAL(replacement->state(), NState::QUEUED);
    BOOST_CHECK_EQUAL(replacement->isSubmittable()->try_no(), 0);
}

BOOST_AUTO_TEST_CASE(test_replace_add_task) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t2");
        clientDef->addSuite(suite);
    }

    // add Child t2 to the server defs
    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
        serverDefs.addSuite(suite);
    }

    Defs expectedDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t2"); // notice we preserve client position, and not server position
        fam->add_task("t1");
        expectedDefs.addSuite(suite);
    }

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild(
            "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_add_suite) {
    ECF_NAME_THIS_TEST();

    // In this test the server defs is *EMPTY* hence we should copy/move over the whole suite
    // provided the a/ Path to node exists in the client def, b/ create nodes as needed is TRUE
    Defs expectedDefs;
    {
        suite_ptr suite = expectedDefs.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
        fam->add_task("t2");
    }

    {
        // The whole suite should get *MOVED* from clientDef to the *EMPTY* server def. i.e add
        defs_ptr clientDef = Defs::create();
        {
            suite_ptr suite = clientDef->add_suite("suite1");
            family_ptr fam  = suite->add_family("family");
            fam->add_task("t1");
            fam->add_task("t2");
        }

        ExpectModifyChange expect_state_change;
        Defs serverDefs; // Server defs is empty

        std::string errorMsg;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild(
                "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }

    {
        // The whole suite should get *MOVED* from clientDef to the *EMPTY* server def. i.e add
        defs_ptr clientDef = Defs::create();
        {
            suite_ptr suite = clientDef->add_suite("suite1");
            family_ptr fam  = suite->add_family("family");
            fam->add_task("t1");
            fam->add_task("t2");
        }

        ExpectModifyChange expect_state_change;
        Defs serverDefs; // Server defs is empty

        std::string errorMsg;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild(
                "/suite1/family", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }

    {
        // The whole suite should get *MOVED* from clientDef to the *EMPTY* server def. i.e add
        defs_ptr clientDef = Defs::create();
        {
            suite_ptr suite = clientDef->add_suite("suite1");
            family_ptr fam  = suite->add_family("family");
            fam->add_task("t1");
            fam->add_task("t2");
        }

        ExpectModifyChange expect_state_change;
        Defs serverDefs; // Server defs is empty

        std::string errorMsg;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

BOOST_AUTO_TEST_CASE(test_replace_child) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        clientDef->addSuite(suite);
    }
    Defs comparisonDef;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        comparisonDef.addSuite(suite);
    }
    BOOST_CHECK_MESSAGE(comparisonDef == *clientDef, "client and comparisonDef should be the same");

    ExpectModifyChange expect_state_change;
    std::string errorMsg;
    Defs serverDefs;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_CHECK_MESSAGE(comparisonDef == serverDefs, "comparisonDef and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_add_preserves_states) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
        fam->add_task("t2");
        fam->add_task("t3");
        fam->add_task("t4");
    }

    // add Child t4 to the server defs, the states on t1->t3 should be preserved
    // The abort should be progagated up the node tree
    family_ptr fam;
    suite_ptr suite;
    Defs serverDefs;
    {
        suite       = serverDefs.add_suite("suite1");
        fam         = suite->add_family("family");
        task_ptr t1 = fam->add_task("t1");
        task_ptr t2 = fam->add_task("t2");
        task_ptr t3 = fam->add_task("t3");
        serverDefs.beginAll();
        t1->set_state(NState::COMPLETE);
        t2->set_state(NState::ABORTED);
        t3->set_state(NState::ACTIVE);
    }

    // cout << serverDefs;
    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild(
            "/suite1/family/t4", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);

    /// The Nodes t1,t2,t3 may have been replaced hence we must get Nodes again
    node_ptr st1 = serverDefs.findAbsNode("/suite1/family/t1");
    node_ptr st2 = serverDefs.findAbsNode("/suite1/family/t2");
    node_ptr st3 = serverDefs.findAbsNode("/suite1/family/t3");
    node_ptr st4 = serverDefs.findAbsNode("/suite1/family/t4");
    BOOST_REQUIRE_MESSAGE(st1, "Expected to find task t1");
    BOOST_REQUIRE_MESSAGE(st2, "Expected to find task t2");
    BOOST_REQUIRE_MESSAGE(st3, "Expected to find task t3");
    BOOST_REQUIRE_MESSAGE(st4, "Expected to find task t4");
    BOOST_REQUIRE_MESSAGE(st1->state() == NState::COMPLETE, " state on task t1 not preserved after replace");
    BOOST_REQUIRE_MESSAGE(st2->state() == NState::ABORTED, " state on task t2 not preserved after replace");
    BOOST_REQUIRE_MESSAGE(st3->state() == NState::ACTIVE, " state on task t3 not preserved after replace");
    BOOST_REQUIRE_MESSAGE(st4->state() == NState::QUEUED, " state on task t4 to be queued");
    BOOST_REQUIRE_MESSAGE(fam->state() == NState::ABORTED, "Aborted should have propagated to family");
    BOOST_REQUIRE_MESSAGE(suite->state() == NState::ABORTED, "Aborted should have propagated to suite");
    BOOST_REQUIRE_MESSAGE(serverDefs.state() == NState::ABORTED, "Aborted should have propagated to Defs");
}

BOOST_AUTO_TEST_CASE(test_replace_preserves_suspend) {
    ECF_NAME_THIS_TEST(); // ECFLOW-1520

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
        fam->add_task("t2");
        fam->add_task("t3");
        fam->add_task("t4");
    }

    Defs comparisonDef;
    {
        suite_ptr suite = comparisonDef.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        task_ptr t1     = fam->add_task("t1");
        task_ptr t2     = fam->add_task("t2");
        task_ptr t3     = fam->add_task("t3");
        task_ptr t4     = fam->add_task("t4");
        BOOST_CHECK_MESSAGE(comparisonDef == *clientDef, "client and comparisonDef should be the same");
        comparisonDef.beginAll();

        fam->suspend();
        t1->suspend();
        t2->suspend();
        t3->suspend();
        t4->suspend();
    }

    defs_ptr serverDefs = Defs::create();
    {
        suite_ptr suite = serverDefs->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        task_ptr t1     = fam->add_task("t1");
        task_ptr t2     = fam->add_task("t2");
        task_ptr t3     = fam->add_task("t3");
        task_ptr t4     = fam->add_task("t4");
        serverDefs->beginAll();
        fam->suspend();
        t1->suspend();
        t2->suspend();
        t3->suspend();
        t4->suspend();
    }

    //   PrintStyle style(PrintStyle::MIGRATE);
    //   cout << serverDefs;

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs->replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_REQUIRE_MESSAGE(serverDefs->findSuite("suite1"), "Can't find suite1");
    BOOST_REQUIRE_MESSAGE(serverDefs->findSuite("suite1")->begun(), "Expected replaced suite to preserve begun status");
    DebugEquality debug_equality; // only has affect in DEBUG build
    BOOST_CHECK_MESSAGE(comparisonDef == *serverDefs, "comparisonDef and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_preserves_suspend2) {
    ECF_NAME_THIS_TEST(); // ECFLOW-1520

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr f1   = suite->add_family("f1");
        family_ptr fam  = f1->add_family("fam");
        fam->add_task("t1");
    }

    Defs comparisonDef;
    {
        suite_ptr suite = comparisonDef.add_suite("suite1");
        family_ptr f1   = suite->add_family("f1");
        family_ptr fam  = f1->add_family("fam");
        task_ptr t1     = fam->add_task("t1");

        BOOST_CHECK_MESSAGE(comparisonDef == *clientDef, "client and comparisonDef should be the same");
        comparisonDef.beginAll();

        f1->suspend();
        fam->suspend();
    }

    defs_ptr serverDefs = Defs::create();
    {
        suite_ptr suite = serverDefs->add_suite("suite1");
        family_ptr f1   = suite->add_family("f1");
        family_ptr fam  = f1->add_family("fam");
        serverDefs->beginAll();
        f1->suspend();
        fam->suspend();
    }

    //   PrintStyle style(PrintStyle::MIGRATE);
    //   cout << serverDefs;

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs->replaceChild(
            "/suite1/f1/fam/t1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_REQUIRE_MESSAGE(serverDefs->findSuite("suite1"), "Can't find suite1");
    BOOST_REQUIRE_MESSAGE(serverDefs->findSuite("suite1")->begun(), "Expected replaced suite to preserve begun status");
    DebugEquality debug_equality; // only has affect in DEBUG build
    BOOST_CHECK_MESSAGE(comparisonDef == *serverDefs, "comparisonDef and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_preserves_sibling_states) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t4");
        clientDef->addSuite(suite);
    }

    // add Child t4 to the server defs, the states on t1->t4 should be preserved
    task_ptr t1, t2, t3;
    Defs serverDefs;
    {
        suite_ptr suite = serverDefs.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        t1              = fam->add_task("t1");
        t1->set_state(NState::COMPLETE);
        t2 = fam->add_task("t2");
        t2->set_state(NState::ABORTED);
        t3 = fam->add_task("t3");
        t3->set_state(NState::ACTIVE);
        fam->add_task("t4");
    }

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild(
            "/suite1/family/t4", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_REQUIRE_MESSAGE(t1->state() == NState::COMPLETE, " state on task t1 not preserved after replace");
    BOOST_REQUIRE_MESSAGE(t2->state() == NState::ABORTED, " state on task t2 not preserved after replace");
    BOOST_REQUIRE_MESSAGE(t3->state() == NState::ACTIVE, " state on task t3 not preserved after replace");
}

BOOST_AUTO_TEST_CASE(test_replace_preserves_begun_status) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->addTask(Task::create("t1"));
    }
    Defs comparisonDef;
    {
        suite_ptr suite = comparisonDef.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->addTask(Task::create("t1"));
    }
    BOOST_CHECK_MESSAGE(comparisonDef == *clientDef, "client and comparisonDef should be the same");
    comparisonDef.beginAll();

    defs_ptr serverDefs = Defs::create();
    {
        suite_ptr suite = serverDefs->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->addTask(Task::create("t1"));
    }
    serverDefs->beginAll();

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs->replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_REQUIRE_MESSAGE(serverDefs->findSuite("suite1"), "Can't find suite1");
    BOOST_REQUIRE_MESSAGE(serverDefs->findSuite("suite1")->begun(), "Expected replaced suite to preserve begun status");
    DebugEquality debug_equality; // only has affect in DEBUG build
    BOOST_CHECK_MESSAGE(comparisonDef == *serverDefs, "comparisonDef and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_preserves_begun_where_client_not_begun) {
    ECF_NAME_THIS_TEST(); // ECFLOW-1612

    // In this test we will end up calling begin on the time attribute.
    // However we had called begin on the client defs side, where the calendar/suite had not been begun
    // Thus causing an assert failure. The fix is to call begin on the server side, after the replace.

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        task_ptr t2     = fam->add_task("t2");
        t2->addTime(ecf::TimeAttr(ecf::TimeSlot(0, 0), ecf::TimeSlot(10, 1), ecf::TimeSlot(0, 1), false));
        clientDef->addSuite(suite);
    }

    // add Child t2 to the server defs
    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
        serverDefs.addSuite(suite);
        serverDefs.beginAll();
    }

    Defs expectedDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = suite->add_family("family");
        task_ptr t2     = fam->add_task("t2"); // notice we preserve client position, and not server position
        t2->addTime(ecf::TimeAttr(ecf::TimeSlot(0, 0), ecf::TimeSlot(10, 1), ecf::TimeSlot(0, 1), false));
        fam->add_task("t1");
        expectedDefs.addSuite(suite);
        expectedDefs.beginAll();
    }

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild(
            "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_add_node) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        suite->addTask(Task::create("t2"));
        clientDef->addSuite(suite);
    }
    Defs comparisonDef;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        suite->addTask(Task::create("t2"));
        comparisonDef.addSuite(suite);
    }
    BOOST_CHECK_MESSAGE(comparisonDef == *clientDef, "client and comparisonDef should be the same");

    // Here /suite1/t2 does not exist in the server. Moved from client defs to server
    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        serverDefs.addSuite(suite);
    }

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild("/suite1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_CHECK_MESSAGE(comparisonDef == serverDefs, "comparisonDef and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_add_hierarchy) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fa   = Family::create("fa");
        family_ptr fb   = Family::create("fb");
        family_ptr fc   = Family::create("fc");
        family_ptr fd   = Family::create("fd");
        fa->addFamily(fb);
        fb->addFamily(fc);
        fc->addFamily(fd);
        fd->addTask(Task::create("t1"));
        suite->addFamily(fa);
        clientDef->addSuite(suite);
    }
    Defs comparisonDef;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fa   = Family::create("fa");
        family_ptr fb   = Family::create("fb");
        family_ptr fc   = Family::create("fc");
        family_ptr fd   = Family::create("fd");
        fa->addFamily(fb);
        fb->addFamily(fc);
        fc->addFamily(fd);
        fd->addTask(Task::create("t1"));
        suite->addFamily(fa);
        comparisonDef.addSuite(suite);
    }
    BOOST_CHECK_MESSAGE(comparisonDef == *clientDef, "client and comparisonDef should be the same");

    // Here /suite1/fa/fb/fc/fd/t1 does not exist in the server.  These should be created.
    // by adding family "fa" as a child of suite1
    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        serverDefs.addSuite(suite);
    }

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        serverDefs.replaceChild(
            "/suite1/fa/fb/fc/fd/t1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    BOOST_CHECK_MESSAGE(comparisonDef == serverDefs, "comparisonDef and servers defs should be the same");
}

BOOST_AUTO_TEST_CASE(test_replace_order_preserved_for_suite) {
    ECF_NAME_THIS_TEST();

    // Test that when we replace a suite, its order is preserved,
    // See  ECFLOW-23 - When replacing a node the order is changed.

    defs_ptr clientDef = Defs::create();
    {
        clientDef->add_suite("s1");
        clientDef->add_suite("s2");
        clientDef->add_suite("s3");
    }

    // Replace suite s1 with another suite s1 check order is preserved
    Defs serverDefs;
    {
        serverDefs.add_suite("s1");
        serverDefs.add_suite("s2");
        serverDefs.add_suite("s3");
    }

    Defs expectedDefs;
    {
        expectedDefs.add_suite("s1");
        expectedDefs.add_suite("s2");
        expectedDefs.add_suite("s3");
    }

    std::string errorMsg;
    {
        ExpectModifyChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild("/s1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectModifyChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild("/s2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectModifyChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild("/s3", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

BOOST_AUTO_TEST_CASE(test_replace_order_preserved_for_family) {
    ECF_NAME_THIS_TEST();

    // Test that when we replace a family, its order is preserved,
    // See  ECFLOW-23 - When replacing a node the order is changed.

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        suite->add_family("f1");
        suite->add_family("f2");
        suite->add_family("f3");
    }

    // Replace family f1 with another family f1 check order is preserved
    Defs serverDefs;
    {
        suite_ptr suite = serverDefs.add_suite("suite1");
        suite->add_family("f1");
        suite->add_family("f2");
        suite->add_family("f3");
    }

    Defs expectedDefs;
    {
        suite_ptr suite = expectedDefs.add_suite("suite1");
        suite->add_family("f1");
        suite->add_family("f2");
        suite->add_family("f3");
    }

    std::string errorMsg;
    DebugEquality debug_equality; // only as affect in DEBUG build
    {
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(serverDefs.replaceChild(
                                  "/suite1/f1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                              errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(serverDefs.replaceChild(
                                  "/suite1/f2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                              errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(serverDefs.replaceChild(
                                  "/suite1/f3", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                              errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

BOOST_AUTO_TEST_CASE(test_replace_order_preserved_for_task) {
    ECF_NAME_THIS_TEST();

    // Test that when we replace a family, its order is preserved,
    // See  ECFLOW-23 - When replacing a node the order is changed.

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr f1   = suite->add_family("f1");
        f1->add_task("t1");
        f1->add_task("t2");
        f1->add_task("t3");
    }

    // Replace task t1 with another task t1, check order is preserved
    Defs serverDefs;
    {
        suite_ptr suite = serverDefs.add_suite("suite1");
        family_ptr f1   = suite->add_family("f1");
        f1->add_task("t1");
        f1->add_task("t2");
        f1->add_task("t3");
    }

    Defs expectedDefs;
    {
        suite_ptr suite = expectedDefs.add_suite("suite1");
        family_ptr f1   = suite->add_family("f1");
        f1->add_task("t1");
        f1->add_task("t2");
        f1->add_task("t3");
    }

    std::string errorMsg;
    DebugEquality debug_equality; // only as affect in DEBUG build
    {
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild(
                "/suite1/f1/t1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild(
                "/suite1/f1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild(
                "/suite1/f1/t3", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        BOOST_CHECK_MESSAGE(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

BOOST_AUTO_TEST_CASE(test_replace_child_errors) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        suite->addTask(Task::create("t2"));
        clientDef->addSuite(suite);
    }

    ExpectNoChange expect_no_change;
    Defs serverDefs;
    std::string errorMsg;
    BOOST_REQUIRE_MESSAGE(
        !serverDefs.replaceChild(
            "/suite1/i/dont/exist", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        "Expected failure");
}

BOOST_AUTO_TEST_CASE(test_replace_child_errors_2) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        suite->addTask(Task::create("t2"));
        clientDef->addSuite(suite);
    }
    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        serverDefs.addSuite(suite);
    }

    std::string errorMsg;
    {
        ExpectNoChange expect_no_change;
        // because createNodesAsNeeded is false, child adoption should fail since /suite1/t2
        // does not exist on the server
        BOOST_REQUIRE_MESSAGE(
            !serverDefs.replaceChild("/suite1/t2", clientDef, false /*create nodes as needed*/, false, errorMsg),
            "Expected failure");
    }
    {
        // With flag now set, we will create any missing nodes even if they dont exist in the server
        ExpectStateChange expect_state_change;
        errorMsg.clear();
        BOOST_REQUIRE_MESSAGE(serverDefs.replaceChild(
                                  "/suite1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                              "Expected success " << errorMsg);
    }
}

BOOST_AUTO_TEST_CASE(test_replace_child_errors_3) {
    ECF_NAME_THIS_TEST();

    // test force option

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        suite->addTask(Task::create("t2"));
        clientDef->addSuite(suite);
    }

    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        family_ptr fam  = Family::create("family");
        fam->addTask(Task::create("t1"));
        suite->addFamily(fam);
        task_ptr t2 = Task::create("t2");
        suite->addTask(t2);
        serverDefs.addSuite(suite);

        t2->set_state(NState::ACTIVE); // Must be done after parent has been setup
    }

    std::string errorMsg;
    {
        ExpectNoChange expect_no_change;
        BOOST_REQUIRE_MESSAGE(!serverDefs.replaceChild(
                                  "/suite1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                              "Expected failure since server task t2 is active, and force not used");
    }
    {
        errorMsg.clear();
        ExpectStateChange expect_state_change;
        BOOST_REQUIRE_MESSAGE(
            serverDefs.replaceChild("/suite1/t2", clientDef, true /*create nodes as needed*/, true /*force*/, errorMsg),
            errorMsg);
    }
}

BOOST_AUTO_TEST_CASE(test_replace_add_task_with_bad_trigger) {
    ECF_NAME_THIS_TEST();

    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        task_ptr task   = fam->add_task("t2");
        task->add_trigger("txx eq complete");
    }

    // add Child t2 to the server defs
    Defs serverDefs;
    {
        suite_ptr suite = serverDefs.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
    }

    // Expect to pass, since the replace part is ok.
    std::string errorMsg;
    node_ptr replaced_node;
    {
        ExpectStateChange expect_state_change;
        replaced_node = serverDefs.replaceChild(
            "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg);
        BOOST_REQUIRE_MESSAGE(replaced_node, "Expected replaced to succeed, even though triggers are dodgy");
    }

    // Although we have change the data model, Check if the trigger expressions are still valid. Should fail
    std::string warning_msg;
    BOOST_REQUIRE_MESSAGE(!replaced_node->suite()->check(errorMsg, warning_msg), "Expected failure " << errorMsg);
}

BOOST_AUTO_TEST_CASE(test_replace_add_suite_with_bad_triggers) {
    ECF_NAME_THIS_TEST();

    // The whole suite should get *MOVED* from clientDef to the *EMPTY* server def. i.e add
    defs_ptr clientDef = Defs::create();
    {
        suite_ptr suite = clientDef->add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
        fam->add_task("t2");
        task_ptr t3 = fam->add_task("t3");
        t3->add_trigger("txxxxx eq complete");
    }

    // Server defs is empty
    Defs serverDefs;

    // Expect to pass, since the replace part is ok.
    std::string errorMsg;
    node_ptr replaced_node;
    {
        ExpectModifyChange expect_state_change;
        replaced_node = serverDefs.replaceChild(
            "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg);
        BOOST_REQUIRE_MESSAGE(replaced_node, "Expected replaced to succeed, even though triggers are dodgy");
    }

    // Although we have changed the data model, Check if the trigger expressions are still valid. Should fail.
    std::string warning_msg;
    BOOST_REQUIRE_MESSAGE(!replaced_node->suite()->check(errorMsg, warning_msg), "Expected failure " << errorMsg);

    // reset, to avoid effecting downstream tests
    Ecf::set_state_change_no(0);
    Ecf::set_modify_change_no(0);
}

BOOST_AUTO_TEST_CASE(test_replace_task_ECFLOW_1135) {
    ECF_NAME_THIS_TEST();

    // The whole suite should get *MOVED* from clientDef to the *EMPTY* server def. i.e add
    defs_ptr clientDef = Defs::create();
    {
        clientDef->add_suite("o")
            ->add_family("main")
            ->add_family("00")
            ->add_family("an")
            ->add_family("4dvar")
            ->add_task("vardata");
    }

    // Server
    Defs serverDefs;
    { serverDefs.add_suite("o")->add_family("main")->add_family("00")->add_family("an")->add_task("4dvar"); }

    // Expect to fail *IF*  irrespective of 'create nodes as needed' flag, since path in the server is a *TASK*
    {
        std::string errorMsg;
        ExpectNoChange expect_no_change;
        node_ptr replaced_node = serverDefs.replaceChild(
            "/o/main/00/an/4dvar/vardata", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg);
        BOOST_REQUIRE_MESSAGE(!replaced_node, "Expected replace to fail");
        BOOST_REQUIRE_MESSAGE(!errorMsg.empty(), "Expected error message");
    }
    {
        std::string errorMsg;
        ExpectNoChange expect_no_change;
        node_ptr replaced_node = serverDefs.replaceChild(
            "/o/main/00/an/4dvar/vardata", clientDef, false /*create nodes as needed*/, false /*force*/, errorMsg);
        BOOST_REQUIRE_MESSAGE(!replaced_node, "Expected replace to fail");
        BOOST_REQUIRE_MESSAGE(!errorMsg.empty(), "Expected error message");
    }
}

BOOST_AUTO_TEST_CASE(test_trigger_references_during_replace) {
    ECF_NAME_THIS_TEST(); // ECFLOW-1319

    // This is used to check that the trigger references in AST, are invalidated after replace.

    Defs serverDefs;
    suite_ptr server_suite;
    {
        server_suite = serverDefs.add_suite("suite");
        server_suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/../includes"));
        server_suite->addVariable(Variable::new_variable("SLEEPTIME", "1"));
        server_suite->addVariable(Variable::new_variable("ECF_CLIENT_EXE_PATH", "a/made/up/path"));
        family_ptr fam = server_suite->add_family("family");
        fam->add_task("t1")->add_trigger("/suite1/family/suite1_task1 == complete");
        fam->add_task("t2")->add_trigger("/suite1/family/suite1_task2 == complete");
        fam->add_task("t3")->add_trigger("/suite1/family/suite1_task3 == complete");
    }
    task_ptr suite1_task1, suite1_task2, suite1_task3;
    {
        suite_ptr suite = serverDefs.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        suite1_task1    = fam->add_task("suite1_task1");
        suite1_task2    = fam->add_task("suite1_task2");
        suite1_task3    = fam->add_task("suite1_task3");
    }

    // Override ECF_HOME. ECF_HOME is need to locate to the .ecf files
    std::string ecf_home = File::test_data("libs/node/test/data/SMSHOME", "libs/node");
    serverDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the ecf files
    serverDefs.beginAll();

    suite1_task1->set_state(NState::COMPLETE);
    suite1_task2->set_state(NState::COMPLETE);
    suite1_task3->set_state(NState::COMPLETE);

    // We need JOB generation to *FORCE* the creation of the trigger AST, and hence references
    {
        JobsParam jobsParam(true /*create jobs*/); // spawn_jobs = false
        Jobs jobs(&serverDefs);
        jobs.generate(jobsParam);
        BOOST_REQUIRE_MESSAGE(jobsParam.submitted().size() == 3,
                              "expected 3 jobs but found " << jobsParam.submitted().size() << "\n"
                                                           << jobsParam.errorMsg());
    }

    {
        // Now replace the suite1/family thereby, invalidating the trigger reference on suite/family/t1,t2,t3
        defs_ptr clientDef = Defs::create();
        suite_ptr suite    = clientDef->add_suite("suite1");
        family_ptr fam     = suite->add_family("family");
        fam->add_task("suite1_task1");
        fam->add_task("suite1_task2");
        fam->add_task("suite1_task3");
        fam->add_task("dummy");

        std::string errorMsg;
        serverDefs.replaceChild(
            "/suite1/family", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg);
        BOOST_REQUIRE_MESSAGE(errorMsg.empty(), "Expected no message " << errorMsg);
    }
    {
        auto all_server_nodes = ecf::get_all_nodes(serverDefs);

        // Now check the Trigger reference. The old reference to nodes in the trigger expressions should have been
        // removed
        auto tasks = ecf::get_all_tasks(*server_suite);
        BOOST_REQUIRE_MESSAGE(tasks.size() == 3, "Expected 3 tasks but found, " << tasks.size());
        for (auto& task : tasks) {

            auto referenced_nodes = ecf::get_all_ast_nodes(*task);
            BOOST_REQUIRE_MESSAGE(referenced_nodes.size() == 1, " expected 1 referenced node");

            // The reference nodes must exist in the server. Otherwise replace has still kept references to old nodes in
            // the triggers
            bool found_reference = false;
            for (auto& all_server_node : all_server_nodes) {
                if (all_server_node == (*referenced_nodes.begin())) {
                    found_reference = true;
                    break;
                }
            }
            BOOST_CHECK_MESSAGE(found_reference,
                                "Could not find trigger reference " << (*referenced_nodes.begin())->absNodePath()
                                                                    << " in the server");
        }
    }

    // reset, to avoid effecting downstream tests
    Ecf::set_state_change_no(0);
    Ecf::set_modify_change_no(0);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
