// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestHelper.hpp"
#include "ecflow/base/cts/user/BeginCmd.hpp"
#include "ecflow/base/cts/user/DeleteCmd.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/RequeueNodeCmd.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Pid.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

namespace {

///
/// Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct LogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_archive_and_restore_cmd.log"};
};

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE_WITH(T_ArchiveAndRestoreCmd, LogFixture)

///
/// @brief Verifies that archiving a suite removes its children and creates the archive file, and that a restore or a
///        begin brings the children back and deletes the file.
///
ECF_TEST_CASE(test_archive_and_restore_suite) {
    // Please note: after archive we delete the children, hence any references to child refer to a different object

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_HOME ....
    //  family f1
    //     task t1

    // We use Pid::unique_name, to allow multiple invocation of this test
    Defs theDefs;
    std::string ecf_home = File::test_data("libs/base/test", "libs/base");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_archive_and_restore_suite"));
    suite->add_family("f1")->add_task("t1");
    // cout << theDefs << "\n";

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, suite->absNodePath())));
    ECF_CHECKM(suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set");
    ECF_CHECKM(fs::exists(suite->archive_path()), {"Archive path", suite->archive_path(), " not created"});
    ECF_CHECKM(suite->children().empty(), "Children not removed");
    // cout << theDefs << "\n";

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, suite->absNodePath())));
    ECF_CHECKM(suite->get_flag().is_set(ecf::Flag::RESTORED), "Restored flag not set");
    ECF_CHECKM(!suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not *cleared");
    ECF_CHECKM(!fs::exists(suite->archive_path()), "Archived file has not been deleted after restore");
    ECF_CHECKM(!suite->children().empty(), "Children are not restored");

    // Archive again but restore via begin
    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, suite->absNodePath())));
    ECF_CHECKM(suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set");
    ECF_CHECKM(fs::exists(suite->archive_path()), {"Archive path", suite->archive_path(), " not created"});
    ECF_CHECKM(suite->children().empty(), "Children not removed");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new BeginCmd(suite->absNodePath(), true))); // nodes will be active
    ECF_CHECKM(!suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not *cleared");
    ECF_CHECKM(!suite->get_flag().is_set(ecf::Flag::RESTORED), "restored flag not *cleared");
    ECF_CHECKM(!fs::exists(suite->archive_path()), "Archived file has not been deleted after restore");
    ECF_CHECKM(!suite->children().empty(), "Children are not restored");

    // PrintStyle::setStyle(PrintStyle::MIGRATE);
    // cout << theDefs << "\n";
}

///
/// @brief Verifies that archiving a nested family removes its children and creates the archive file, and that a restore
///        or the begin of its suite brings them back.
///
ECF_TEST_CASE(test_archive_and_restore_family) {
    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_HOME ....
    //  family f1
    //     family f2
    //       family f3
    //          task t1

    Defs theDefs;
    std::string ecf_home = File::test_data("libs/base/test", "libs/base");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_archive_and_restore_family"));
    family_ptr f3   = suite->add_family("f1")->add_family("f2")->add_family("f3");
    f3->add_task("t1");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, f3->absNodePath())));
    ECF_CHECKM(f3->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set");
    ECF_CHECKM(fs::exists(f3->archive_path()), {"Archive path", f3->archive_path(), " not created"});
    ECF_CHECKM(f3->children().empty(), "Children not removed");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, f3->absNodePath())));
    ECF_CHECKM(f3->get_flag().is_set(ecf::Flag::RESTORED), "restored flag not set");
    ECF_CHECKM(!f3->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not *cleared");
    ECF_CHECKM(!fs::exists(f3->archive_path()), "Archived file has not been deleted after restore");
    ECF_CHECKM(!f3->children().empty(), "Children are not restored");

    // Archive again but restore via begin
    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, f3->absNodePath())));
    ECF_CHECKM(f3->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set");
    ECF_CHECKM(!f3->get_flag().is_set(ecf::Flag::RESTORED), "Restored flag not cleared");
    ECF_CHECKM(fs::exists(f3->archive_path()), {"Archive path", suite->archive_path(), " not created"});
    ECF_CHECKM(f3->children().empty(), "Children not removed");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new BeginCmd(suite->absNodePath(), true))); // nodes will be active
    ECF_CHECKM(!f3->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not *cleared");
    ECF_CHECKM(!f3->get_flag().is_set(ecf::Flag::RESTORED), "Restored flag not *cleared");
    ECF_CHECKM(!fs::exists(f3->archive_path()), "Archived file has not been deleted after restore");
    ECF_CHECKM(!f3->children().empty(), "Children are not restored");

    //   PrintStyle::setStyle(PrintStyle::MIGRATE);
    //   cout << theDefs << "\n";
}

