// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <boost/test/unit_test.hpp>

#include "TestHelper.hpp"
#include "ecflow/attribute/GenericAttr.hpp"
#include "ecflow/attribute/LateAttr.hpp"
#include "ecflow/base/ZombieCtrl.hpp"
#include "ecflow/base/cts/user/AlterCmd.hpp"
#include "ecflow/base/cts/user/EditScriptCmd.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/ReplaceNodeCmd.hpp"
#include "ecflow/base/cts/user/RequeueNodeCmd.hpp"
#include "ecflow/base/cts/user/RunNodeCmd.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"

using namespace ecf;

///
/// Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct LogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_alter_cmd.log"};
};

BOOST_AUTO_TEST_SUITE(U_Base)

BOOST_FIXTURE_TEST_SUITE(T_AlterCmd, LogFixture)

BOOST_AUTO_TEST_CASE(test_mirrored_submittables_reject_local_submission) {
    ECF_NAME_THIS_TEST();

    for (bool alias_node : {false, true}) {
        Defs defs;
        auto task     = defs.add_suite("s")->add_task("t");
        node_ptr node = alias_node ? std::static_pointer_cast<Node>(task->add_alias_only()) : task;
        node->add_variable("ECF_DUMMY_TASK", "1");
        defs.beginAll();
        node->addMirror(MirrorAttr{node.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
        auto* submittable = node->isSubmittable();
        BOOST_REQUIRE(submittable);
        const auto initial_state = node->state();
        JobsParam jobs(60, false);
        BOOST_CHECK(!submittable->run(jobs, false));
        BOOST_CHECK(!submittable->run(jobs, true));
        BOOST_CHECK(!submittable->submitJob(jobs));
        BOOST_CHECK(jobs.getErrorMsg().find("mirrored task or alias") != std::string::npos);
        BOOST_CHECK(!jobs.getErrorMsg().empty() && jobs.getErrorMsg().back() == '\n');
        BOOST_CHECK_EQUAL(submittable->try_no(), 0);
        BOOST_CHECK_EQUAL(node->state(), initial_state);

        MockServer server(&defs);
        server.shutdown();
        TestHelper::invokeFailureRequest(server, Cmd_ptr(new RunNodeCmd(node->absNodePath(), false, true)));
        TestHelper::invokeFailureRequest(server, Cmd_ptr(new RunNodeCmd(node->absNodePath(), true, true)));
        TestHelper::invokeFailureRequest(server, Cmd_ptr(new EditScriptCmd(node->absNodePath(), NameValueVec{})));
        TestHelper::invokeFailureRequest(
            server,
            Cmd_ptr(new EditScriptCmd(node->absNodePath(), NameValueVec{}, std::vector<std::string>{}, false, false)));
        if (!alias_node) {
            const auto alias_count = task->aliases().size();
            auto directory         = ecf::test::scaffold::MakeDirectory{}.create();
            defs.findSuite("s")->add_variable("ECF_HOME", directory.path().string());
            for (bool run_alias : {false, true}) {
                TestHelper::invokeFailureRequest(
                    server,
                    Cmd_ptr(new EditScriptCmd(
                        task->absNodePath(), NameValueVec{}, std::vector<std::string>{"echo test"}, true, run_alias)));
                BOOST_CHECK_EQUAL(task->aliases().size(), alias_count);
            }
        }
        BOOST_CHECK_EQUAL(submittable->try_no(), 0);
        BOOST_CHECK_EQUAL(node->state(), initial_state);
    }

    Defs local_defs;
    auto local_task = local_defs.add_suite("local")->add_task("t");
    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    local_defs.findSuite("local")->add_variable("ECF_HOME", directory.path().string());
    MockServer local_server(&local_defs);
    local_server.shutdown();
    TestHelper::invokeRequest(
        &local_server,
        Cmd_ptr(new EditScriptCmd(
            local_task->absNodePath(), NameValueVec{}, std::vector<std::string>{"echo test"}, true, false)));
    BOOST_CHECK_EQUAL(local_task->aliases().size(), 1u);
}

BOOST_AUTO_TEST_CASE(test_run_continues_past_mirrored_path) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto suite  = defs.add_suite("s");
    auto remote = suite->add_task("remote");
    auto local  = suite->add_task("local");
    local->add_variable("ECF_DUMMY_TASK", "1");
    defs.beginAll();
    remote->addMirror(MirrorAttr{remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeFailureRequest(
        server, Cmd_ptr(new RunNodeCmd(std::vector<std::string>{remote->absNodePath(), local->absNodePath()}, false)));
    BOOST_CHECK_EQUAL(remote->try_no(), 0);
    BOOST_CHECK_EQUAL(local->try_no(), 1);
}

BOOST_AUTO_TEST_CASE(test_run_mirrored_container_reports_skipped_child) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto family = defs.add_suite("s")->add_family("f");
    auto remote = family->add_task("remote");
    auto local  = family->add_task("local");
    remote->add_variable("ECF_DUMMY_TASK", "1");
    local->add_variable("ECF_DUMMY_TASK", "1");
    defs.beginAll();
    remote->addMirror(MirrorAttr{remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeFailureRequest(server, Cmd_ptr(new RunNodeCmd(family->absNodePath(), false)));
    BOOST_CHECK_EQUAL(remote->try_no(), 0);
    BOOST_CHECK_EQUAL(local->try_no(), 1);
}

BOOST_AUTO_TEST_CASE(test_local_alias_under_mirrored_task_cannot_submit) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto task  = defs.add_suite("s")->add_task("t");
    auto alias = task->add_alias_only();
    alias->add_variable("ECF_DUMMY_TASK", "1");
    defs.beginAll();
    task->addMirror(MirrorAttr{task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    JobsParam jobs(60, false);
    BOOST_CHECK(!alias->run(jobs, false));
    BOOST_CHECK(!alias->submitJob(jobs));
    BOOST_CHECK_EQUAL(alias->try_no(), 0);
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeFailureRequest(server, Cmd_ptr(new RunNodeCmd(alias->absNodePath(), false, true)));
    TestHelper::invokeFailureRequest(server, Cmd_ptr(new EditScriptCmd(alias->absNodePath(), NameValueVec{})));
    BOOST_CHECK_EQUAL(alias->try_no(), 0);
}

BOOST_AUTO_TEST_CASE(test_forced_run_of_active_alias_under_mirrored_task_creates_no_zombie) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto task  = defs.add_suite("s")->add_task("t");
    auto alias = task->add_alias_only();
    defs.beginAll();
    task->addMirror(MirrorAttr{task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    alias->init("local-pid");
    MockServer server(&defs);
    server.shutdown();

    TestHelper::invokeFailureRequest(server, Cmd_ptr(new RunNodeCmd(alias->absNodePath(), true, true)));
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
    BOOST_CHECK_EQUAL(alias->state(), NState::ACTIVE);
}

BOOST_AUTO_TEST_CASE(test_forced_replace_of_alias_path_is_refused_without_zombies) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto task  = defs.add_suite("s")->add_task("t");
    auto alias = task->add_alias_only();
    defs.beginAll();
    alias->init("local-pid");
    MockServer server(&defs);

    // The incoming node at the path is an alias, or a task under a family of the name of the server task
    auto incoming_alias = Defs::create();
    incoming_alias->add_suite("s")->add_task("t")->add_alias_only();
    auto incoming_task = Defs::create();
    incoming_task->add_suite("s")->add_family("t")->add_task("alias0");

    for (const auto& replacement : {incoming_alias, incoming_task}) {
        TestHelper::invokeFailureRequest(server,
                                         Cmd_ptr(new ReplaceNodeCmd(alias->absNodePath(), false, replacement, true)));
        BOOST_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
        BOOST_CHECK_EQUAL(defs.findAbsNode(alias->absNodePath()).get(), alias.get());
        BOOST_CHECK_EQUAL(alias->state(), NState::ACTIVE);
    }
}

BOOST_AUTO_TEST_CASE(test_forced_replace_missing_from_client_definitions_is_refused_without_zombies) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto task  = defs.add_suite("s")->add_task("t");
    auto alias = task->add_alias_only();
    defs.beginAll();
    alias->init("local-pid");
    MockServer server(&defs);

    // The definitions received do not hold the path of the replace: such a request is built as a client would never
    // build it, by changing the path of a valid one
    auto replacement = Defs::create();
    replacement->add_suite("other")->add_task("t");
    std::string json;
    ecf::save_as_string(json, ReplaceNodeCmd("/other/t", false, replacement, true));
    const std::string path = R"("pathToNode_": "/other/t")";
    BOOST_REQUIRE(json.find(path) != std::string::npos);
    json.replace(json.find(path), path.size(), R"("pathToNode_": "/s/t/alias0")");
    auto cmd = std::make_shared<ReplaceNodeCmd>();
    ecf::restore_from_string(json, *cmd);
    BOOST_REQUIRE_EQUAL(cmd->pathToNode(), alias->absNodePath());

    TestHelper::invokeFailureRequest(server, cmd);
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
    BOOST_CHECK_EQUAL(defs.findAbsNode(alias->absNodePath()).get(), alias.get());
    BOOST_CHECK_EQUAL(alias->state(), NState::ACTIVE);
}

BOOST_AUTO_TEST_CASE(test_forced_operations_only_zombify_local_submittables) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto suite  = defs.add_suite("s");
    auto family = suite->add_family("f");
    family->addMirror(MirrorAttr{family.get(), "m", "/remote/f", "host", "3141", "60", false, "", "", false});
    auto local  = family->add_task("local");
    auto remote = family->add_task("remote");
    auto alias  = remote->add_alias_only();
    remote->addMirror(MirrorAttr{remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    alias->addMirror(MirrorAttr{alias.get(), "m", "/remote/a", "host", "3141", "60", false, "", "", false});
    local->set_state(NState::ACTIVE);
    remote->set_state(NState::ACTIVE);
    alias->set_state(NState::SUBMITTED);
    MockServer server(&defs);
    server.zombie_ctrl().add_user_zombies(family.get(), "replace");
    BOOST_CHECK(!server.zombie_ctrl().find_by_path_only(local->absNodePath()).empty());
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(remote->absNodePath()).empty());
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
}

BOOST_AUTO_TEST_CASE(test_forced_requeue_filters_direct_mirror_zombies) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto family = defs.add_suite("s")->add_family("f");
    auto local  = family->add_task("local");
    auto remote = family->add_task("remote");
    defs.beginAll();
    remote->addMirror(MirrorAttr{remote.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    local->set_state(NState::ACTIVE);
    remote->set_state(NState::ACTIVE);
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeRequest(&server, Cmd_ptr(new RequeueNodeCmd(family->absNodePath(), RequeueNodeCmd::FORCE)));
    BOOST_CHECK(!server.zombie_ctrl().find_by_path_only(local->absNodePath()).empty());
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(remote->absNodePath()).empty());
}

BOOST_AUTO_TEST_CASE(test_mirror_admission_rejects_local_job_and_zombie) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto task  = defs.add_suite("s")->add_task("t");
    auto alias = task->add_alias_only();
    MockServer server(&defs);
    const std::string mirror = "--remote_path /remote/t";
    for (auto node : {static_cast<Node*>(task.get()), static_cast<Node*>(alias.get())}) {
        for (auto state : {NState::ACTIVE, NState::SUBMITTED}) {
            node->set_state(state);
            TestHelper::invokeFailureRequest(
                server, Cmd_ptr(new AlterCmd(node->absNodePath(), AlterCmd::ADD_MIRROR, "m", mirror)));
            BOOST_CHECK(!node->isMirror());
            BOOST_CHECK_EQUAL(node->state(), state);
        }
        node->isSubmittable()->init("pid-old");
        server.zombie_ctrl().add_user_zombies(node, "test");
        BOOST_CHECK(!server.zombie_ctrl().find_by_path_only(node->absNodePath()).empty());
        node->isSubmittable()->init("pid-new");
        BOOST_CHECK(server.zombie_ctrl()
                        .find(node->absNodePath(),
                              node->isSubmittable()->process_or_remote_id(),
                              node->isSubmittable()->jobsPassword())
                        .empty());
        node->set_state(NState::QUEUED);
        TestHelper::invokeFailureRequest(server,
                                         Cmd_ptr(new AlterCmd(node->absNodePath(), AlterCmd::ADD_MIRROR, "m", mirror)));
        BOOST_CHECK(!node->isMirror());
        BOOST_CHECK_EQUAL(node->state(), NState::QUEUED);
        server.zombie_ctrl().remove_by_path(node->absNodePath());
        TestHelper::invokeRequest(&server,
                                  Cmd_ptr(new AlterCmd(node->absNodePath(), AlterCmd::ADD_MIRROR, "m", mirror)));
        BOOST_CHECK(node->isMirror());
        node->deleteMirror("m");
    }

    task->set_state(NState::ACTIVE);
    TestHelper::invokeRequest(
        &server, Cmd_ptr(new AlterCmd(defs.findSuite("s")->absNodePath(), AlterCmd::ADD_MIRROR, "m", mirror)));
    BOOST_CHECK(defs.findSuite("s")->isMirror());
    BOOST_CHECK_EQUAL(task->state(), NState::ACTIVE);
}

BOOST_AUTO_TEST_CASE(test_mirror_admission_protects_local_aliases) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto task  = defs.add_suite("s")->add_task("t");
    auto alias = task->add_alias_only();
    MockServer server(&defs);
    alias->set_state(NState::ACTIVE);
    BOOST_CHECK_EQUAL(task->state(), NState::UNKNOWN);
    TestHelper::invokeFailureRequest(
        server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_MIRROR, "m", "--remote_path /remote/t")));
    BOOST_CHECK(!task->isMirror());
    alias->set_state(NState::SUBMITTED);
    TestHelper::invokeFailureRequest(
        server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_MIRROR, "m", "--remote_path /remote/t")));
    BOOST_CHECK(!task->isMirror());
    if (task->isMirror()) {
        task->deleteMirror("m"); // Keep the zombie case independent of the preceding failure.
    }
    server.zombie_ctrl().add_user_zombies(alias.get(), "test");
    alias->set_state(NState::QUEUED);
    TestHelper::invokeFailureRequest(
        server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_MIRROR, "m", "--remote_path /remote/t")));
    BOOST_CHECK(!task->isMirror());
}

