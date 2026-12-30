// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "MirrorTestHelper.hpp"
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
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

class ExpectStateChange {
public:
    ExpectStateChange()
        : state_change_no_(Ecf::state_change_no()) {
        Ecf::set_server(true);
    }
    ~ExpectStateChange() {
        ECF_CHECKM(state_change_no_ != Ecf::state_change_no(), "Expected state change");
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
        ECF_CHECKM(modify_change_no_ != Ecf::modify_change_no(), "Expected Modify change");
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
        ECF_CHECKM(state_change_no_ == Ecf::state_change_no() && modify_change_no_ == Ecf::modify_change_no(),
                   "Expected no change");
        Ecf::set_server(false);
    }

private:
    unsigned int state_change_no_;
    unsigned int modify_change_no_;
};

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Replace)

///
/// @brief Verifies that mirrored tasks and aliases, active or submitted, are replaced without force, whether the path
///        names the suite, the family or the task.
///
ECF_TEST_CASE(test_replace_direct_mirrors_without_force) {
    for (const auto state : {NState::ACTIVE, NState::SUBMITTED}) {
        for (const std::string path : {"/s", "/s/f", "/s/f/t"}) {
            Defs server;
            auto suite = server.add_suite("s");
            auto task  = suite->add_family("f")->add_task("t");
            auto alias = task->add_alias_only();
            task->addMirror(ecf::test::make_test_mirror(task.get()));
            alias->addMirror(ecf::test::make_test_mirror(alias.get(), "/remote/a"));
            task->set_state(state);
            alias->set_state(state);

            auto incoming  = Defs::create();
            auto new_task  = incoming->add_suite("s")->add_family("f")->add_task("t");
            auto new_alias = new_task->add_alias_only();
            new_task->addMirror(ecf::test::make_test_mirror(new_task.get()));
            new_alias->addMirror(ecf::test::make_test_mirror(new_alias.get(), "/remote/a"));

            std::string error;
            ECF_REQUIREM(server.replaceChild(path, incoming, false, false, error), {path, ": ", error});
            auto replaced = server.findAbsNode(path);
            ECF_REQUIRE(replaced);
            auto replacement_task  = server.findAbsNode("/s/f/t");
            auto replacement_alias = server.findAbsNode("/s/f/t/alias0");
            ECF_REQUIRE(replacement_task);
            ECF_REQUIRE(replacement_alias);
            ECF_CHECK(replacement_task->isMirror());
            ECF_CHECK(replacement_alias->isMirror());
            ECF_CHECK_EQUAL(replacement_task->state(), NState::UNKNOWN);
            ECF_CHECK_EQUAL(replacement_alias->state(), NState::QUEUED);
            ECF_CHECK_NE(replacement_task.get(), task.get());
        }
    }
}

///
/// @brief Verifies that replacing the path of an alias is refused whatever the options, and leaves both the server and
///        the client definitions unchanged.
///
ECF_TEST_CASE(test_replace_rejects_alias_path) {
    for (bool create_nodes_as_needed : {false, true}) {
        for (bool force : {false, true}) {
            Defs server;
            auto task  = server.add_suite("s")->add_family("f")->add_task("t");
            auto alias = task->add_alias_only();

            auto incoming  = Defs::create();
            auto new_alias = incoming->add_suite("s")->add_family("f")->add_task("t")->add_alias_only();

            std::string error;
            ECF_CHECK(!server.replaceChild("/s/f/t/alias0", incoming, create_nodes_as_needed, force, error));
            ECF_CHECKM(error.find("is an alias") != std::string::npos, error);

            // Nothing is changed: the alias is kept on the server, and the incoming alias stays on the client
            ECF_CHECK_EQUAL(server.findAbsNode("/s/f/t/alias0").get(), alias.get());
            ECF_CHECK_EQUAL(incoming->findAbsNode("/s/f/t/alias0").get(), new_alias.get());
        }
    }
}

