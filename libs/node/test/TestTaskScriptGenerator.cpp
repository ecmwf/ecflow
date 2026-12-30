// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>

#include "MyDefsFixture.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/EcfFile.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/JobCreationCtrl.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_TaskScriptGenerator)

///
/// @brief Verifies that checking the job creation leaves a definition as it was, for a task with a relative time series
///        and for the fixture definition.
///
ECF_TEST_CASE(test_reset_after_job_generation_checking) {
    {
        Defs defs   = Defs();
        suite_ptr s = defs.add_suite("s");
        task_ptr t  = s->add_task("t");
        t->addTime(TimeAttr("+00:00 23:00 00:30"));

        Defs defs_copy = Defs(defs);
        ECF_REQUIREM(defs_copy == defs, "Expected defs to be equal");

        // After check_job_creation, the defs SHOULD be reset. see ECFLOW-1203
        job_creation_ctrl_ptr jobCtrl = std::make_shared<JobCreationCtrl>();
        defs.check_job_creation(jobCtrl);
        ECF_REQUIREM(!jobCtrl->get_error_msg().empty(), jobCtrl->get_error_msg());

        DebugEquality debug_equality; // only as affect in DEBUG build
        ECF_REQUIREM(defs_copy == defs, "reset failed - Expected defs to be equal");
    }

    {
        // test reset with a full definition
        MyDefsFixture theDefsFixture;
        Defs copy = Defs(theDefsFixture.defsfile_);

        ECF_REQUIREM(copy == theDefsFixture.defsfile_, "Expected defs to be equal");

        // After check_job_creation, the defs SHOULD be reset. see ECFLOW-1203
        job_creation_ctrl_ptr jobCtrl = std::make_shared<JobCreationCtrl>();
        theDefsFixture.defsfile_.check_job_creation(jobCtrl);

        DebugEquality debug_equality; // only as affect in DEBUG build
        ECF_REQUIREM(copy == theDefsFixture.defsfile_, "reset failed - Expected defs to be equal");
    }
}

///
/// @brief Verifies that generate_scripts creates the head and tail files and a script for every task, from which jobs
///        can be created without error.
///
ECF_TEST_CASE(test_task_script_generator) {
    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data/TaskScriptGenerator", "libs/node");

    std::string head = ecf_home + "/head.h";
    std::string tail = ecf_home + "/tail.h";
    fs::remove_all(ecf_home);
    ECF_REQUIREM(!fs::exists(head), "Remove of head file failed");
    ECF_REQUIREM(!fs::exists(tail), "Remove of tail file failed");

    // Create a defs file corresponding to:
    // suite suite
    // edit ECF_INCLUDE $ECF_HOME/includes
    // edit SLEEP 10
    // task t1
    //    family f1
    //       task t1
    //       task t2
    //    endfamily
    // endsuite
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("suite");
        suite->add_variable(ecf::environment::ECF_INCLUDE, ecf_home);
        suite->add_variable(ecf::environment::ECF_HOME, ecf_home);
        suite->add_variable("SLEEP", "10");
        task_ptr t1 = suite->add_task("t1");
        t1->addEvent(Event("event1"));
        t1->addEvent(Event("event2"));
        t1->addEvent(Event("event4"));
        t1->addMeter(Meter("meter1", 1, 100, 90));
        t1->addMeter(Meter("meter2", 1, 100, 90));
        t1->addLabel(Label("label", "label value"));
        family_ptr fam = suite->add_family("f1");
        fam->add_task("t1");
        fam->add_task("t2");
        //    cerr << theDefs << "\n";
    }

    /// generate the scripts and head.h and tail.h
    theDefs.generate_scripts();

    /// Test the ecf file were created, by doing job creation
    /// JobCreationCtrl is used control what node we generate the jobs for:
    /// Since we have not set the node on it, we force job generation for all tasks
    job_creation_ctrl_ptr jobCtrl = std::make_shared<JobCreationCtrl>();
    theDefs.check_job_creation(jobCtrl);
    ECF_REQUIREM(jobCtrl->get_error_msg().empty(), jobCtrl->get_error_msg());
    ECF_REQUIREM(jobCtrl->fail_submittables().empty(), "Expected no failing tasks");

    /// Additional sanity tests #######################################################

    /// test that header and tail file were created
    ECF_REQUIREM(fs::exists(head), {"Head file ", head, " not created"});
    ECF_REQUIREM(fs::exists(tail), {"Tail file ", tail, " not created"});

    // get all the task, assume non hierarchical families
    auto tasks = ecf::get_all_tasks(theDefs);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // Test for ECF_ file location
    for (auto task : tasks) {
        try {
            EcfFile ecf_file = task->locatedEcfFile();
            ECF_REQUIREM(ecf_file.valid(), "Could not locate ecf file for task ");
        }
        catch (std::exception& e) {
            ECF_REQUIREM(false, {"Could not locate ecf file for task ", e.what()});
        }
    }

    // Remove the directories that were generated. This occasionally fails on ecgb and lxg ?
    try {
        fs::remove_all(ecf_home);
    }
    catch (const fs::filesystem_error& e) {
        std::cout << "Could not remove directory " << ecf_home << " : " << e.what() << "\n";
    }
}