BOOST_AUTO_TEST_CASE(test_delete_mirror_resets_remote_state_only_on_removal) {
    ECF_NAME_THIS_TEST();

    for (auto state : {NState::QUEUED, NState::SUBMITTED, NState::ACTIVE, NState::COMPLETE, NState::ABORTED}) {
        for (bool alias_node : {false, true}) {
            for (bool delete_all : {false, true}) {
                Defs defs;
                auto suite    = defs.add_suite("s");
                auto task     = suite->add_task("t");
                node_ptr node = task;
                if (alias_node) {
                    node = task->add_alias_only();
                }
                node->addMirror(MirrorAttr{node.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
                node->set_state(state);
                node->get_flag().set(ecf::Flag::REMOTE_ERROR);
                MockServer server(&defs);
                server.shutdown();
                TestHelper::invokeRequest(
                    &server, Cmd_ptr(new AlterCmd(node->absNodePath(), AlterCmd::DEL_MIRROR, delete_all ? "" : "m")));
                BOOST_CHECK(!node->isMirror());
                BOOST_CHECK_EQUAL(node->state(), NState::UNKNOWN);
                BOOST_CHECK(!node->get_flag().is_set(ecf::Flag::REMOTE_ERROR));
                if (!alias_node) {
                    BOOST_CHECK_EQUAL(suite->state(), NState::UNKNOWN);
                }
                else {
                    BOOST_CHECK_EQUAL(task->state(), NState::UNKNOWN);
                }
            }
        }
    }

    Defs defs;
    auto task = defs.add_suite("s")->add_task("t");
    task->set_state(NState::ACTIVE);
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeRequest(&server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_MIRROR)), false);
    BOOST_CHECK_EQUAL(task->state(), NState::ACTIVE);
    task->addMirror(MirrorAttr{task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    TestHelper::invokeFailureRequest(server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_MIRROR, "wrong")));
    BOOST_CHECK(task->isMirror());
    BOOST_CHECK_EQUAL(task->state(), NState::ACTIVE);
    TestHelper::invokeRequest(
        &server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::MIRROR, "m", "--remote_path /remote/new")));
    BOOST_CHECK(task->isMirror());
    BOOST_CHECK_EQUAL(task->state(), NState::ACTIVE);
}

BOOST_AUTO_TEST_CASE(test_delete_mirror_does_not_complete_task_from_aliases) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto suite = defs.add_suite("s");
    auto task  = suite->add_task("t");
    auto alias = task->add_alias_only();
    task->addMirror(MirrorAttr{task.get(), "m", "/remote/t", "host", "3141", "60", false, "", "", false});
    alias->set_state(NState::COMPLETE);
    task->setStateOnly(NState::ACTIVE);
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeRequest(&server, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_MIRROR, "m")));
    BOOST_CHECK_EQUAL(task->state(), NState::UNKNOWN);
    BOOST_CHECK_EQUAL(suite->state(), NState::UNKNOWN);
}

BOOST_AUTO_TEST_CASE(test_delete_container_mirror_clears_remote_error) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto family = defs.add_suite("s")->add_family("f");
    auto local  = family->add_task("local");
    family->addMirror(MirrorAttr{family.get(), "m", "/remote/f", "host", "3141", "60", false, "", "", false});
    family->get_flag().set(ecf::Flag::REMOTE_ERROR);
    local->set_state(NState::ACTIVE);
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeRequest(&server, Cmd_ptr(new AlterCmd(family->absNodePath(), AlterCmd::DEL_MIRROR, "m")));
    BOOST_CHECK(!family->isMirror());
    BOOST_CHECK(!family->get_flag().is_set(ecf::Flag::REMOTE_ERROR));
    BOOST_CHECK_EQUAL(local->state(), NState::ACTIVE);
}

BOOST_AUTO_TEST_CASE(test_delete_container_mirror_keeps_container_state) {
    ECF_NAME_THIS_TEST();

    // Removing the mirror of a suite or family keeps the state last synchronised, unlike that of a task or alias;
    // a later change of a child computes the state of the container again
    for (bool on_suite : {false, true}) {
        Defs defs;
        auto suite         = defs.add_suite("s");
        auto family        = suite->add_family("f");
        auto local         = family->add_task("local");
        node_ptr container = on_suite ? node_ptr(suite) : node_ptr(family);
        container->addMirror(MirrorAttr{container.get(), "m", "/remote/c", "host", "3141", "60", false, "", "", false});
        local->set_state(NState::QUEUED);
        container->setStateOnly(NState::ABORTED); // as synchronised by the mirror
        container->get_flag().set(ecf::Flag::REMOTE_ERROR);
        MockServer server(&defs);
        server.shutdown();

        TestHelper::invokeRequest(&server, Cmd_ptr(new AlterCmd(container->absNodePath(), AlterCmd::DEL_MIRROR, "m")));
        BOOST_CHECK(!container->isMirror());
        BOOST_CHECK(!container->get_flag().is_set(ecf::Flag::REMOTE_ERROR));
        BOOST_CHECK_EQUAL(container->state(), NState::ABORTED);
        BOOST_CHECK_EQUAL(local->state(), NState::QUEUED);

        local->set_state(NState::COMPLETE);
        BOOST_CHECK_EQUAL(container->state(), NState::COMPLETE);
    }
}