///
/// @brief Verifies that a replace is refused when its path is an alias on the server but a task on the client, whatever
///        the options.
///
ECF_TEST_CASE(test_replace_rejects_alias_path_on_the_server_only) {
    for (bool create_nodes_as_needed : {false, true}) {
        for (bool force : {false, true}) {
            Defs server;
            auto task  = server.add_suite("s")->add_family("f")->add_task("t");
            auto alias = task->add_alias_only();

            // On the client, the same path is a task, under a family of the name of the server task
            auto incoming = Defs::create();
            auto new_task = incoming->add_suite("s")->add_family("f")->add_family("t")->add_task("alias0");

            std::string error;
            ECF_CHECK(!server.replaceChild("/s/f/t/alias0", incoming, create_nodes_as_needed, force, error));
            ECF_CHECKM(error.find("is an alias") != std::string::npos, error);

            ECF_CHECK_EQUAL(server.findAbsNode("/s/f/t/alias0").get(), alias.get());
            ECF_CHECK_EQUAL(incoming->findAbsNode("/s/f/t/alias0").get(), new_task.get());
        }
    }
}

///
/// @brief Verifies that a replace is refused when its path is an alias on the client but a task on the server, whatever
///        the options.
///
ECF_TEST_CASE(test_replace_rejects_alias_path_on_the_client_only) {
    for (bool create_nodes_as_needed : {false, true}) {
        for (bool force : {false, true}) {
            // On the server, the path is a task, under a family of the name of the client task
            Defs server;
            auto task = server.add_suite("s")->add_family("f")->add_family("t")->add_task("alias0");

            auto incoming  = Defs::create();
            auto new_alias = incoming->add_suite("s")->add_family("f")->add_task("t")->add_alias_only();

            std::string error;
            ECF_CHECK(!server.replaceChild("/s/f/t/alias0", incoming, create_nodes_as_needed, force, error));
            ECF_CHECKM(error.find("is an alias") != std::string::npos, error);

            ECF_CHECK_EQUAL(server.findAbsNode("/s/f/t/alias0").get(), task.get());
            ECF_CHECK_EQUAL(incoming->findAbsNode("/s/f/t/alias0").get(), new_alias.get());
        }
    }
}

///
/// @brief Verifies that a replace that would create a node beneath an alias of the server is refused, with or without
///        force.
///
ECF_TEST_CASE(test_replace_rejects_creating_nodes_beneath_an_alias) {
    for (bool force : {false, true}) {
        Defs server;
        auto alias = server.add_suite("s")->add_task("t")->add_alias_only();

        // On the client, /s/t/alias0 is a family holding the node to add
        auto incoming = Defs::create();
        auto new_task = incoming->add_suite("s")->add_family("t")->add_family("alias0")->add_task("x");

        std::string error;
        ECF_CHECK(!server.replaceChild("/s/t/alias0/x", incoming, true, force, error));
        ECF_CHECKM(error.find("is an alias") != std::string::npos, error);

        ECF_CHECK_EQUAL(server.findAbsNode("/s/t/alias0").get(), alias.get());
        ECF_CHECK(!server.findAbsNode("/s/t/alias0/x"));
        ECF_CHECK_EQUAL(incoming->findAbsNode("/s/t/alias0/x").get(), new_task.get());
    }
}

///
/// @brief Verifies that replacing a suite without force is refused because of its active local task and submitted local
///        alias, and that its active and submitted mirrored tasks are not counted.
///
ECF_TEST_CASE(test_replace_protects_local_jobs_in_mixed_mirror_tree) {
    Defs server;
    auto suite  = server.add_suite("s");
    auto family = suite->add_family("f");
    auto remote = family->add_task("remote");
    remote->addMirror(ecf::test::make_test_mirror(remote.get()));
    remote->set_state(NState::ACTIVE);
    auto other_remote = family->add_task("other_remote");
    other_remote->addMirror(ecf::test::make_test_mirror(other_remote.get(), "/remote/other"));
    other_remote->set_state(NState::SUBMITTED);
    auto local = family->add_task("local");
    auto alias = local->add_alias_only();
    local->set_state(NState::ACTIVE);
    alias->set_state(NState::SUBMITTED);

    auto incoming = Defs::create();
    incoming->add_suite("s")->add_family("f")->add_task("replacement");
    std::string error;
    ECF_CHECK(!server.replaceChild("/s", incoming, false, false, error));
    ECF_CHECK(error.find("2 tasks or aliases") != std::string::npos);
    ECF_CHECK(server.findAbsNode("/s/f/local"));
}