///
/// @brief Verifies that generate_scripts creates no script for the tasks that inherit ECF_DUMMY_TASK, and that the
///        check of the job creation accepts them.
///
ECF_TEST_CASE(test_task_script_generator_with_dummy_tasks) {
    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data/TaskScriptGenerator", "libs/node");

    std::string head = ecf_home + "/head.h";
    std::string tail = ecf_home + "/tail.h";
    fs::remove_all(ecf_home);
    ECF_REQUIREM(!fs::exists(head), "Remove of head file failed");
    ECF_REQUIREM(!fs::exists(tail), "Remove of tail file failed");

    // Create a defs file corresponding to:
    // suite suite
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   edit ECF_HOME $ECF_HOME/includes
    //   edit SLEEP 10
    //   family f1
    //       task t1
    //       task t2
    //   endfamily
    //   family f2
    //       edit ECF_DUMMY_TASK ''
    //       task t1
    //       task t2
    //   endfamily
    // endsuite
    std::vector<task_ptr> tasks_with_scripts, tasks_without_scripts;
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("suite");
        suite->add_variable(ecf::environment::ECF_INCLUDE, ecf_home);
        suite->add_variable(ecf::environment::ECF_HOME, ecf_home);
        suite->add_variable("SLEEP", "10");
        family_ptr f1 = suite->add_family("f1");
        tasks_with_scripts.push_back(f1->add_task("t1"));
        family_ptr f2 = suite->add_family("f2");
        f2->add_variable("ECF_DUMMY_TASK", "");
        tasks_without_scripts.push_back(f2->add_task("t1"));
        tasks_without_scripts.push_back(f2->add_task("t2"));
        //      cout << theDefs << "\n";
    }

    /// generate the scripts and head.h and tail.h
    theDefs.generate_scripts();

    /// Test the ecf file were created, by doing job creation
    /// JobCreationCtrl is used control what node we generate the jobs for:
    /// Since we have *NOT* set the node on it, we force job generation for all tasks
    job_creation_ctrl_ptr jobCtrl = std::make_shared<JobCreationCtrl>();
    theDefs.check_job_creation(jobCtrl);
    ECF_REQUIREM(jobCtrl->get_error_msg().empty(), jobCtrl->get_error_msg());
    ECF_REQUIREM(jobCtrl->fail_submittables().empty(), "Expected no failing tasks");

    /// Additional sanity tests #######################################################

    /// test that header and tail file were created
    ECF_REQUIREM(fs::exists(head), {"Head file ", head, " not created"});
    ECF_REQUIREM(fs::exists(tail), {"Tail file ", tail, " not created"});

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the ecf files
    theDefs.beginAll();

    // Test for script generation
    for (task_ptr t : tasks_with_scripts) {
        try {
            EcfFile ecf_file = t->locatedEcfFile();
            ECF_REQUIREM(ecf_file.valid(), "Could not locate ecf file for task ");
        }
        catch (std::exception& e) {
            ECF_REQUIREM(false, {"Could not locate ecf file for task ", e.what()});
        }
    }

    // Test  that no scripts are generated when ECF_DUMMY_TASK is used
    for (task_ptr t : tasks_without_scripts) {
        ECF_REQUIRE_THROW(t->locatedEcfFile(), std::runtime_error);
    }

    // Remove the directories that were generated. This occasionally fails on ecgb and lxg ?
    try {
        fs::remove_all(ecf_home);
    }
    catch (const fs::filesystem_error& e) {
        std::cout << "Could not remove directory " << ecf_home << " : " << e.what() << "\n";
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