class TestStateChanged {
public:
    explicit TestStateChanged(suite_ptr s)
        : suite_(s),
          initial_suite_state_change_no_(s->state_change_no()),
          initial_suite_modify_change_no_(s->modify_change_no()) {
        Ecf::set_server(true);
    }

    ~TestStateChanged() {
        Ecf::set_server(false);
        BOOST_CHECK_MESSAGE(suite_->state_change_no() != initial_suite_state_change_no_ ||
                                suite_->modify_change_no() != initial_suite_modify_change_no_,
                            "Suite " << suite_->name() << " has no change in attributes. Forget to increment change no?"
                                     << " suite_->state_change_no(" << suite_->state_change_no() << ")-"
                                     << "-initial_suite_state_change_no_(" << initial_suite_state_change_no_ << ") "
                                     << " suite_->modify_change_no(" << suite_->modify_change_no() << ")-"
                                     << "-initial_suite_modify_change_no_(" << initial_suite_modify_change_no_ << ")");
    }

private:
    suite_ptr suite_;
    unsigned int initial_suite_state_change_no_;
    unsigned int initial_suite_modify_change_no_;
};

class TestDefsStateChanged {
public:
    explicit TestDefsStateChanged(Defs* s)
        : defs_(s),
          initial_state_change_no_(s->defs_only_max_state_change_no()) {}

    ~TestDefsStateChanged() {
        Ecf::set_server(false);
        BOOST_CHECK_MESSAGE(defs_->defs_only_max_state_change_no() != initial_state_change_no_,
                            "Defs has no change in attributes. Forget to increment change no?");
    }

private:
    Defs* defs_;
    unsigned int initial_state_change_no_;
};

BOOST_AUTO_TEST_CASE(test_alter_cmd_for_clock_type_hybrid) {
    ECF_NAME_THIS_TEST();

    // In this test the suite has NO Clock attribute. It should get added automatically
    // when a new clock is added, we should sync with the computer clock
    Defs defs;
    suite_ptr s = Suite::create("suite");
    defs.addSuite(s);

    BOOST_CHECK_MESSAGE(!s->clockAttr(), "Expected no clock");
    std::string error_msg;
    BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

    { // Change clock type
      // =====================================================================================================
        defs.beginAll();
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_TYPE, "hybrid", "")));
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE(v && v->hybrid(), "expected clock to be added and be hybrid");

        // Altering the suite clock attributes, should force suite calendar to  align to todays date and time
        auto date_now    = Calendar::second_clock_time();
        int day_of_month = date_now.date().day();
        int month        = date_now.date().month();
        int year         = date_now.date().year();
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                            "Calendar should be updated after re-queue/begin. Expected "
                                << day_of_month << " but found " << s->calendar().day_of_month());
        BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                            "Calendar should be updated after re-queue/begin. Expected " << month << " but found "
                                                                                         << s->calendar().month());
        BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after re-queued/begin");
        BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);
    }
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_for_clock_type_real) {
    ECF_NAME_THIS_TEST();

    // In this test the suite has NO Clock attribute. It should get added automatically
    // when a new clock is added, we should sync with the computer clock
    Defs defs;
    suite_ptr s = defs.add_suite("suite");

    BOOST_CHECK_MESSAGE(!s->clockAttr(), "Expected no clock");
    std::string error_msg;
    BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

    { // Change clock type
      // =====================================================================================================
        defs.beginAll();
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_TYPE, "real", "")));
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE(v && !v->hybrid(), "expected clock to be added and be real");

        // Altering the suite clock attributes, should force suite calendar to  align to todays date and time
        auto date_now    = Calendar::second_clock_time();
        int day_of_month = date_now.date().day();
        int month        = date_now.date().month();
        int year         = date_now.date().year();
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                            "Calendar should be updated after re-queue/begin. Expected "
                                << day_of_month << " but found " << s->calendar().day_of_month());
        BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                            "Calendar should be updated after re-queue/begin. Expected " << month << " but found "
                                                                                         << s->calendar().month());
        BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after re-queued/begin");
        BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);
    }
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_for_clock_sync) {
    ECF_NAME_THIS_TEST();

    // Add a suite with a hybrid clock set to the past, on switch to real time, should have todays date
    // Since the clock exists on the suite, with another date, we must explicitly sync with computer
    // alternatively user can change clock date and clock gain to align with computer
    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    ClockAttr clockAttr(true); // add hybrid clock
    clockAttr.date(1, 1, 2009);
    s->addClock(clockAttr);

    BOOST_REQUIRE_MESSAGE(s->clockAttr(), "Expected clock");
    BOOST_REQUIRE_MESSAGE(s->clockAttr()->hybrid(), "Expected hybrid clock");
    std::string error_msg;
    BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

    { // Change clock type
      // =====================================================================================================
        defs.beginAll();
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_TYPE, "real", "")));
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE(v && !v->hybrid(), "expected clock to be added and be real");

        // When we reque, the date should be unchanged
        TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd("/" + s->name())));
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == 1,
                            "Calendar should be updated after re-queue/begin. Expected day of month "
                                << 1 << " but found " << s->calendar().day_of_month());
        BOOST_CHECK_MESSAGE(s->calendar().month() == 1,
                            "Calendar should be updated after re-queue/begin. Expected month "
                                << 1 << " but found " << s->calendar().month());
        BOOST_CHECK_MESSAGE(s->calendar().year() == 2009,
                            "Calendar should be updated after re-queued/begin, Expected year " << 2009 << " but found "
                                                                                               << s->calendar().year());
        BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

        // After a clk sync, data should match computer
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_SYNC, "", "")));

        auto date_now    = Calendar::second_clock_time();
        int day_of_month = date_now.date().day();
        int month        = date_now.date().month();
        int year         = date_now.date().year();
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                            "Calendar should be updated after re-queue/begin. Expected "
                                << day_of_month << " but found " << s->calendar().day_of_month());
        BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                            "Calendar should be updated after re-queue/begin. Expected " << month << " but found "
                                                                                         << s->calendar().month());
        BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after re-queued/begin");
        BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);
    }
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_for_clock_date) {
    ECF_NAME_THIS_TEST();

    // In this test the suite has NO Clock attribute. It should get added automatically
    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    BOOST_CHECK_MESSAGE(!s->clockAttr(), "Expected no clock");
    std::string error_msg;
    BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

    // Change clock date
    // =====================================================================================================
    TestStateChanged changed(s);
    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_DATE, "12.12.2012", "")));
    clock_ptr v = s->clockAttr();
    BOOST_CHECK_MESSAGE(v.get(), "expected clock to be added");

    // Check that calendar is updated  by the Alter
    {
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == 12, "Calendar should be updated");
        BOOST_CHECK_MESSAGE(s->calendar().month() == 12, "Calendar should be updated");
        BOOST_CHECK_MESSAGE(s->calendar().year() == 2012, "Calendar should be updated");

        defs.beginAll();
        TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(s->absNodePath())));
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == 12, "Calendar should be updated after re-queued");
        BOOST_CHECK_MESSAGE(s->calendar().month() == 12, "Calendar should be updated after re-queued");
        BOOST_CHECK_MESSAGE(s->calendar().year() == 2012, "Calendar should be updated after re-queued");

        // Now re sync with the computers clock, the suite calendar should align to todays date and time
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_SYNC, "", "")));

        auto date_now    = Calendar::second_clock_time();
        int day_of_month = date_now.date().day();
        int month        = date_now.date().month();
        int year         = date_now.date().year();
        BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                            "Calendar should be updated after re-queue/begin. Expected "
                                << day_of_month << " but found " << s->calendar().day_of_month());
        BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                            "Calendar should be updated after re-queue/begin. Expected " << month << " but found "
                                                                                         << s->calendar().month());
        BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after re-queued/begin");
        BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);
    }
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_for_clock_gain) {
    ECF_NAME_THIS_TEST();

    // In this test the suite has NO Clock attribute. It should get added automatically
    Defs defs;
    std::string suitename = "suite";
    suite_ptr s           = defs.add_suite(suitename);
    BOOST_CHECK_MESSAGE(!s->clockAttr(), "Expected no clock");
    std::string error_msg;
    BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

    { // Change clock gain
      // =====================================================================================================
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(suitename, AlterCmd::CLOCK_GAIN, "86400", ""))); // add 24 hours in seconds
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE(v.get(), "expected clock to be added");
        BOOST_CHECK_MESSAGE(v && v->gain() == 86400, "expected clock gain to be 86400 but found " << v->gain());

        // Check that calendar is updated by the alter
        {
            // add one day, to current date, to simulate a gain of 24 hours
            auto date_now = Calendar::second_clock_time();
            auto newDate  = date_now.date();
            auto one_day  = boost::gregorian::date_duration(1);
            newDate += one_day;
            int day_of_month = newDate.day();
            int month        = newDate.month();
            int year         = newDate.year();
            BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                                "Calendar should be updated after alter. Expected " << day_of_month << " but found "
                                                                                    << s->calendar().day_of_month());
            BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                                "Calendar should be updated after alter. Expected " << month << " but found "
                                                                                    << s->calendar().month());
            BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after alter");

            // This should init calendar with todays date + 86400 seconds. i.e +1 day.
            defs.beginAll();
            TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd("/" + suitename)));
            BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                                "Calendar should be updated after re-queue/begin. Expected "
                                    << day_of_month << " but found " << s->calendar().day_of_month());
            BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                                "Calendar should be updated after re-queue/begin. Expected " << month << " but found "
                                                                                             << s->calendar().month());
            BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after re-queued/begin");

            // Now re sync with the computers clock,When we reque, the suite calendar should align to todays date and
            // time
            TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_SYNC, "", "")));
            day_of_month = date_now.date().day();
            month        = date_now.date().month();
            year         = date_now.date().year();
            BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == day_of_month,
                                "Calendar should be updated after re-queue/begin. Expected "
                                    << day_of_month << " but found " << s->calendar().day_of_month());
            BOOST_CHECK_MESSAGE(s->calendar().month() == month,
                                "Calendar should be updated after re-queue/begin. Expected " << month << " but found "
                                                                                             << s->calendar().month());
            BOOST_CHECK_MESSAGE(s->calendar().year() == year, "Calendar should be updated after re-queued/begin");
            BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);
        }
    }
}