///
/// @brief Verifies that the Aviso and mirror attributes of tasks keep their configuration when the family is archived
///        and restored.
///
ECF_TEST_CASE(test_archive_and_restore_keep_aviso_and_mirror) {
    Defs theDefs;
    std::string ecf_home = File::test_data("libs/base/test", "libs/base");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_archive_and_restore_keep_aviso_and_mirror"));
    family_ptr f1   = suite->add_family("f1");
    task_ptr t1     = f1->add_task("t1");
    task_ptr t2     = f1->add_task("t2");
    t1->addAviso(
        ecf::AvisoAttr{t1.get(), "A", R"({ "event": "mars" })", "http://aviso:8000", 3, "/path/to/auth", "", true});
    t2->addMirror(ecf::MirrorAttr{t2.get(), "M", "/s/t", "host", "3141", "60", true, "/path/to/auth", "", false});
    const std::string p1 = t1->absNodePath();
    const std::string p2 = t2->absNodePath();

    // The archived family keeps the attributes of its tasks, with their configuration and state
    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, f1->absNodePath())));
    ECF_REQUIREM(f1->children().empty(), "Children not removed");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, f1->absNodePath())));
    ECF_REQUIRE_EQUAL(f1->children().size(), 2u);

    const Node* r1 = theDefs.findAbsNode(p1).get();
    ECF_REQUIRE(r1 != nullptr);
    ECF_REQUIRE_EQUAL(r1->avisos().size(), 1u);
    const auto& aviso = r1->avisos()[0];
    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.listener(), R"('{ "event": "mars" }')"); // as parsed from the archive
    ECF_CHECK_EQUAL(aviso.url(), "http://aviso:8000");
    ECF_CHECK_EQUAL(aviso.revision(), 3u);
    ECF_CHECK(aviso.collapse());
    ECF_CHECK(aviso.parent() == r1);

    const Node* r2 = theDefs.findAbsNode(p2).get();
    ECF_REQUIRE(r2 != nullptr);
    ECF_REQUIRE_EQUAL(r2->mirrors().size(), 1u);
    ECF_CHECK_EQUAL(r2->mirrors()[0].name(), "M");
    ECF_CHECK_EQUAL(r2->mirrors()[0].remote_path(), "/s/t");
}

