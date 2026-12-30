// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestHelper.hpp"
#include "ecflow/base/ZombieCtrl.hpp"
#include "ecflow/base/cts/user/ReplaceNodeCmd.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

namespace {

///
/// Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct ReplaceNodeCmdLogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_replace_node_cmd.log"};
};

} // namespace

ECF_TEST_SUITE(U_Base)

///
/// The refusals of the replace command that must create no zombie, even when forced.
///
ECF_TEST_SUITE_WITH(T_ReplaceNodeCmd, ReplaceNodeCmdLogFixture)

///
/// @brief Verifies that a forced replace of the path of an active alias is refused, and leaves the alias active without
///        creating a zombie.
///
ECF_TEST_CASE(test_forced_replace_of_alias_path_is_refused_without_zombies) {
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
        ECF_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
        ECF_CHECK_EQUAL(defs.findAbsNode(alias->absNodePath()).get(), alias.get());
        ECF_CHECK_EQUAL(alias->state(), NState::ACTIVE);
    }
}

///
/// @brief Verifies that a forced replace whose definition lacks the requested path is refused, and leaves the active
///        alias in place without creating a zombie.
///
ECF_TEST_CASE(test_forced_replace_missing_from_client_definitions_is_refused_without_zombies) {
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
    ECF_REQUIRE(json.find(path) != std::string::npos);
    json.replace(json.find(path), path.size(), R"("pathToNode_": "/s/t/alias0")");
    auto cmd = std::make_shared<ReplaceNodeCmd>();
    ecf::restore_from_string(json, *cmd);
    ECF_REQUIRE_EQUAL(cmd->pathToNode(), alias->absNodePath());

    TestHelper::invokeFailureRequest(server, cmd);
    ECF_CHECK(server.zombie_ctrl().find_by_path_only(alias->absNodePath()).empty());
    ECF_CHECK_EQUAL(defs.findAbsNode(alias->absNodePath()).get(), alias.get());
    ECF_CHECK_EQUAL(alias->state(), NState::ACTIVE);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