///
/// @brief Verifies that a mirror on a suite or family does not allow its active local task and submitted alias to be
///        replaced without force.
///
ECF_TEST_CASE(test_replace_mirrored_container_protects_local_children) {
    for (bool mirror_suite : {false, true}) {
        Defs server;
        auto suite     = server.add_suite("s");
        auto family    = suite->add_family("f");
        Node* mirrored = mirror_suite ? static_cast<Node*>(suite.get()) : static_cast<Node*>(family.get());
        mirrored->addMirror(ecf::test::make_test_mirror(mirrored, "/remote/f"));
        auto local = family->add_task("local");
        auto alias = local->add_alias_only();
        local->set_state(NState::ACTIVE);
        alias->set_state(NState::SUBMITTED);

        auto incoming = Defs::create();
        incoming->add_suite("s")->add_family("f")->add_task("replacement");
        std::string error;
        const auto path = mirror_suite ? "/s" : "/s/f";
        ECF_CHECK(!server.replaceChild(path, incoming, false, false, error));
        ECF_CHECK(error.find("2 tasks or aliases") != std::string::npos);
        ECF_CHECK(server.findAbsNode("/s/f/local"));
    }
}

///
/// @brief Verifies that replacing a task without force is refused while one of its local aliases is active.
///
ECF_TEST_CASE(test_replace_active_local_alias_requires_force) {
    Defs server;
    auto alias = server.add_suite("s")->add_task("t")->add_alias_only();
    alias->set_state(NState::ACTIVE);
    auto incoming = Defs::create();
    incoming->add_suite("s")->add_task("t")->add_alias_only();
    std::string error;
    ECF_CHECK(!server.replaceChild("/s/t", incoming, false, false, error));
    ECF_CHECK(error.find("1 tasks or aliases") != std::string::npos);
    ECF_CHECK(server.findAbsNode("/s/t/alias0"));
}

///
/// @brief Verifies that an active mirrored task is replaced without force by a task without a mirror, whose state is
///        then unknown.
///
ECF_TEST_CASE(test_replace_mirror_with_unmirrored_definition) {
    Defs server;
    auto old = server.add_suite("s")->add_task("t");
    old->addMirror(ecf::test::make_test_mirror(old.get()));
    old->set_state(NState::ACTIVE);
    auto incoming = Defs::create();
    incoming->add_suite("s")->add_task("t");
    std::string error;
    ECF_REQUIREM(server.replaceChild("/s/t", incoming, false, false, error), error);
    auto replacement = server.findAbsNode("/s/t");
    ECF_REQUIRE(replacement);
    ECF_CHECK(!replacement->isMirror());
    ECF_CHECK_EQUAL(replacement->state(), NState::UNKNOWN);
    ECF_CHECK_NE(replacement.get(), old.get());
}

///
/// @brief Verifies that a task replacing an active mirrored task in a begun suite is queued with a try number of zero,
///        and that the suite stays begun.
///
ECF_TEST_CASE(test_replace_mirror_in_begun_suite) {
    Defs server;
    auto suite = server.add_suite("s");
    auto old   = suite->add_task("t");
    server.beginAll();
    old->addMirror(ecf::test::make_test_mirror(old.get()));
    old->set_state(NState::ACTIVE);
    auto incoming = Defs::create();
    incoming->add_suite("s")->add_task("t");
    std::string error;
    ECF_REQUIREM(server.replaceChild("/s/t", incoming, false, false, error), error);
    auto replacement = server.findAbsNode("/s/t");
    ECF_REQUIRE(replacement);
    ECF_CHECK(suite->begun());
    ECF_CHECK(!replacement->isMirror());
    ECF_CHECK_EQUAL(replacement->state(), NState::QUEUED);
    ECF_CHECK_EQUAL(replacement->isSubmittable()->try_no(), 0);
}