///
/// @brief Verifies that the suite and every nested family can be archived with force while the suite is running, and
///        brought back by a restore or a requeue.
///
ECF_TEST_CASE(test_archive_and_restore_all) {
    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_HOME ....
    //  family f1
    //     task t1; task t2
    //     family f2
    //       task t1; task t2
    //       family f3
    //         task t1; task t2
    //         family f4
    //           task t1; task t2

    Defs theDefs;
    {
        std::string ecf_home = File::test_data("libs/base/test", "libs/base");
        theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
        suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_archive_and_restore_all"));
        family_ptr f1   = suite->add_family("f1");
        f1->add_task("t1");
        f1->add_task("t2");
        family_ptr f2 = f1->add_family("f2");
        f2->add_task("t1");
        f2->add_task("t2");
        family_ptr f3 = f2->add_family("f3");
        f3->add_task("t1");
        f3->add_task("t2");
        family_ptr f4 = f3->add_family("f4");
        f4->add_task("t1");
        f4->add_task("t2");
        TestHelper::invokeRequest(&theDefs,
                                  Cmd_ptr(new BeginCmd(suite->absNodePath(), false))); // all nodes will be active
    }
    // cout << theDefs << "\n";

    // ****************************************************************************************
    // *** Each time we restore, we have a new set of pointers *FOR* the children of archived/restored NODE
    // *** Hence use paths
    // ****************************************************************************************
    auto nodes = ecf::get_all_nodes(theDefs);
    std::vector<std::string> nc_vec;
    for (auto node : nodes) {
        if (NodeContainer* nc = node->isNodeContainer(); nc) {
            nc_vec.push_back(nc->absNodePath());
        }
    }

    for (const auto& i : nc_vec) {
        {
            TestHelper::invokeRequest(
                &theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, i, true))); // use force since jobs are active
            node_ptr node = theDefs.findAbsNode(i);
            ECF_REQUIREM(node, {"Could not find node ", i});
            NodeContainer* nc = node->isNodeContainer();
            ECF_CHECKM(nc->get_flag().is_set(ecf::Flag::ARCHIVED), {"Archived flag not set ", nc->absNodePath()});
            ECF_CHECKM(fs::exists(nc->archive_path()), {"Archive path", nc->archive_path(), " not created"});
            ECF_CHECKM(nc->children().empty(), {"Children not removed ", nc->absNodePath()});

            TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, i)));
            node = theDefs.findAbsNode(i);
            ECF_REQUIREM(node, {"Could not find node ", i});
            nc = node->isNodeContainer();
            ECF_CHECKM(nc->get_flag().is_set(ecf::Flag::RESTORED), {"restored flag should be set ", nc->absNodePath()});
            ECF_CHECKM(!nc->get_flag().is_set(ecf::Flag::ARCHIVED), {"Archived flag not *cleared ", nc->absNodePath()});
            ECF_CHECKM(!fs::exists(nc->archive_path()),
                       {"Archived file has not been deleted after restore ", nc->absNodePath()});
            ECF_CHECKM(!nc->children().empty(), {"Children are not restored ", nc->absNodePath()});
        }
        {
            // Archive again but restore via re-queue
            TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, i, true)));
            node_ptr node = theDefs.findAbsNode(i);
            ECF_REQUIREM(node, {"Could not find node ", i});
            NodeContainer* nc = node->isNodeContainer();
            ECF_CHECKM(nc->get_flag().is_set(ecf::Flag::ARCHIVED), {"Archived flag not set ", nc->absNodePath()});
            ECF_CHECKM(!nc->get_flag().is_set(ecf::Flag::RESTORED),
                       {"Restored flag should be clear ", nc->absNodePath()});
            ECF_CHECKM(fs::exists(nc->archive_path()), {"Archive path", nc->archive_path(), " not created"});
            ECF_CHECKM(nc->children().empty(), {"Children not removed ", nc->absNodePath()});

            TestHelper::invokeRequest(&theDefs, Cmd_ptr(new RequeueNodeCmd(i, RequeueNodeCmd::FORCE)));
            node = theDefs.findAbsNode(i);
            ECF_REQUIREM(node, {"Could not find node ", i});
            nc = node->isNodeContainer();
            ECF_CHECKM(!nc->get_flag().is_set(ecf::Flag::RESTORED), {"Restored flag not *cleared ", nc->absNodePath()});
            ECF_CHECKM(!nc->get_flag().is_set(ecf::Flag::ARCHIVED), {"Archived flag not *cleared ", nc->absNodePath()});
            ECF_CHECKM(!fs::exists(nc->archive_path()),
                       {"Archived file has not been deleted after restore ", nc->absNodePath()});
            ECF_CHECKM(!nc->children().empty(), {"Children are not restored ", nc->absNodePath()});
        }
    }
    // cout << theDefs << "\n";
}

