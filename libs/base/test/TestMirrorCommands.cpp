// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <boost/test/unit_test.hpp>

#include "MirrorTestHelper.hpp"
#include "TestHelper.hpp"
#include "ecflow/base/ZombieCtrl.hpp"
#include "ecflow/base/cts/user/EditScriptCmd.hpp"
#include "ecflow/base/cts/user/RequeueNodeCmd.hpp"
#include "ecflow/base/cts/user/RunNodeCmd.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"

using namespace ecf;

namespace {

///
/// Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct MirrorCommandsLogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_mirror_commands.log"};
};

///
/// @brief Handles a request expected to fail, and returns the error reported.
///
/// @param[in,out] server Server handling the request
/// @param[in] cmd Command of the request
/// @return The message of the error; empty, with a failed check, when the request succeeds.
///
std::string failure_of(MockServer& server, const Cmd_ptr& cmd) {
    ClientToServerRequest request;
    request.set_cmd(cmd);
    try {
        request.handleRequest(&server);
    }
    catch (const std::runtime_error& e) {
        return e.what();
    }
    BOOST_CHECK_MESSAGE(false, "Expected the request to fail");
    return {};
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Base)

///
/// The commands other than alter (run, edit script, requeue, and the zombies created by a forced replace) applied to
/// mirrored nodes; the addition and removal of mirrors are tested with the alter command, in T_AlterCmd, and the
/// replacement of mirrored nodes in U_Node/T_Replace.
///
BOOST_FIXTURE_TEST_SUITE(T_MirrorCommands, MirrorCommandsLogFixture)

BOOST_AUTO_TEST_CASE(test_mirrored_submittables_reject_local_submission) {
    ECF_NAME_THIS_TEST();

    for (bool alias_node : {false, true}) {
        Defs defs;
        auto task     = defs.add_suite("s")->add_task("t");
        node_ptr node = alias_node ? std::static_pointer_cast<Node>(task->add_alias_only()) : task;
        node->add_variable("ECF_DUMMY_TASK", "1");
        defs.beginAll();
        node->addMirror(ecf::test::make_test_mirror(node.get()));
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
    remote->addMirror(ecf::test::make_test_mirror(remote.get()));
    MockServer server(&defs);
    server.shutdown();
    const auto error = failure_of(
        server, Cmd_ptr(new RunNodeCmd(std::vector<std::string>{remote->absNodePath(), local->absNodePath()}, false)));
    BOOST_CHECK_MESSAGE(error.find("mirrored task or its alias /s/remote") != std::string::npos, error);
    BOOST_CHECK_EQUAL(remote->try_no(), 0);
    BOOST_CHECK_EQUAL(local->try_no(), 1);
}

BOOST_AUTO_TEST_CASE(test_run_into_suite_not_begun_keeps_errors_of_earlier_paths) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto begun  = defs.add_suite("begun");
    auto remote = begun->add_task("remote");
    auto local  = begun->add_task("local");
    local->add_variable("ECF_DUMMY_TASK", "1");
    begun->begin();
    remote->addMirror(ecf::test::make_test_mirror(remote.get()));
    auto waiting = defs.add_suite("waiting")->add_task("t");
    MockServer server(&defs);
    server.shutdown();

    // The request stops at the suite not begun, and reports the errors of the paths before it as well
    const auto error =
        failure_of(server,
                   Cmd_ptr(new RunNodeCmd(
                       std::vector<std::string>{
                           remote->absNodePath(), "/begun/missing", waiting->absNodePath(), local->absNodePath()},
                       false)));
    BOOST_CHECK_MESSAGE(error.find("mirrored task or its alias /begun/remote") != std::string::npos, error);
    BOOST_CHECK_MESSAGE(error.find("Could not find node at path /begun/missing") != std::string::npos, error);
    BOOST_CHECK_MESSAGE(error.find("The suite waiting must be 'begun' first") != std::string::npos, error);
    BOOST_CHECK_EQUAL(remote->try_no(), 0);
    BOOST_CHECK_EQUAL(local->try_no(), 0);
}

BOOST_AUTO_TEST_CASE(test_run_container_with_mirrored_task_reports_skipped_child) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto family = defs.add_suite("s")->add_family("f");
    auto remote = family->add_task("remote");
    auto local  = family->add_task("local");
    remote->add_variable("ECF_DUMMY_TASK", "1");
    local->add_variable("ECF_DUMMY_TASK", "1");
    defs.beginAll();
    remote->addMirror(ecf::test::make_test_mirror(remote.get()));
    MockServer server(&defs);
    server.shutdown();
    const auto error = failure_of(server, Cmd_ptr(new RunNodeCmd(family->absNodePath(), false)));
    BOOST_CHECK_MESSAGE(error.find("mirrored task or alias /s/f/remote") != std::string::npos, error);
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
    task->addMirror(ecf::test::make_test_mirror(task.get()));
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
    task->addMirror(ecf::test::make_test_mirror(task.get()));
    alias->init("local-pid");
    MockServer server(&defs);
    server.shutdown();

    TestHelper::invokeFailureRequest(server, Cmd_ptr(new RunNodeCmd(alias->absNodePath(), true, true)));
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
    BOOST_CHECK_EQUAL(alias->state(), NState::ACTIVE);
}

BOOST_AUTO_TEST_CASE(test_forced_operations_only_zombify_local_submittables) {
    ECF_NAME_THIS_TEST();

    Defs defs;
    auto suite  = defs.add_suite("s");
    auto family = suite->add_family("f");
    family->addMirror(ecf::test::make_test_mirror(family.get(), "/remote/f"));
    auto local  = family->add_task("local");
    auto remote = family->add_task("remote");
    auto alias  = remote->add_alias_only();
    remote->addMirror(ecf::test::make_test_mirror(remote.get()));
    alias->addMirror(ecf::test::make_test_mirror(alias.get(), "/remote/a"));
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
    remote->addMirror(ecf::test::make_test_mirror(remote.get()));
    local->set_state(NState::ACTIVE);
    remote->set_state(NState::ACTIVE);
    MockServer server(&defs);
    server.shutdown();
    TestHelper::invokeRequest(&server, Cmd_ptr(new RequeueNodeCmd(family->absNodePath(), RequeueNodeCmd::FORCE)));
    BOOST_CHECK(!server.zombie_ctrl().find_by_path_only(local->absNodePath()).empty());
    BOOST_CHECK(server.zombie_ctrl().find_by_path_only(remote->absNodePath()).empty());
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