BOOST_AUTO_TEST_CASE(test_alter_cmd) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s   = defs.add_suite("suite");
    task_ptr task = s->add_task("t1");
    task_ptr t2   = s->add_task("t2");
    {
        ClockAttr clockAttr(false); // real clock
        clockAttr.date(1, 1, 2009);
        clockAttr.set_gain_in_seconds(3600);
        s->addClock(clockAttr);
        s->addDefStatus(DState::SUSPENDED); // avoid AlterCmd from job submission
    }

    std::string error_msg;
    BOOST_CHECK_MESSAGE(defs.checkInvariants(error_msg), "checkInvariants failed " << error_msg);

    { // Change server state. This will cause Flag::MESSAGE to be set on the defs
        TestDefsStateChanged chenged(&defs);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::ADD_VARIABLE, "_fred_", "value")));
        BOOST_CHECK_MESSAGE(defs.server_state().find_variable("_fred_") == "value", "expected to find value");

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::VARIABLE, "_fred_", "_value_")));
        BOOST_CHECK_MESSAGE(defs.server_state().find_variable("_fred_") == "_value_", "expected to find _value_");

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::DEL_VARIABLE, "_fred_")));
        BOOST_CHECK_MESSAGE(defs.server_state().find_variable("_fred_") == "", "expected to find empty string");

        BOOST_CHECK_MESSAGE(defs.get_edit_history("/").size() == 3,
                            "expected edit_history of 3 to be added but found " << defs.get_edit_history("/").size());

        {
            // test set and clear flags of the definition
            // Note: we cannot really test Flag::Message clear, since that act of clearing, sets the message
            std::vector<Flag::Type> flag_list = Flag::list();
            for (auto& i : flag_list) {
                // When any user command(including setting flags) invoked, we set Flag::MESSAGE on the defs.
                // Hence setting flag Flag::MESSAGE has no effect. Likewise clearing has no affect since it get set
                if (i == Flag::MESSAGE) {
                    continue;
                }

                TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", i, true)));
                BOOST_CHECK_MESSAGE(defs.flag().is_set(i), "Expected flag " << i << " to be set ");

                TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", i, false)));
                BOOST_CHECK_MESSAGE(!defs.flag().is_set(i), "Expected flag " << i << " to be clear ");
            }
        }
    }

    { // Change clock type
      // =====================================================================================================
        defs.beginAll();
        BOOST_CHECK_MESSAGE(s->calendar().hybrid() == false, "expected calendar to be real after begin");
        BOOST_CHECK_MESSAGE(s->calendar().hybrid() == s->clockAttr()->hybrid(),
                            "Calendar and Clock attribute must be in sync after begin");

        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_TYPE, "hybrid", "")));
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE(v && v->hybrid(), "expected clock to be hybrid");
        BOOST_CHECK_MESSAGE(defs.get_edit_history(s->absNodePath()).size() == 1,
                            "expected edit_history of 1 to be added but found "
                                << defs.get_edit_history(s->absNodePath()).size());

        // Check that calendar is in sync with clock attribute after the alter
        {
            BOOST_CHECK_MESSAGE(s->calendar().hybrid() == s->clockAttr()->hybrid(),
                                "Calendar and Clock attribute must be in sync after alter");
            BOOST_CHECK_MESSAGE(s->calendar().hybrid() == true,
                                "expected calendar to be re-initialised to be hybrid after alter");
        }

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_TYPE, "real", "")));
        BOOST_CHECK_MESSAGE(v && !v->hybrid(), "expected clock to be real");
        BOOST_CHECK_MESSAGE(defs.get_edit_history(s->absNodePath()).size() == 2,
                            "expected edit_history of 2 to be added but found "
                                << defs.get_edit_history(s->absNodePath()).size());

        // Check that calendar is in sync with clock attribute after the alter
        {
            BOOST_CHECK_MESSAGE(s->calendar().hybrid() == s->clockAttr()->hybrid(),
                                "Calendar and Clock attribute must be in sync after alter");
            BOOST_CHECK_MESSAGE(s->calendar().hybrid() == false,
                                "expected calendar to be re-initialised to be real after alter");
        }
    }

    { // Change clock date
      // =====================================================================================================
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_DATE, "12.12.2012", "")));
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE((v->day() == 12 && v->month() == 12 && v->year() == 2012),
                            "expected clock date to be 12.12.2012 but found " << v->toString());
        BOOST_CHECK_MESSAGE(defs.get_edit_history(s->absNodePath()).size() == 3,
                            "expected edit_history of 3 to be added but found "
                                << defs.get_edit_history(s->absNodePath()).size());

        // Check that calendar is updated after alter
        {
            BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == 12, "Calendar should be updated after re-queued");
            BOOST_CHECK_MESSAGE(s->calendar().month() == 12, "Calendar should be updated after re-queued");
            BOOST_CHECK_MESSAGE(s->calendar().year() == 2012, "Calendar should be updated after re-queued");
        }
    }

    { // Change clock gain
      // =====================================================================================================
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs,
            Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::CLOCK_GAIN, "86400", ""))); // add 24 hours in seconds
        clock_ptr v = s->clockAttr();
        BOOST_CHECK_MESSAGE(v && v->gain() == 86400, "expected clock gain to be 3333 but found " << v->gain());
        BOOST_CHECK_MESSAGE(defs.get_edit_history(s->absNodePath()).size() == 4,
                            "expected edit_history of 4 to be added but found "
                                << defs.get_edit_history(s->absNodePath()).size());

        // Check that calendar is updated after the alter
        {
            BOOST_CHECK_MESSAGE(s->calendar().day_of_month() == 13, "Calendar should be updated after re-queued");
            BOOST_CHECK_MESSAGE(s->calendar().month() == 12, "Calendar should be updated after re-queued");
            BOOST_CHECK_MESSAGE(s->calendar().year() == 2012, "Calendar should be updated after re-queued");
        }
    }

    // test add, the deleting of a specific attribute
    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DATE, "12.12.2010")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DAY, "sunday")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TIME, "23:00")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TODAY, "23:00")));
        BOOST_CHECK_MESSAGE(task->dates().size() == 1, "expected 1 date to be added but found " << s->dates().size());
        BOOST_CHECK_MESSAGE(task->days().size() == 1, "expected 1 day to be added but found " << s->days().size());
        BOOST_CHECK_MESSAGE(task->timeVec().size() == 1,
                            "expected 1 time to be added but found " << s->timeVec().size());
        BOOST_CHECK_MESSAGE(task->todayVec().size() == 1,
                            "expected 1 today attr, to be added but found " << s->todayVec().size());
        BOOST_CHECK_MESSAGE(defs.get_edit_history(task->absNodePath()).size() == 4,
                            "expected edit_history of 4 to be added but found "
                                << defs.get_edit_history(task->absNodePath()).size());
    }
    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_DATE, "12.12.2010")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_DAY, "sunday")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TIME, "23:00")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TODAY, "23:00")));
        BOOST_CHECK_MESSAGE(task->dates().size() == 0, "expected 0 dates,   but found " << s->dates().size());
        BOOST_CHECK_MESSAGE(task->days().size() == 0, "expected 0 day       but found " << s->days().size());
        BOOST_CHECK_MESSAGE(task->timeVec().size() == 0, "expected 0 time   but found " << s->timeVec().size());
        BOOST_CHECK_MESSAGE(task->todayVec().size() == 0, "expected 0 today but found " << s->todayVec().size());
        BOOST_CHECK_MESSAGE(defs.get_edit_history(task->absNodePath()).size() == 8,
                            "expected edit_history of 8 to be added but found "
                                << defs.get_edit_history(task->absNodePath()).size());
    }

    { // test delete all
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DATE, "12.12.2010")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DATE, "12.*.2010")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DATE, "8.*.2010")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DAY, "sunday")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DAY, "monday")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_DAY, "tuesday")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TIME, "09:00")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TIME, "22:00")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TIME, "23:00")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TODAY, "02:00")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TODAY, "03:00")));
        BOOST_CHECK_MESSAGE(defs.get_edit_history(task->absNodePath()).size() == 10,
                            "expected edit_history of 10 to be added but found "
                                << defs.get_edit_history(task->absNodePath()).size());

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_DATE)));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_DAY)));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TIME)));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TODAY)));
        BOOST_CHECK_MESSAGE(task->dates().size() == 0, "expected 0 dates,   but found " << s->dates().size());
        BOOST_CHECK_MESSAGE(task->days().size() == 0, "expected 0 day       but found " << s->days().size());
        BOOST_CHECK_MESSAGE(task->timeVec().size() == 0, "expected 0 time   but found " << s->timeVec().size());
        BOOST_CHECK_MESSAGE(task->todayVec().size() == 0, "expected 0 today but found " << s->todayVec().size());

        /// Edit history should be truncated to max of 20
        BOOST_CHECK_MESSAGE(defs.get_edit_history(task->absNodePath()).size() == 10,
                            "expected edit_history to be truncated to 10, but found "
                                << defs.get_edit_history(task->absNodePath()).size());
    }

    { // test add variables
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_VARIABLE, "FRED1", "_val_")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_VARIABLE, "FRED2", "_val_")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_VARIABLE, "FRED3", "_val_")));
        BOOST_CHECK_MESSAGE(s->variables().size() == 3, "expected 3 variable but found " << s->variables().size());

        // test delete variables
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_VARIABLE, "FRED1")));
        BOOST_CHECK_MESSAGE(s->variables().size() == 2, "expected 2 variable but found " << s->variables().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_VARIABLE)));
        BOOST_CHECK_MESSAGE(s->variables().size() == 0, "expected 0 variable but found " << s->variables().size());

        // test change variable
        s->add_variable("FRED1", "BILL");
        {
            TestHelper::invokeRequest(&defs,
                                      Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::VARIABLE, "FRED1", "BILL1")));
            const Variable& v = s->findVariable("FRED1");
            BOOST_CHECK_MESSAGE(!v.empty() && v.value() == "BILL1",
                                "expected to find variable FRED1, with value BILL1");
        }
        {
            TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::VARIABLE, "FRED1")));
            const Variable& v = s->findVariable("FRED1");
            BOOST_CHECK_MESSAGE(!v.empty() && v.value() == "", "expected to find variable FRED1, with empty value");
        }
    }

    { // test add variable to multiple nodes
        auto nodes = ecf::get_all_nodes(defs);
        std::vector<std::string> paths;
        for (auto& node : nodes) {
            paths.push_back(node->absNodePath());
        }
        BOOST_CHECK_MESSAGE(paths.size() >= 2, "expected at least 2 nodes");

        for (auto& node : nodes) {
            if (node->variables().size() > 0) {
                TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(node->absNodePath(), AlterCmd::DEL_VARIABLE)));
            }
        }

        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(paths, AlterCmd::ADD_VARIABLE, "FRED1", "_val_")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(paths, AlterCmd::ADD_VARIABLE, "FRED2", "_val_")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(paths, AlterCmd::ADD_VARIABLE, "FRED3", "_val_")));
        for (auto& node : nodes) {
            BOOST_CHECK_MESSAGE(node->variables().size() == 3,
                                "expected 3 variable but found " << node->variables().size());
        }

        // test change variable
        {
            TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(paths, AlterCmd::VARIABLE, "FRED1", "BILL1")));
            for (size_t i = 0; i < nodes.size(); i++) {
                const Variable& v = s->findVariable("FRED1");
                BOOST_CHECK_MESSAGE(!v.empty() && v.value() == "BILL1",
                                    "expected to find variable FRED1, with value BILL1");
            }
        }

        // test delete variables
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(paths, AlterCmd::DEL_VARIABLE, "FRED1")));
        for (auto& all_node : nodes) {
            BOOST_CHECK_MESSAGE(all_node->variables().size() == 2,
                                "expected 2 variable but found " << all_node->variables().size());
        }

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(paths, AlterCmd::DEL_VARIABLE)));
        for (auto& all_node : nodes) {
            BOOST_CHECK_MESSAGE(all_node->variables().size() == 0,
                                "expected 0 variable but found " << all_node->variables().size());
        }
    }

    { // test add event
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_EVENT, "first", "set")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_EVENT, "second", "set")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_EVENT, "third", "clear")));
        BOOST_CHECK_MESSAGE(s->events().size() == 3, "expected 3  but found " << s->events().size());

        {
            const auto& first = s->findEventByNameOrNumber("first");
            BOOST_CHECK_EQUAL(first.name(), "first");
            BOOST_CHECK_EQUAL(first.value(), true);
        }
        {
            const auto& second = s->findEventByNameOrNumber("second");
            BOOST_CHECK_EQUAL(second.name(), "second");
            BOOST_CHECK_EQUAL(second.value(), true);
        }
        {
            const auto& third = s->findEventByNameOrNumber("third");
            BOOST_CHECK_EQUAL(third.name(), "third");
            BOOST_CHECK_EQUAL(third.value(), false);
        }

        // test delete event
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_EVENT, "first")));
        BOOST_CHECK_MESSAGE(s->events().size() == 2, "expected 2  but found " << s->events().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_EVENT)));
        BOOST_CHECK_MESSAGE(s->events().size() == 0, "expected 0  but found " << s->events().size());

        // test change event
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_EVENT, "some_event", "clear")));
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_EVENT, "another_event", "clear")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::EVENT, "some_event", Event::SET())));
        {
            const Event& v = s->findEventByNameOrNumber("some_event");
            BOOST_CHECK_MESSAGE(v.value() == 1, "expected to find  event with value set");
        }

        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::EVENT, "some_event", Event::CLEAR())));
        {
            const Event& v = s->findEventByNameOrNumber("some_event");
            BOOST_CHECK_MESSAGE(!v.empty() && v.value() == 0, "expected to find  event with value cleared");
        }

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::EVENT, "some_event", "")));
        {
            const Event& v = s->findEventByNameOrNumber("some_event");
            BOOST_CHECK_MESSAGE(v.value() == 1, "expected to find  event with value set");
        }
    }

    { // test add meter
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_METER, "first", "0,100,100")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_METER, "second", "-10,10,5")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_METER, "third", "0,50,0")));
        BOOST_CHECK_MESSAGE(s->meters().size() == 3, "expected 3  but found " << s->meters().size());

        {
            const auto& first = s->findMeter("first");
            BOOST_CHECK_EQUAL(first.name(), "first");
            BOOST_CHECK_EQUAL(first.min(), 0);
            BOOST_CHECK_EQUAL(first.max(), 100);
            BOOST_CHECK_EQUAL(first.value(), 100);
        }
        {
            const auto& second = s->findMeter("second");
            BOOST_CHECK_EQUAL(second.name(), "second");
            BOOST_CHECK_EQUAL(second.min(), -10);
            BOOST_CHECK_EQUAL(second.max(), 10);
            BOOST_CHECK_EQUAL(second.value(), 5);
        }
        {
            const auto& third = s->findMeter("third");
            BOOST_CHECK_EQUAL(third.name(), "third");
            BOOST_CHECK_EQUAL(third.min(), 0);
            BOOST_CHECK_EQUAL(third.max(), 50);
            BOOST_CHECK_EQUAL(third.value(), 0);
        }

        // test delete meter
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_METER, "first")));
        BOOST_CHECK_MESSAGE(s->meters().size() == 2, "expected 2  but found " << s->meters().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_METER)));
        BOOST_CHECK_MESSAGE(s->meters().size() == 0, "expected 0 meters but found " << s->meters().size());

        // test change meter value
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_METER, "meter", "0,100,100")));
        BOOST_CHECK_MESSAGE(s->meters().size() == 1, "expected 1 meter but found " << s->meters().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::METER, "meter", "10")));
        const Meter& v = s->findMeter("meter");
        BOOST_CHECK_MESSAGE(v.value() == 10, "expected to find meter with value 10");
    }

    { // test add label
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LABEL, "label", "labelValue")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LABEL, "label1", "labelValue")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LABEL, "label2", "labelValue")));
        BOOST_CHECK_MESSAGE(s->labels().size() == 3, "expected 3  but found " << s->labels().size());

        // test delete label
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LABEL, "label")));
        BOOST_CHECK_MESSAGE(s->labels().size() == 2, "expected 2  but found " << s->labels().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LABEL)));
        BOOST_CHECK_MESSAGE(s->labels().size() == 0, "expected 0  but found " << s->labels().size());

        // test change label value
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LABEL, "label", "labelValue")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::LABEL, "label", "--fred--")));
        std::string label_value;
        BOOST_CHECK_MESSAGE(s->getLabelNewValue("label", label_value), "Expected to find label");
        BOOST_CHECK_MESSAGE(label_value == "--fred--", "expected to find label with value --fred--");

        // change label to be empty, ECFLOW-648
        label_value.clear();
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::LABEL, "label", "")));
        BOOST_CHECK_MESSAGE(s->getLabelNewValue("label", label_value), "Expected to find label");
        BOOST_CHECK_MESSAGE(label_value.empty(), "expected to find label with empty value");
    }

    { // test add Trigger
        TestStateChanged changed(s);
        task->add_trigger("t1 == complete");
        BOOST_CHECK_MESSAGE(task->get_trigger(), "expected  trigger to be added");

        // test delete trigger
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TRIGGER)));
        BOOST_CHECK_MESSAGE(!task->get_trigger(), "expected  trigger to be deleted");

        // test change trigger expression
        task->add_trigger("t1 == complete");
        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::TRIGGER, "x == complete", "")));

        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::TRIGGER, "t2 == complete", "")));
        BOOST_CHECK_MESSAGE(task->triggerExpression() == "trigger t2 == complete",
                            "expected trigger to be changed found " << task->triggerExpression());
    }

    { // test add complete expression
        TestStateChanged changed(s);
        task->add_complete("t1 == complete");
        BOOST_CHECK_MESSAGE(task->get_complete(), "expected complete to be added");

        // test delete complete
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_COMPLETE)));
        BOOST_CHECK_MESSAGE(!task->get_complete(), "expected complete to be deleted");

        // test change complete expression
        task->add_complete("t1 == complete");
        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::COMPLETE, "x == complete", "")));

        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::COMPLETE, "t2 == complete", "")));
        BOOST_CHECK_MESSAGE(task->completeExpression() == "complete t2 == complete",
                            "expected complete expression to be changed found " << task->completeExpression());
    }

    { // test add limit
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LIMIT, "limit", "10")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LIMIT, "limit1", "10")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LIMIT, "limit2", "10")));
        BOOST_CHECK_MESSAGE(s->limits().size() == 3, "expected 3  but found " << s->limits().size());

        // test delete limit
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LIMIT, "limit2")));
        BOOST_CHECK_MESSAGE(s->limits().size() == 2, "expected 2  but found " << s->limits().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LIMIT)));
        BOOST_CHECK_MESSAGE(s->limits().size() == 0, "expected 0  but found " << s->limits().size());

        // test change limit max value
        s->addLimit(Limit("limit", 10));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::LIMIT_MAX, "limit", "90")));
        limit_ptr v = s->find_limit("limit");
        BOOST_CHECK_MESSAGE(v.get() && v->theLimit() == 90, "expected to find limit with max value of 90");

        // test change limit value
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::LIMIT_VAL, "limit", "33")));
        BOOST_CHECK_MESSAGE(v.get() && v->value() == 33, "expected to find limit with value of 33");

        // Test delete limit path
        std::set<std::string> paths;
        paths.insert("made_up_path");
        Limit limit_path("limit_name", 10);
        limit_path.set_paths(paths);

        s->addLimit(limit_path);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LIMIT_PATH, "limit_name", "made_up_path")));
        limit_ptr lm = s->find_limit("limit_name");
        BOOST_CHECK_MESSAGE(lm.get() && lm->paths().empty(), "Expected no paths but found " << lm->paths().size());
    }

    { // test add in-limit
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "limit_name")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "limit_name1", "11")));
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/path/to/limit:limit_name2")));
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/path/to/limit:limit_name3", "10")));
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/path/to/limit:limitA", "10")));
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/path/to/limit/a:limitA", "10")));
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/path/to/limit/aa:limitA", "10")));
        BOOST_CHECK_MESSAGE(s->inlimits().size() == 7, "expected 7  but found " << s->inlimits().size());

        // test delete in-limit
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "limit_name")));
        BOOST_CHECK_MESSAGE(s->inlimits().size() == 6, "expected 6 but found " << s->inlimits().size());
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "/path/to/limit:limitA")));
        BOOST_CHECK_MESSAGE(s->inlimits().size() == 5, "expected 5 but found " << s->inlimits().size());
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "/path/to/limit/a:limitA")));
        BOOST_CHECK_MESSAGE(s->inlimits().size() == 4, "expected 4 but found " << s->inlimits().size());
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "/path/to/limit/aa:limitA")));
        BOOST_CHECK_MESSAGE(s->inlimits().size() == 3, "expected 3 but found " << s->inlimits().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT)));
        BOOST_CHECK_MESSAGE(s->inlimits().size() == 0, "expected 0  but found " << s->inlimits().size());
    }

    { // test add repeat
        TestStateChanged changed(s);
        s->addRepeat(RepeatDate("YMD", 20090916, 20090930, 1));
        BOOST_CHECK_MESSAGE(!s->repeat().empty(), "expected repeat to be added");

        // test delete repeat
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT)));
        BOOST_CHECK_MESSAGE(s->repeat().empty(), "expected repeat to be deleted");

        // test change repeat value
        s->addRepeat(RepeatDate("YMD", 20090916, 20090930, 1));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "20090917", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "20090917",
                            "expected 20090917 but found " << s->repeat().valueAsString());
    }
    {
        s->deleteRepeat();
        TestStateChanged changed(s);
        s->addRepeat(RepeatDateList("YMD", {20090916, 20090930}));
        BOOST_CHECK_MESSAGE(!s->repeat().empty(), "expected repeat to be added");

        // test delete repeat
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT)));
        BOOST_CHECK_MESSAGE(s->repeat().empty(), "expected repeat to be deleted");

        // test change repeat value, the changed value *MUST* correspond to one of the existing values
        s->addRepeat(RepeatDateList("YMD", {20090916, 20090930, 20190930}));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "20090930", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "20090930",
                            "expected 20090930 but found " << s->repeat().valueAsString());
    }
    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT))); // delete previous repeat

        std::vector<std::string> stringList;
        stringList.reserve(3);
        stringList.emplace_back("a");
        stringList.emplace_back("b");
        stringList.emplace_back("c");

        s->addRepeat(RepeatEnumerated("AEnum", stringList));
        BOOST_CHECK_MESSAGE(!s->repeat().empty(), "expected repeat to be added");

        // test delete repeat
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT)));
        BOOST_CHECK_MESSAGE(s->repeat().empty(), "expected repeat to be deleted");

        // test change repeat value
        s->addRepeat(RepeatEnumerated("AEnum", stringList));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "1", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "b",
                            "expected 'b' but found " << s->repeat().valueAsString());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "c", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "c",
                            "expected 'c' but found " << s->repeat().valueAsString());
    }
    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT))); // delete previous repeat

        std::vector<std::string> stringList;
        stringList.reserve(3);
        stringList.emplace_back("a");
        stringList.emplace_back("b");
        stringList.emplace_back("c");

        s->addRepeat(RepeatString("RepeatString", stringList));
        BOOST_CHECK_MESSAGE(!s->repeat().empty(), "expected repeat to be added");

        // test delete repeat
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT)));
        BOOST_CHECK_MESSAGE(s->repeat().empty(), "expected repeat to be deleted");

        // test change repeat value
        s->addRepeat(RepeatString("RepeatString", stringList));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "1", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "b",
                            "expected 'b' but found " << s->repeat().valueAsString());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "c", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "c",
                            "expected 'c' but found " << s->repeat().valueAsString());
    }

    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT))); // delete previous repeat

        std::vector<std::string> stringList;
        stringList.reserve(3);
        stringList.emplace_back("a");
        stringList.emplace_back("b");
        stringList.emplace_back("c");

        s->addRepeat(RepeatInteger("rep", 0, 100, 1));
        BOOST_CHECK_MESSAGE(!s->repeat().empty(), "expected repeat to be added");

        // test delete repeat
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_REPEAT)));
        BOOST_CHECK_MESSAGE(s->repeat().empty(), "expected repeat to be deleted");

        // test change repeat value
        s->addRepeat(RepeatInteger("rep", 0, 100, 1));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::REPEAT, "22", "")));
        BOOST_CHECK_MESSAGE(s->repeat().valueAsString() == "22",
                            "expected '22' but found " << s->repeat().valueAsString());
    }

    { // add cron
        TestStateChanged changed(s);
        ecf::CronAttr cronAttr;
        ecf::TimeSlot start(0, 0);
        ecf::TimeSlot finish(10, 0);
        ecf::TimeSlot incr(0, 5);
        std::vector<int> weekdays;
        for (int i = 0; i < 7; ++i) {
            weekdays.push_back(i);
        }
        std::vector<int> daysOfMonth;
        for (int i = 1; i < 32; ++i) {
            daysOfMonth.push_back(i);
        }
        std::vector<int> months;
        for (int i = 1; i < 13; ++i) {
            months.push_back(i);
        }
        cronAttr.addTimeSeries(start, finish, incr);
        cronAttr.addWeekDays(weekdays);
        cronAttr.addDaysOfMonth(daysOfMonth);
        cronAttr.addMonths(months);
        task->addCron(cronAttr);

        BOOST_CHECK_MESSAGE(task->crons().size() == 1, "expected cron to be added");

        // test delete cron
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_CRON)));
        BOOST_CHECK_MESSAGE(task->crons().size() == 0, "expected cron to be delete");
    }

    { // test suite changed
        TestStateChanged changed(s);

        // test add zombie
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_ZOMBIE, "user:fob:init:300")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_ZOMBIE, "path:fob:init:300")));
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_ZOMBIE, "ecf:fob:init:300")));
        BOOST_CHECK_MESSAGE(s->zombies().size() == 3, "expected 3  but found " << s->zombies().size());

        // test delete zombie
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_ZOMBIE, "ecf")));
        BOOST_CHECK_MESSAGE(s->zombies().size() == 2, "expected 2  but found " << s->zombies().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_ZOMBIE, "path")));
        BOOST_CHECK_MESSAGE(s->zombies().size() == 1, "expected 1  but found " << s->zombies().size());
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_ZOMBIE, "user")));
        BOOST_CHECK_MESSAGE(s->zombies().size() == 0, "expected 0  but found " << s->zombies().size());
    }

    { // free password
        TestStateChanged changed(s);
        std::string returnedValue;
        BOOST_CHECK_MESSAGE(!task->findVariableValue(ecf::environment::ECF_PASS, returnedValue),
                            "Expected no variable of name ECF_PASS");

        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(task->absNodePath(),
                                                       AlterCmd::ADD_VARIABLE,
                                                       ecf::environment::ECF_PASS,
                                                       Submittable::FREE_JOBS_PASSWORD())));

        BOOST_CHECK_MESSAGE(task->findVariableValue(ecf::environment::ECF_PASS, returnedValue),
                            "Expected to find variable ECF_PASS on the task");
        BOOST_CHECK_MESSAGE(returnedValue == Submittable::FREE_JOBS_PASSWORD(),
                            "Expected variable value of name " << Submittable::FREE_JOBS_PASSWORD() << " but found "
                                                               << returnedValue);
    }

    {
        // test set and clear flags
        // Note: we cannot really test Flag::Message clear, since that act of clearing, sets the message
        std::vector<Flag::Type> flag_list = Flag::list();
        for (auto& i : flag_list) {
            // When any user command(including setting flags) invoked, we set Flag::MESSAGE on the defs.
            // Hence setting flag Flag::MESSAGE has no effect. Likewise clearing has no affect since it get set
            if (i == Flag::MESSAGE) {
                continue;
            }

            TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), i, true)));
            BOOST_CHECK_MESSAGE(s->get_flag().is_set(i), "Expected flag " << i << " to be set ");

            TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), i, false)));
            BOOST_CHECK_MESSAGE(!s->get_flag().is_set(i), "Expected flag " << i << " to be clear ");
        }
    }

    BOOST_CHECK_MESSAGE(defs.get_edit_history(s->absNodePath()).size() == 10,
                        "expected edit_history to be truncated to 10, but found "
                            << defs.get_edit_history(s->absNodePath()).size());

    {
        // clear edit history
        TestHelper::invokeRequest(&defs, Cmd_ptr(new PathsCmd(PathsCmd::EDIT_HISTORY, "clear")), false);
        BOOST_CHECK_MESSAGE(defs.get_edit_history().size() == 0,
                            "expected edit_history to be cleared but found" << defs.get_edit_history().size());
    }

    { // Change suite def status
      // =====================================================================================================
        TestStateChanged changed(s);
        std::vector<std::string> dstates = DState::allStates();
        for (const auto& dstate : dstates) {
            TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEFSTATUS, dstate)));
        }
        // reset back to suspended
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEFSTATUS, "suspended")));
    }

    // ================================ LATE ==================================================================
    { // test add late
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LATE, "late -s 10:10 -a 23:10 -c +23:10")));
        BOOST_CHECK_MESSAGE(s->get_late(), "expected late to be added");

        // test change late
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::LATE, "late -s 10:10")));
        BOOST_CHECK_MESSAGE(s->get_late() && s->get_late()->toString() == "late -s +10:10",
                            "expected 'late -s 10:10' but found " << s->get_late()->toString());

        // test delete variable
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LATE)));
        BOOST_CHECK_MESSAGE(!s->get_late(), "expected late to be deleted");
    }
    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LATE, "-s 10:10 -a 23:10 -c +23:10")));
        BOOST_CHECK_MESSAGE(s->get_late(), "expected late to be added");

        // test change late
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::LATE, "-s 10:10 -a 12:00")));
        BOOST_CHECK_MESSAGE(s->get_late() && s->get_late()->toString() == "late -s +10:10 -a 12:00",
                            "expected 'late -s +10:10 -a 12:00' but found " << s->get_late()->toString());

        // test delete variable
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_LATE)));
        BOOST_CHECK_MESSAGE(!s->get_late(), "expected late to be deleted");
    }

    // ================================ TIME ==================================================================
    {
        // test add time
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TIME, "+23:10")));
        BOOST_CHECK_MESSAGE(task->timeVec().size() == 1, "expected 1 time   but found " << task->timeVec().size());

        // test change time
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::TIME, "+23:10", "10:10")));
        BOOST_CHECK_MESSAGE(task->timeVec()[0].toString() == "time 10:10",
                            "expected 'time 10:10' but found " << task->timeVec()[0].toString());

        // test delete time
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TIME)));
        BOOST_CHECK_MESSAGE(task->timeVec().size() == 0, "expected 0 time but found " << task->timeVec().size());
    }

    // ================================ TODAY ==================================================================
    {
        // test add today
        TestStateChanged changed(s);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::ADD_TODAY, "+10:10 23:00 00:01")));
        BOOST_CHECK_MESSAGE(task->todayVec().size() == 1, "expected 1 today but found " << task->todayVec().size());

        // test change today
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::TODAY, "+10:10 23:00 00:01", "+10:10")));
        BOOST_CHECK_MESSAGE(task->todayVec()[0].toString() == "today +10:10",
                            "expected 'today +10:10' but found " << task->todayVec()[0].toString());

        // test delete today
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(task->absNodePath(), AlterCmd::DEL_TODAY)));
        BOOST_CHECK_MESSAGE(task->todayVec().size() == 0, "expected 0 time but found " << task->todayVec().size());
    }

    // ================================ Generic ==================================================================
    // Cannot add generic via Alter
    {
        s->add_generic(GenericAttr("a"));
        s->add_generic(GenericAttr("b"));
        s->add_generic(GenericAttr("3"));
        BOOST_CHECK_MESSAGE(s->generics().size() == 3, "Expected 3 generics but found " << s->generics().size());

        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_GENERIC, "a")));
        BOOST_CHECK_MESSAGE(s->generics().size() == 2, "Expected 2 generics but found " << s->generics().size());

        // test delete variable
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_GENERIC)));
        BOOST_CHECK_MESSAGE(s->generics().size() == 0, "Expected no generics but found " << s->generics().size());
    }
}