///
/// @brief Verifies that archiving a suite together with its own family archives only the suite, and that restoring the
///        suite also brings back the family.
///
ECF_TEST_CASE(test_archive_and_restore_overlap) {
    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_HOME ....
    //  family f1
    //     task t1

    Defs theDefs;
    std::string ecf_home = File::test_data("libs/base/test", "libs/base");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_archive_and_restore_overlap"));
    std::string f1_abs_node_path;
    {
        family_ptr f1 = suite->add_family("f1");
        f1->add_task("t1");
        f1_abs_node_path = f1->absNodePath();
    }

    // Archive suite and its immediate child. This should be detected and we should only archive the suite and not the
    // family
    std::vector<std::string> paths;
    paths.push_back(suite->absNodePath()); // archive suite
    paths.push_back(f1_abs_node_path);     // archive family its child at the same time, should be ignored

    TestHelper::invokeRequest(&theDefs,
                              Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, paths))); // family_ptr f1 removed from the suite
    ECF_CHECKM(suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set");
    ECF_CHECKM(fs::exists(suite->archive_path()), {"Archive path ", suite->archive_path(), " not created"});
    ECF_CHECKM(suite->children().empty(), "Children not removed");
    ECF_CHECKM(!theDefs.findAbsNode(f1_abs_node_path), "f1 should have been removed");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, suite->absNodePath())));
    ECF_CHECKM(suite->get_flag().is_set(ecf::Flag::RESTORED), "Restored flag not set");
    ECF_CHECKM(!suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not *cleared");
    ECF_CHECKM(!fs::exists(suite->archive_path()), "Archived file has not been deleted after restore");
    ECF_CHECKM(!suite->children().empty(), "Children are not restored");
    node_ptr f1 = theDefs.findAbsNode(f1_abs_node_path);
    ECF_CHECKM(f1, "f1 should have been restored");
    ECF_CHECKM(!f1->get_flag().is_set(ecf::Flag::RESTORED), "Family f1 should not have restored flag set");
}

///
/// @brief Verifies that deleting an archived suite also deletes its archive file and the one of a family archived
///        before it.
///
ECF_TEST_CASE(test_archive_and_delete_suite) {
    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_HOME ....
    //  family f1
    //     task t1
    // Here we are archiving the family and then the suite
    // We then delete the suite and check that both archived files are removed.

    // We use Pid::unique_name, to allow multiple invocation of this test
    Defs theDefs;
    std::string ecf_home = File::test_data("libs/base/test", "libs/base");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr suite   = theDefs.add_suite(Pid::unique_name("test_archive_and_delete_suite"));
    family_ptr family = suite->add_family("f1");
    family->add_task("t1");
    // cout << theDefs << "\n";

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, family->absNodePath())));
    ECF_CHECKM(family->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set on family");
    ECF_CHECKM(family->has_archive(), "Archived flag not set on family");
    std::string family_archive_path = family->archive_path();
    ECF_CHECKM(fs::exists(family_archive_path), {"Archive path", family->archive_path(), " not created"});
    ECF_CHECKM(family->children().empty(), "Children of family not removed after archive");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::ARCHIVE, suite->absNodePath())));
    ECF_CHECKM(suite->get_flag().is_set(ecf::Flag::ARCHIVED), "Archived flag not set on suite");
    ECF_CHECKM(suite->has_archive(), "Archived flag not set on family");
    std::string suite_archive_path = suite->archive_path();
    ECF_CHECKM(fs::exists(suite_archive_path), {"Archive path", suite->archive_path(), " not created"});
    ECF_CHECKM(suite->children().empty(), "Children of suite not removed after archive");

    TestHelper::invokeRequest(&theDefs, Cmd_ptr(new DeleteCmd(suite->absNodePath())));
    ECF_CHECKM(!fs::exists(suite_archive_path), "Suite Archived file not removed after DeleteCmd");
    ECF_CHECKM(!fs::exists(family_archive_path), "Family Archived file not removed after DeleteCmd");
}

///
/// @brief Verifies that a suite cannot be restored when it is not archived, still has children, or has no archive file.
///
ECF_TEST_CASE(test_archive_and_restore_errors) {
    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_HOME ....
    //  family f1
    //     task t1

    // We use Pid::unique_name, to allow multiple invocation of this test
    Defs theDefs;
    std::string ecf_home = File::test_data("libs/base/test", "libs/base");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);
    suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_archive_and_restore_errors"));
    family_ptr f1   = suite->add_family("f1");
    f1->add_task("t1");

    // FLAG ecf::Flag::ARCHIVED should be set, for restore to work
    TestHelper::invokeFailureRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, suite->absNodePath())));

    // set  ecf::Flag::ARCHIVED, but now suite has children, the suite should have no children for restore
    suite->get_flag().set(ecf::Flag::ARCHIVED);
    TestHelper::invokeFailureRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, suite->absNodePath())));

    // remove the suite children, should no fail since the restore file is missing
    f1->remove();
    TestHelper::invokeFailureRequest(&theDefs, Cmd_ptr(new PathsCmd(PathsCmd::RESTORE, suite->absNodePath())));

    /// Destroy singleton's to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