///
/// @brief Verifies that a task missing on the server is added by a replace, at the position it has in the client
///        definition.
///
ECF_TEST_CASE(test_replace_add_task) {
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
    ECF_REQUIREM(serverDefs.replaceChild(
                     "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 errorMsg);
    ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
}

///
/// @brief Verifies that a replace on an empty server adds the whole client suite, whether the path names the suite, a
///        family or a task.
///
ECF_TEST_CASE(test_replace_add_suite) {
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
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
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
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/family", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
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
        ECF_REQUIREM(
            serverDefs.replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

///
/// @brief Verifies that replacing a suite path on an empty server gives a definition equal to that of the client.
///
ECF_TEST_CASE(test_replace_child) {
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
    ECF_CHECKM(comparisonDef == *clientDef, "client and comparisonDef should be the same");

    ExpectModifyChange expect_state_change;
    std::string errorMsg;
    Defs serverDefs;
    ECF_REQUIREM(
        serverDefs.replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    ECF_CHECKM(comparisonDef == serverDefs, "comparisonDef and servers defs should be the same");
}

///
/// @brief Verifies that adding a task by a replace keeps the states of its siblings, queues the new task and leaves the
///        family, suite and definition aborted.
///
ECF_TEST_CASE(test_replace_add_preserves_states) {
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
    ECF_REQUIREM(serverDefs.replaceChild(
                     "/suite1/family/t4", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 errorMsg);

    /// The Nodes t1,t2,t3 may have been replaced hence we must get Nodes again
    node_ptr st1 = serverDefs.findAbsNode("/suite1/family/t1");
    node_ptr st2 = serverDefs.findAbsNode("/suite1/family/t2");
    node_ptr st3 = serverDefs.findAbsNode("/suite1/family/t3");
    node_ptr st4 = serverDefs.findAbsNode("/suite1/family/t4");
    ECF_REQUIREM(st1, "Expected to find task t1");
    ECF_REQUIREM(st2, "Expected to find task t2");
    ECF_REQUIREM(st3, "Expected to find task t3");
    ECF_REQUIREM(st4, "Expected to find task t4");
    ECF_REQUIREM(st1->state() == NState::COMPLETE, " state on task t1 not preserved after replace");
    ECF_REQUIREM(st2->state() == NState::ABORTED, " state on task t2 not preserved after replace");
    ECF_REQUIREM(st3->state() == NState::ACTIVE, " state on task t3 not preserved after replace");
    ECF_REQUIREM(st4->state() == NState::QUEUED, " state on task t4 to be queued");
    ECF_REQUIREM(fam->state() == NState::ABORTED, "Aborted should have propagated to family");
    ECF_REQUIREM(suite->state() == NState::ABORTED, "Aborted should have propagated to suite");
    ECF_REQUIREM(serverDefs.state() == NState::ABORTED, "Aborted should have propagated to Defs");
}

///
/// @brief Verifies that replacing a whole suite preserves the suspended state of its family and tasks, and the begun
///        status of the suite.
///
ECF_TEST_CASE(test_replace_preserves_suspend) {
    // ECFLOW-1520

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
        ECF_CHECKM(comparisonDef == *clientDef, "client and comparisonDef should be the same");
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
    ECF_REQUIREM(
        serverDefs->replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    ECF_REQUIREM(serverDefs->findSuite("suite1"), "Can't find suite1");
    ECF_REQUIREM(serverDefs->findSuite("suite1")->begun(), "Expected replaced suite to preserve begun status");
    DebugEquality debug_equality; // only has affect in DEBUG build
    ECF_CHECKM(comparisonDef == *serverDefs, "comparisonDef and servers defs should be the same");
}

///
/// @brief Verifies that adding a task by a replace below suspended nested families keeps these families suspended and
///        the suite begun.
///
ECF_TEST_CASE(test_replace_preserves_suspend2) {
    // ECFLOW-1520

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

        ECF_CHECKM(comparisonDef == *clientDef, "client and comparisonDef should be the same");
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
    ECF_REQUIREM(serverDefs->replaceChild(
                     "/suite1/f1/fam/t1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 errorMsg);
    ECF_REQUIREM(serverDefs->findSuite("suite1"), "Can't find suite1");
    ECF_REQUIREM(serverDefs->findSuite("suite1")->begun(), "Expected replaced suite to preserve begun status");
    DebugEquality debug_equality; // only has affect in DEBUG build
    ECF_CHECKM(comparisonDef == *serverDefs, "comparisonDef and servers defs should be the same");
}

///
/// @brief Verifies that replacing an existing task leaves the states of its sibling tasks unchanged.
///
ECF_TEST_CASE(test_replace_preserves_sibling_states) {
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
    ECF_REQUIREM(serverDefs.replaceChild(
                     "/suite1/family/t4", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 errorMsg);
    ECF_REQUIREM(t1->state() == NState::COMPLETE, " state on task t1 not preserved after replace");
    ECF_REQUIREM(t2->state() == NState::ABORTED, " state on task t2 not preserved after replace");
    ECF_REQUIREM(t3->state() == NState::ACTIVE, " state on task t3 not preserved after replace");
}

///
/// @brief Verifies that a begun suite is still begun after being replaced by a client suite that is not.
///
ECF_TEST_CASE(test_replace_preserves_begun_status) {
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
    ECF_CHECKM(comparisonDef == *clientDef, "client and comparisonDef should be the same");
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
    ECF_REQUIREM(
        serverDefs->replaceChild("/suite1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    ECF_REQUIREM(serverDefs->findSuite("suite1"), "Can't find suite1");
    ECF_REQUIREM(serverDefs->findSuite("suite1")->begun(), "Expected replaced suite to preserve begun status");
    DebugEquality debug_equality; // only has affect in DEBUG build
    ECF_CHECKM(comparisonDef == *serverDefs, "comparisonDef and servers defs should be the same");
}

///
/// @brief Verifies that a task with a time series, taken from a client suite that is not begun, is added to a begun
///        server suite and begun there.
///
ECF_TEST_CASE(test_replace_preserves_begun_where_client_not_begun) {
    // ECFLOW-1612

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
    ECF_REQUIREM(serverDefs.replaceChild(
                     "/suite1/family/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 errorMsg);
    ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
}

///
/// @brief Verifies that a replace adds a task missing directly below an existing server suite.
///
ECF_TEST_CASE(test_replace_add_node) {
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
    ECF_CHECKM(comparisonDef == *clientDef, "client and comparisonDef should be the same");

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
    ECF_REQUIREM(
        serverDefs.replaceChild("/suite1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
        errorMsg);
    ECF_CHECKM(comparisonDef == serverDefs, "comparisonDef and servers defs should be the same");
}

///
/// @brief Verifies that a replace creates all the missing families that lead to the added task.
///
ECF_TEST_CASE(test_replace_add_hierarchy) {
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
    ECF_CHECKM(comparisonDef == *clientDef, "client and comparisonDef should be the same");

    // Here /suite1/fa/fb/fc/fd/t1 does not exist in the server.  These should be created.
    // by adding family "fa" as a child of suite1
    Defs serverDefs;
    {
        suite_ptr suite = Suite::create("suite1");
        serverDefs.addSuite(suite);
    }

    ExpectStateChange expect_state_change;
    std::string errorMsg;
    ECF_REQUIREM(serverDefs.replaceChild(
                     "/suite1/fa/fb/fc/fd/t1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 errorMsg);
    ECF_CHECKM(comparisonDef == serverDefs, "comparisonDef and servers defs should be the same");
}

///
/// @brief Verifies that replacing each of three suites keeps their order.
///
ECF_TEST_CASE(test_replace_order_preserved_for_suite) {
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
        ECF_REQUIREM(
            serverDefs.replaceChild("/s1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectModifyChange expect_state_change;
        ECF_REQUIREM(
            serverDefs.replaceChild("/s2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectModifyChange expect_state_change;
        ECF_REQUIREM(
            serverDefs.replaceChild("/s3", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
            errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

///
/// @brief Verifies that replacing each of three families of a suite keeps their order.
///
ECF_TEST_CASE(test_replace_order_preserved_for_family) {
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
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/f1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/f2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/f3", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

///
/// @brief Verifies that replacing each of three tasks of a family keeps their order.
///
ECF_TEST_CASE(test_replace_order_preserved_for_task) {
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
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/f1/t1", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/f1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
    {
        ExpectStateChange expect_state_change;
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/f1/t3", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     errorMsg);
        ECF_CHECKM(expectedDefs == serverDefs, "expectedDefs and servers defs should be the same");
    }
}

///
/// @brief Verifies that a replace with a path missing from the client definition fails and changes nothing on the
///        server.
///
ECF_TEST_CASE(test_replace_child_errors) {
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
    ECF_REQUIREM(!serverDefs.replaceChild(
                     "/suite1/i/dont/exist", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                 "Expected failure");
}

///
/// @brief Verifies that a replace of a task missing on the server fails without the option to create nodes, and
///        succeeds with it.
///
ECF_TEST_CASE(test_replace_child_errors_2) {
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
        ECF_REQUIREM(
            !serverDefs.replaceChild("/suite1/t2", clientDef, false /*create nodes as needed*/, false, errorMsg),
            "Expected failure");
    }
    {
        // With flag now set, we will create any missing nodes even if they dont exist in the server
        ExpectStateChange expect_state_change;
        errorMsg.clear();
        ECF_REQUIREM(serverDefs.replaceChild(
                         "/suite1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     {"Expected success ", errorMsg});
    }
}

///
/// @brief Verifies that a replace of an active local task fails without force, changing nothing, and succeeds with
///        force.
///
ECF_TEST_CASE(test_replace_child_errors_3) {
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
        ECF_REQUIREM(!serverDefs.replaceChild(
                         "/suite1/t2", clientDef, true /*create nodes as needed*/, false /*force*/, errorMsg),
                     "Expected failure since server task t2 is active, and force not used");
    }
    {
        errorMsg.clear();
        ExpectStateChange expect_state_change;
        ECF_REQUIREM(
            serverDefs.replaceChild("/suite1/t2", clientDef, true /*create nodes as needed*/, true /*force*/, errorMsg),
            errorMsg);
    }
}

///
/// @brief Verifies that a task with a trigger on an unknown node is still added by a replace, and that the check of its
///        suite then fails.
///
ECF_TEST_CASE(test_replace_add_task_with_bad_trigger) {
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
        ECF_REQUIREM(replaced_node, "Expected replaced to succeed, even though triggers are dodgy");
    }

    // Although we have change the data model, Check if the trigger expressions are still valid. Should fail
    std::string warning_msg;
    ECF_REQUIREM(!replaced_node->suite()->check(errorMsg, warning_msg), {"Expected failure ", errorMsg});
}

///
/// @brief Verifies that a suite holding a trigger on an unknown node is still added to an empty server by a replace,
///        and that its check then fails.
///
ECF_TEST_CASE(test_replace_add_suite_with_bad_triggers) {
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
        ECF_REQUIREM(replaced_node, "Expected replaced to succeed, even though triggers are dodgy");
    }

    // Although we have changed the data model, Check if the trigger expressions are still valid. Should fail.
    std::string warning_msg;
    ECF_REQUIREM(!replaced_node->suite()->check(errorMsg, warning_msg), {"Expected failure ", errorMsg});

    // reset, to avoid effecting downstream tests
    Ecf::set_state_change_no(0);
    Ecf::set_modify_change_no(0);
}

///
/// @brief Verifies that a replace fails with an error, changing nothing, when a family of its path is a task on the
///        server, with or without creating nodes.
///
ECF_TEST_CASE(test_replace_task_ECFLOW_1135) {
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
        ECF_REQUIREM(!replaced_node, "Expected replace to fail");
        ECF_REQUIREM(!errorMsg.empty(), "Expected error message");
    }
    {
        std::string errorMsg;
        ExpectNoChange expect_no_change;
        node_ptr replaced_node = serverDefs.replaceChild(
            "/o/main/00/an/4dvar/vardata", clientDef, false /*create nodes as needed*/, false /*force*/, errorMsg);
        ECF_REQUIREM(!replaced_node, "Expected replace to fail");
        ECF_REQUIREM(!errorMsg.empty(), "Expected error message");
    }
}

///
/// @brief Verifies that after a family is replaced, the triggers of another suite refer to the new nodes, and no longer
///        to the replaced ones.
///
ECF_TEST_CASE(test_trigger_references_during_replace) {
    // ECFLOW-1319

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
        ECF_REQUIREM(jobsParam.submitted().size() == 3,
                     {"expected 3 jobs but found ", jobsParam.submitted().size(), "\n", jobsParam.errorMsg()});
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
        ECF_REQUIREM(errorMsg.empty(), {"Expected no message ", errorMsg});
    }
    {
        auto all_server_nodes = ecf::get_all_nodes(serverDefs);

        // Now check the Trigger reference. The old reference to nodes in the trigger expressions should have been
        // removed
        auto tasks = ecf::get_all_tasks(*server_suite);
        ECF_REQUIREM(tasks.size() == 3, {"Expected 3 tasks but found, ", tasks.size()});
        for (auto& task : tasks) {

            auto referenced_nodes = ecf::get_all_ast_nodes(*task);
            ECF_REQUIREM(referenced_nodes.size() == 1, " expected 1 referenced node");

            // The reference nodes must exist in the server. Otherwise replace has still kept references to old nodes in
            // the triggers
            bool found_reference = false;
            for (auto& all_server_node : all_server_nodes) {
                if (all_server_node == (*referenced_nodes.begin())) {
                    found_reference = true;
                    break;
                }
            }
            ECF_CHECKM(
                found_reference,
                {"Could not find trigger reference ", (*referenced_nodes.begin())->absNodePath(), " in the server"});
        }
    }

    // reset, to avoid effecting downstream tests
    Ecf::set_state_change_no(0);
    Ecf::set_modify_change_no(0);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