void add_sortable_attributes(Node* node) {
    node->add_variable("varz", "-");
    node->add_variable("vary", "-");
    node->add_variable("vara", "-");
    node->addEvent(Event("zevent"));
    node->addEvent(Event("aevent"));
    node->addEvent(Event(1));
    node->addEvent(Event(2));
    node->addMeter(Meter("zmeter", 1, 100));
    node->addMeter(Meter("ameter", 1, 100));
    node->addLabel(Label("zlabel", "-"));
    node->addLabel(Label("alabel", "-"));
    node->addLimit(Limit("zlimit", 10));
    node->addLimit(Limit("ylimit", 10));
    node->addLimit(Limit("xlimit", 10));
}
void add_sorted_attributes(Node* node) {
    node->add_variable("vara", "-");
    node->add_variable("vary", "-");
    node->add_variable("varz", "-");
    node->addEvent(Event(1));
    node->addEvent(Event(2));
    node->addEvent(Event("aevent"));
    node->addEvent(Event("zevent"));
    node->addMeter(Meter("ameter", 1, 100));
    node->addMeter(Meter("zmeter", 1, 100));
    node->addLabel(Label("alabel", "-"));
    node->addLabel(Label("zlabel", "-"));
    node->addLimit(Limit("xlimit", 10));
    node->addLimit(Limit("ylimit", 10));
    node->addLimit(Limit("zlimit", 10));
}

BOOST_AUTO_TEST_CASE(test_alter_sort_attributes) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    defs.server_state().add_or_update_user_variables("z", "z");
    defs.server_state().add_or_update_user_variables("y", "y");
    defs.server_state().add_or_update_user_variables("x", "x");
    suite_ptr s = defs.add_suite("suite");
    add_sortable_attributes(s.get());
    family_ptr f1 = s->add_family("f1");
    add_sortable_attributes(f1.get());
    task_ptr t1 = f1->add_task("t1");
    add_sortable_attributes(t1.get());

    Defs sorted_defs;
    sorted_defs.flag().set(ecf::Flag::MESSAGE); // take into account alter
    sorted_defs.server_state().add_or_update_user_variables("x", "x");
    sorted_defs.server_state().add_or_update_user_variables("y", "y");
    sorted_defs.server_state().add_or_update_user_variables("z", "z");
    suite_ptr ss = sorted_defs.add_suite("suite");
    add_sorted_attributes(ss.get());
    family_ptr sf1 = ss->add_family("f1");
    add_sorted_attributes(sf1.get());
    task_ptr st1 = sf1->add_task("t1");
    add_sorted_attributes(st1.get());
    sorted_defs.sort_attributes(ecf::Attr::VARIABLE, false /*recursive*/); // just sort the server variables

    {
        TestDefsStateChanged chenged(&defs);
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", "event", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", "meter", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", "label", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", "limit", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/", "variable", "recursive")));
        DebugEquality debug_equality; // only as affect in DEBUG build
        BOOST_CHECK_MESSAGE(defs == sorted_defs,
                            "Sort failed expected\n"
                                << ecf::as_string(sorted_defs, PrintStyle::DEFS) << "\nbut found\n"
                                << ecf::as_string(defs, PrintStyle::DEFS));
    }
}

BOOST_AUTO_TEST_CASE(test_alter_sort_attributes_for_task) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    add_sortable_attributes(s.get());
    family_ptr f1 = s->add_family("f1");
    add_sortable_attributes(f1.get());
    task_ptr t1 = f1->add_task("t1");
    add_sortable_attributes(t1.get());

    Defs sorted_defs; // sorted_defs.flag().set(ecf::Flag::MESSAGE); // take into account alter
    suite_ptr ss = sorted_defs.add_suite("suite");
    add_sortable_attributes(ss.get());
    family_ptr sf1 = ss->add_family("f1");
    add_sortable_attributes(sf1.get());
    task_ptr st1 = sf1->add_task("t1");
    add_sorted_attributes(st1.get());
    st1->get_flag().set(ecf::Flag::MESSAGE);
    {
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), "event", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), "meter", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), "label", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), "limit", "recursive")));
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), "variable", "recursive")));
        DebugEquality debug_equality; // only as affect in DEBUG build
        BOOST_CHECK_MESSAGE(defs == sorted_defs,
                            "Sort failed expected\n"
                                << ecf::as_string(sorted_defs, PrintStyle::DEFS) << "\nbut found\n"
                                << ecf::as_string(defs, PrintStyle::DEFS));
    }
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_errors) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    s->add_task("t1");

    { // test add variables
        TestStateChanged changed(s);
        TestHelper::invokeRequest(&defs,
                                  Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_VARIABLE, "FRED1", "_val_")));
        BOOST_CHECK_MESSAGE(s->variables().size() == 1, "expected 1 variable but found " << s->variables().size());

        // test delete variables, with a non existent path
        TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd("/idont/exist", AlterCmd::DEL_VARIABLE, "FRED1")));

        // ECFLOW-380 test change read only server variables
        TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::ADD_VARIABLE, "ECF_HOST", "a")));
        TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::ADD_VARIABLE, "ECF_PORT", "a")));
        TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::ADD_VARIABLE, "ECF_PID", "a")));
        TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::ADD_VARIABLE, "ECF_VERSION", "a")));
        TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd("/", AlterCmd::ADD_VARIABLE, "ECF_LISTS", "a")));

        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LIMIT, "limit"))); // no limit value
        TestHelper::invokeFailureRequest(
            &defs,
            Cmd_ptr(new AlterCmd(
                s->absNodePath(), AlterCmd::ADD_LIMIT, "limit", "xx"))); // value not convertible to integer
        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LIMIT, ".1", "10"))); // not a valid name

        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, ""))); // no inlimit value
        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/limit"))); // limit path, but no name
        TestHelper::invokeFailureRequest(&defs,
                                         Cmd_ptr(new AlterCmd(s->absNodePath(),
                                                              AlterCmd::ADD_INLIMIT,
                                                              "/path/tolimit:limit",
                                                              "xx"))); // tokens must be convertible to an integer

        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_INLIMIT, "/path/tolimit:limit", "1")));
        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "/path/tolimit"))); // no limit name
        TestHelper::invokeFailureRequest(
            &defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "/path/tolimit:"))); // no limit name
        TestHelper::invokeFailureRequest(
            &defs,
            Cmd_ptr(
                new AlterCmd(s->absNodePath(), AlterCmd::DEL_INLIMIT, "/path/tolimit:12 34"))); // invalid limit name

        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LABEL, "label", "1")));
        TestHelper::invokeFailureRequest(
            &defs,
            Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_LABEL, "label", "value"))); // duplicate label name
    }

    /// Destroy singleton's to avoid valgrind from complaining
    System::destroy();
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_defstatus_validation) {
    ECF_NAME_THIS_TEST();

    // Note: this exercises the string based constructor, which is the one that validates the given state.
    // The enumeration based constructor used elsewhere in this file bypasses the validation.

    const std::vector<std::string> paths{"/suite/t1"};

    // Every state considered valid by DState must be accepted.
    for (const auto& state : DState::allStates()) {
        BOOST_REQUIRE_NO_THROW(AlterCmd(paths, "change", "defstatus", state, ""));
    }

    // An invalid state must be rejected, and the diagnostic must advertise the whole accepted set.
    // A diagnostic that lists fewer states than the validation accepts leads users to believe that
    // the missing ones are rejected.
    try {
        AlterCmd(paths, "change", "defstatus", "not-a-state", "");
        BOOST_FAIL("Expected 'alter change defstatus not-a-state' to be rejected");
    }
    catch (const std::exception& e) {
        const std::string diagnostic = e.what();
        for (const auto& state : DState::allStates()) {
            BOOST_CHECK_MESSAGE(diagnostic.find(state) != std::string::npos,
                                "Expected the diagnostic to mention the accepted state '"
                                    << state << "', but found: " << diagnostic);
        }
    }

    /// Destroy singleton's to avoid valgrind from complaining
    System::destroy();
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_add_aviso_only_on_task) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s  = defs.add_suite("suite");
    family_ptr f = s->add_family("f");
    task_ptr t   = f->add_task("t");

    const std::string value = R"(--listener '{ "event": "mars" }')";

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::ADD_AVISO, "A", value)));
    BOOST_CHECK_EQUAL(t->avisos().size(), 1u);

    // An Aviso attribute is only allowed on a task (or an alias)
    TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd(f->absNodePath(), AlterCmd::ADD_AVISO, "A", value)));
    TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd(s->absNodePath(), AlterCmd::ADD_AVISO, "A", value)));
    BOOST_CHECK(f->avisos().empty());
    BOOST_CHECK(s->avisos().empty());
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_add_aviso_and_mirror_not_on_the_same_node) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    task_ptr t1 = s->add_task("t1");
    task_ptr t2 = s->add_task("t2");

    const std::string aviso  = R"(--listener '{ "event": "mars" }')";
    const std::string mirror = "--remote_path /s/t";

    // An Aviso attribute is not allowed on a node with a Mirror attribute, and vice versa
    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), AlterCmd::ADD_MIRROR, "M", mirror)));
    TestHelper::invokeFailureRequest(&defs, Cmd_ptr(new AlterCmd(t1->absNodePath(), AlterCmd::ADD_AVISO, "A", aviso)));
    BOOST_CHECK_EQUAL(t1->mirrors().size(), 1u);
    BOOST_CHECK(t1->avisos().empty());

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t2->absNodePath(), AlterCmd::ADD_AVISO, "A", aviso)));
    TestHelper::invokeFailureRequest(&defs,
                                     Cmd_ptr(new AlterCmd(t2->absNodePath(), AlterCmd::ADD_MIRROR, "M", mirror)));
    BOOST_CHECK_EQUAL(t2->avisos().size(), 1u);
    BOOST_CHECK(t2->mirrors().empty());
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_add_aviso_starts_attribute_of_queued_task) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    s->add_variable("ECF_AVISO_URL", "http://aviso:8000");
    s->add_variable("ECF_AVISO_AUTH", "/path/to/auth");
    task_ptr t = s->add_task("t");
    defs.beginAll();
    BOOST_REQUIRE_EQUAL(t->state(), NState::QUEUED);

    // The added attribute of a queued task is started (its listener is resolved), without waiting for a requeue
    TestHelper::invokeRequest(
        &defs,
        Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::ADD_AVISO, "A", R"(--listener '{ "event": "mars" }')")));
    BOOST_REQUIRE_EQUAL(t->avisos().size(), 1u);
    BOOST_CHECK_EQUAL(t->avisos()[0].active(), R"({ "event": "mars" })");

    t->avisos()[0].finish();
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_change_aviso_sets_and_clears_repeat) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    task_ptr t  = s->add_task("t");

    const std::string listener = R"(--listener '{ "event": "mars" }')";

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::ADD_AVISO, "A", listener)));
    BOOST_REQUIRE_EQUAL(t->avisos().size(), 1u);
    BOOST_CHECK(!t->avisos()[0].repeat());

    TestHelper::invokeRequest(&defs,
                              Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::AVISO, "A", listener + " --repeat")));
    BOOST_CHECK(t->avisos()[0].repeat());

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::AVISO, "A", listener)));
    BOOST_CHECK(!t->avisos()[0].repeat());
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_change_aviso_repeat_of_active_task_applies_on_completion) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    s->add_variable("ECF_AVISO_URL", "http://aviso:8000");
    s->add_variable("ECF_AVISO_AUTH", "/path/to/auth");
    task_ptr t = s->add_task("t");

    const std::string listener = R"(--listener '{ "event": "mars" }')";

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::ADD_AVISO, "A", listener)));
    defs.beginAll();

    // The option set while the task runs is evaluated when the task completes: the task is queued again
    t->set_state(NState::SUBMITTED);
    t->set_state(NState::ACTIVE);
    TestHelper::invokeRequest(&defs,
                              Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::AVISO, "A", listener + " --repeat")));
    t->set_state(NState::COMPLETE);
    BOOST_CHECK_EQUAL(t->state(), NState::QUEUED);

    // The option cleared while the task runs is evaluated when the task completes: the task stays complete
    t->set_state(NState::SUBMITTED);
    t->set_state(NState::ACTIVE);
    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::AVISO, "A", listener)));
    t->set_state(NState::COMPLETE);
    BOOST_CHECK_EQUAL(t->state(), NState::COMPLETE);

    t->avisos()[0].finish();
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_change_aviso_repeat_of_complete_task_keeps_it_complete) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    s->add_variable("ECF_AVISO_URL", "http://aviso:8000");
    s->add_variable("ECF_AVISO_AUTH", "/path/to/auth");
    task_ptr t = s->add_task("t");

    const std::string listener = R"(--listener '{ "event": "mars" }')";

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::ADD_AVISO, "A", listener)));
    defs.beginAll();
    t->set_state(NState::SUBMITTED);
    t->set_state(NState::ACTIVE);
    t->set_state(NState::COMPLETE);
    BOOST_REQUIRE_EQUAL(t->state(), NState::COMPLETE);

    // As for a cron, the option is evaluated when the task becomes complete; a complete task stays complete
    TestHelper::invokeRequest(&defs,
                              Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::AVISO, "A", listener + " --repeat")));
    BOOST_CHECK(t->avisos()[0].repeat());
    BOOST_CHECK_EQUAL(t->state(), NState::COMPLETE);

    // The option applies at the next completion, once the task is requeued
    TestHelper::invokeRequest(&defs, Cmd_ptr(new RequeueNodeCmd(t->absNodePath())));
    BOOST_REQUIRE_EQUAL(t->state(), NState::QUEUED);
    t->set_state(NState::SUBMITTED);
    t->set_state(NState::ACTIVE);
    t->set_state(NState::COMPLETE);
    BOOST_CHECK_EQUAL(t->state(), NState::QUEUED);

    t->avisos()[0].finish();
}

BOOST_AUTO_TEST_CASE(test_alter_cmd_reload_aviso_keeps_repeat_and_revision) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    suite_ptr s = defs.add_suite("suite");
    s->add_variable("ECF_AVISO_URL", "http://aviso:8000");
    s->add_variable("ECF_AVISO_AUTH", "/path/to/auth");
    task_ptr t = s->add_task("t");

    const std::string options = R"(--listener '{ "event": "mars" }' --repeat --revision 7)";

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::ADD_AVISO, "A", options)));
    defs.beginAll();

    TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd(t->absNodePath(), AlterCmd::AVISO, "A", "reload")));
    BOOST_CHECK(t->avisos()[0].repeat());
    BOOST_CHECK_EQUAL(t->avisos()[0].revision(), 7u);

    t->avisos()[0].finish();
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
