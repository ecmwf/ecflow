// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstring>
#include <iostream>
#include <stdexcept>

#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Pid.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/EcfFile.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_EcfFile)

///
/// @brief Verifies that a script cannot be created for a task whose ECF_MICRO is empty or longer than one character.
///
ECF_TEST_CASE(test_ecf_file_with_bad_ECF_MICRO) {
    // Create the defs file corresponding to the text below
    // suite suite
    //  task t1
    //     ECF_MICRO ""   # cannot be empty if overridden
    //  task t2
    //     ECF_MICRO "ss" # must be a single char
    // endsuite

    task_ptr task_t1;
    task_ptr task_t2;
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("suite");
        task_t1         = suite->add_task("t1");
        task_t1->add_variable("ECF_MICRO", "");
        task_t2 = suite->add_task("t2");
        task_t2->add_variable("ECF_MICRO", "ss");
    }

    // Check we throw for bad ECF_MICRO chars
    std::string ecf_file_location;
    ECF_REQUIRE_THROW(EcfFile ecfFile(task_t1.get(), ecf_file_location), std::runtime_error);
    ECF_REQUIRE_THROW(EcfFile ecfFile(task_t2.get(), ecf_file_location), std::runtime_error);
}

///
/// @brief Verifies that a job file is generated with the content of the header and tail files found in ECF_INCLUDE.
///
ECF_TEST_CASE(test_ecf_simple_include_file) {
    // The specific files are specified in ECF_INCLUDE and common files
    // are specified in ECF_HOME. This test will ensure that if the file common.h
    // is not found in ECF_INCLUDE we then look at ECF_HOME

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ecf_simple_include_file"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header   = "%include <simple_head.h>\n";
    std::string body     = "#body\n";
    std::string tail     = "%include <simple_tail.h>\n";
    std::string ecf_file = header;
    ecf_file += body;
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of '.usr' and job files
    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }

    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    // Open the job file/
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";
    ECF_CHECKM(job_file_contents == expected_job_file_contents,
               {"Expected\n", expected_job_file_contents, "' but found \n", job_file_contents, "'"});

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a nested include is expanded, and that a line with several variables takes their default values
///        in the job file.
///
ECF_TEST_CASE(test_ECFLOW_495) {
    // This tests for a regression where, *NOT* all the include file were processed.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite
    Defs theDefs;
    suite_ptr suite = theDefs.add_suite(Pid::unique_name("test_ECFLOW_495"));
    suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
    task_ptr task_t1 = suite->add_task("t1");

    // PrintStyle style(PrintStyle::STATE);
    // std::cout << theDefs << "\n";

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the ecf files
    theDefs.beginAll();

    // Create the ecf file; *NOTE* <a.h> includes <b.h>
    std::string ecf_file = "%include <a.h>\n";
    ecf_file += "%PAR_EXE:parallel% --gnu --verbose -j $PAR_THR ${run:-0} ::: $(seq %PAR_BEG:0% %PAR_END:50%)\n";

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }

    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    // Open the job file and check job file contents match what we expected
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    std::string expected_job_file_contents =
        "#a.h\n#b.h\nparallel --gnu --verbose -j $PAR_THR ${run:-0} ::: $(seq 0 50)";
    ECF_CHECKM(job_file_contents == expected_job_file_contents,
               {"Expected\n'", expected_job_file_contents, "' but found \n'", job_file_contents, "'"});

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a script given by ECF_SCRIPT_CMD yields the expected job, manual and script output, and that
///        pre-processing the same text, passed as a user file, gives the same result.
///
ECF_TEST_CASE(test_ECF_SCRIPT_CMD_ECFLOW_427) {
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ECF_SCRIPT_CMD_ECFLOW_427"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addVariable(Variable::new_variable("body", "body"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header = "%include <simple_head.h>\n";
    std::string body   = "#%body%\n";
    body += "%manual\nThis is a manual\n%end\n";
    body += "%comment\nThis is a comment\n%end\n";
    std::string tail     = "%include <simple_tail.h>\n";
    std::string ecf_file = header;
    ecf_file += body;
    ecf_file += tail;

    std::string cmd = "cat %ECF_HOME%/%ECF_NAME%.ecf";
    task_t1->add_variable("ECF_SCRIPT_CMD", cmd);

    /// Now finally the test, use this as this will perform variable expansion on ECF_SCRIPT_CMD
    EcfFile ecfFile = task_t1->locatedEcfFile();

    // *******************************************************************************************************
    // CREATE the file after locatedEcfFile() otherwise it will just use script as is, and NOT ECF_SCRIPT_CMD
    // *******************************************************************************************************
    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    /// Check generation of job files
    JobsParam jobsParam(true); // spawn_jobs = false
    {
        task_t1->update_generated_variables();

        try {
            ecfFile.create_job(jobsParam);
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
        }

        std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
        ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

        // Open the job file and check contents
        std::string job_file_contents;
        ECF_CHECKM(File::open(job_file_location, job_file_contents),
                   {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});
        std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";
        ECF_CHECKM(job_file_contents == expected_job_file_contents,
                   {"Expected\n'", expected_job_file_contents, "' but found:\n'", job_file_contents, "'"});
    }

    /// Check pre-processing arbitrary file, should return same result as task pre-processing for job generation
    {
        task_t1->update_generated_variables();

        std::string ecf_file_location = ecf_home + task_t1->absNodePath() + ".ecf";
        std::vector<std::string> user_edit_file;
        ECF_CHECKM(File::splitFileIntoLines(ecf_file_location, user_edit_file),
                   {"Could not open file ", ecf_file_location});

        std::string processed_file;
        try {
            ecfFile.pre_process_user_file(user_edit_file, processed_file);
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Expected pre-processing succeed ", e.what()});
        }

        // because we have read file, as a vector of lines, expect extra \n at the end
        std::string expected_job_file_contents = "#head.h\n#body\n#tail.h\n";
        ECF_CHECKM(processed_file == expected_job_file_contents,
                   {"Expected\n'", expected_job_file_contents, "' but found:\n'", processed_file, "'"});
    }

    /// Check manual extraction
    {
        std::string manual;
        try {
            ecfFile.manual(manual);
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Expected manual extraction to succeed ", e.what()});
        }

        std::string expected_manual = "This is a manual\n";
        ECF_CHECKM(manual == expected_manual, {"Expected:\n'", expected_manual, "' but found:\n'", manual, "'"});
    }

    /// Check script
    {
        std::string script;
        try {
            ecfFile.script(script);
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Expected script extraction to succeed ", e.what()});
        }
        std::string the_ecf_file = ecfFile.ecf_file_origin_dump() + "\n" + ecf_file;
        ECF_CHECKM(script == the_ecf_file, {"Expected:\n'", the_ecf_file, "' but found:\n'", script, "'"});
    }

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a job file is generated when an included file is missing from ECF_INCLUDE but exists in
///        ECF_HOME; the content is not checked.
///
ECF_TEST_CASE(test_ecf_include_file) {
    // The specific files are specified in ECF_INCLUDE and common files
    // are specified in ECF_HOME. This test will ensure that if the file common.h
    // is not found in ECF_INCLUDE we then look at ECF_HOME

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create the defs file corresponding to the text below
    // suite suite
    // edit SLEEPTIME 10
    // edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ecf_include_file"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addVariable(Variable::new_variable("SLEEPTIME", "1"));
        suite->addVariable(Variable::new_variable("ECF_CLIENT_EXE_PATH", "a/made/up/path"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header   = "%include <head.h>\n\n";
    std::string body     = "%include <common.h>\n\n";
    std::string tail     = "%include <tail.h>\n# ===================================";
    std::string ecf_file = header;
    ecf_file += body;
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of '.usr' and job files
    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    // Open the job file/
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a job file is generated when an included file exists only in the last of the paths of
///        ECF_INCLUDE; the content is not checked.
///
ECF_TEST_CASE(test_ecf_include_multi_paths_ECFLOW_261) {
    // The specific files are specified in ECF_INCLUDE with multiple paths

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create the defs file corresponding to the text below
    // suite suite
    // edit ECF_INCLUDE "$ECF_HOME/empty_include1:$ECF_HOME/empty_include2:$ECF_HOME/includes:$ECF_HOME/includes2"
    //    task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ecf_include_multi_paths_ECFLOW_261"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(
            ecf::environment::ECF_INCLUDE,
            "$ECF_HOME/empty_include1:$ECF_HOME/empty_include2:$ECF_HOME/includes:$ECF_HOME/includes2"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header   = "%include <head.h>\n\n";
    std::string body     = "%include <fred.h>\n\n"; // this is only defined in libs/node/test/data/includes2
    std::string tail     = "%include <tail.h>\n# ===================================";
    std::string ecf_file = header;
    ecf_file += body;
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of job files
    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    // Open the job file
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a job file is generated when a quoted include names a file next to the script; the content is
///        not checked.
///
ECF_TEST_CASE(test_ecf_include_ECFLOW_274) {
    // Test .ecf scripts with includes like %include "../bill.h"
    // In this case we expect to find bill.h in the same directory as the script

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create the defs file corresponding to the text below
    // suite suite
    // edit ECF_INCLUDE "$ECF_HOME/includes"
    //    task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ecf_include_ECFLOW_274"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header   = "%include <head.h>\n\n";
    std::string body     = "%include \"./t1.h\"\n\n";
    std::string tail     = "%include <tail.h>\n# ===================================";
    std::string ecf_file = header;
    ecf_file += body;
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    //   std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // generate bill.h
    std::string header_file          = "# in t1.h";
    std::string header_file_location = ecf_home + task_t1->absNodePath() + ".h";
    //   std::cout << "file_location = " << header_file_location << "\n";
    ECF_CHECKM(File::create(header_file_location, header_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(header_file_location), {"Expected File ", header_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of job files
    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    // Open the job file
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    /// Remove the directories that were generated. This occasionally fails on ecgb and lxg ???
    try {
        fs::remove_all(ecf_home + suite->absNodePath());
    }
    catch (const fs::filesystem_error& e) {
        std::cout << "Could not remove directory " << ecf_home + suite->absNodePath() << " : " << e.what() << "\n";
    }
}

///
/// @brief Verifies that the variables offered for editing are the user variables used by an included file, without the
///        generated ones.
///
ECF_TEST_CASE(test_ecf_simple_used_variables) {
    // Test that used variables are as expected
    // This should PRUNE the generated variables from the used variables list
    // Additionally it should NOT affect variables like ESUITE but should ignore generated variable SUITE
    // See File: libs/node/test/data/includes/used_variables.h

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1;
    suite_ptr suite;
    Defs theDefs;
    {
        suite = theDefs.add_suite(Pid::unique_name("test_ecf_simple_used_variables"));
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->add_variable("ESUITE", "suite");
        task_t1 = suite->add_family("f1")->add_task("t1");
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string ecf_file          = "%include <used_variables.h>\n";
    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    std::string file_with_used_variables;
    ecfFile.edit_used_variables(file_with_used_variables);
    std::string expected_used_variables =
        "%comment - ecf user variables\nESUITE = suite\n%end - ecf user variables\n%include <used_variables.h>\n";
    ECF_CHECKM(file_with_used_variables == expected_used_variables,
               {"Expected\n", expected_used_variables, "\nBut found:\n", file_with_used_variables});

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that the variables offered for editing include user variables that are used only in comment and
///        manual blocks.
///
ECF_TEST_CASE(test_ecf_simple_used_variables_with_comments) {
    // Test that used variables are as expected
    // This should PRUNE the generated variables from the used variables list
    // Additionally it should NOT affect variables like ETASK but should ignore generated variable TASK
    // See File: libs/node/test/data/includes/used_variables_with_comments.h
    //
    // This WILL test that when we have user comment and manuals, we can still extract user variables
    // Those variable defined within comments and manuals that are not defined should be ignored

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1;
    suite_ptr suite;
    Defs theDefs;
    {
        suite = theDefs.add_suite(Pid::unique_name("test_ecf_simple_used_variables_with_comments"));
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->add_variable("ETASK", "suite");
        suite->add_variable("FRED", "fred");
        task_t1 = suite->add_family("f1")->add_task("t1");
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string ecf_file          = "%include <used_variables_with_comments.h>\n";
    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    std::string file_with_used_variables;
    ecfFile.edit_used_variables(file_with_used_variables);
    std::string expected_used_variables = "%comment - ecf user variables\nETASK = suite\nFRED = fred\n%end - ecf user "
                                          "variables\n%include <used_variables_with_comments.h>\n";
    ECF_CHECKM(file_with_used_variables == expected_used_variables,
               {"Expected\n", expected_used_variables, "\nBut found:\n", file_with_used_variables});

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that listing the used variables throws when an included file uses a variable that is not defined.
///
ECF_TEST_CASE(test_ecf_simple_used_variables_errors) {
    // Test that used variables are as expected
    // This is similar to test_ecf_simple_used_variables_with_comments
    // BUT we DO NOT define variable FRED, hence we expect failure

    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1;
    suite_ptr suite;
    Defs theDefs;
    {
        suite = theDefs.add_suite(Pid::unique_name("test_ecf_simple_used_variables_errors"));
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->add_variable("ETASK", "suite");
        task_t1 = suite->add_family("f1")->add_task("t1");
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string ecf_file          = "%include <used_variables_with_comments.h>\n";
    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    // Expect a throw since %FRED% is not defined, on the suite, but exists in used_variables_with_comments.h
    std::string file_with_used_variables;
    ECF_REQUIRE_THROW(ecfFile.edit_used_variables(file_with_used_variables), std::runtime_error);

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies the manual, the script, the used variables and the pre-processed text of a script, and the job
///        generated from its user-edited version.
///
ECF_TEST_CASE(test_ecf_file) {
    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create the defs file corresponding to the text below
    // # Test the sms file can be found via ECF_SCRIPT
    // # Note: we have to use relative paths, since these tests are relocatable
    // #
    // suite suite
    //	edit SLEEPTIME 10
    //	edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    NameValueMap expected_used_variables;
    expected_used_variables.insert(std::make_pair(std::string("VAR1"), std::string("_val1_")));
    expected_used_variables.insert(std::make_pair(std::string("VAR2"), std::string("_val2_")));
    expected_used_variables.insert(std::make_pair(std::string("VAR2_fred"), std::string("<ignored>")));

    // Create a defs file, where the task name mirrors the sms files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ecf_file"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addVariable(Variable::new_variable("SLEEPTIME", "1"));
        suite->addVariable(Variable::new_variable("ECF_CLIENT_EXE_PATH", "a/made/up/path"));
        for (const NameValueMap::value_type& p : expected_used_variables) {
            task_t1->addVariable(Variable::new_variable(p.first, p.second));
        }
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME.   ECF_HOME is need to locate to the .ecf files
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header      = "%include <head.h>\n\n";
    std::string manual_head = "%manual\n";
    std::string manual_body = " manual. The contents of the manual\n";
    manual_body += " end.\n";
    std::string manual_tail  = "%end\n\n";
    std::string comment_head = "%comment\n";
    std::string comment_body = " comment. The contents of the comment\n";
    comment_body += " end.\n";
    std::string comment_tail = "%end\n\n";
    std::string ecf_body;
    {
        for (std::pair<std::string, std::string> p : expected_used_variables) {
            ecf_body += Ecf::MICRO() + p.first + Ecf::MICRO() + "\n";
        }
        ecf_body += "%VAR3:substitute_var%\n";
    }
    std::string tail = "\n%include <tail.h>\n# ===================================";

    std::string ecf_file = header;
    ecf_file += manual_head;
    ecf_file += manual_body;
    ecf_file += manual_tail;
    ecf_file += comment_head;
    ecf_file += comment_body;
    ecf_file += comment_tail;
    ecf_file += ecf_body;
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    //	cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Test manual extraction
    /// The manual is manual of all the pre-processed includes
    /// Test: SUP-762 Lines starting with "manually" are not shown in manual
    std::string expected_manual = "#This is the manual from the head.h file\n manual. The contents of the manual\n "
                                  "end.\n#This is the manual from the tail.h file\n";

    std::string theExtractedManual;
    try {
        ecfFile.manual(theExtractedManual);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, e.what());
    }
    ECF_CHECKM(theExtractedManual == expected_manual,
               {"Expected \n'", expected_manual, "' but found \n'", theExtractedManual, "'"});

    /// Test script extraction
    std::string theExtractedScript;
    try {
        ecfFile.script(theExtractedScript);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, e.what());
    }
    ECF_CHECKM(theExtractedScript == ecf_file,
               {"\nExpected\n",
                ecf_file,
                "\nsize = ",
                ecf_file.size(),
                " but found-----------------\n",
                theExtractedScript,
                "\nsize = ",
                theExtractedScript.size()});

    /// Test User edit script, this should return all the used variables, between %comment -%end
    std::string file_with_used_variables;
    ecfFile.edit_used_variables(file_with_used_variables);
    //    std::cout << "file_with_used_variables:----------------------------------------------------------------\n" <<
    //    file_with_used_variables << "\n";
    ECF_CHECKM(file_with_used_variables.find("%comment") == 0,
               {"Expected to find variable %comment on the very first line: but found at: ",
                file_with_used_variables.find("%comment")});
    for (std::pair<std::string, std::string> p : expected_used_variables) {
        ECF_CHECKM(file_with_used_variables.find(p.first) != std::string::npos, {"Expected to find variable", p.first});
    }

    /// Test extraction of all the used variables
    std::vector<std::string> script_lines;
    ecf::algorithm::split_at(script_lines, file_with_used_variables, "\n");
    NameValueMap extracted_used_variables;
    EcfFile::extract_used_variables(extracted_used_variables, script_lines);
    for (std::pair<std::string, std::string> p : expected_used_variables) {
        ECF_CHECKM(extracted_used_variables.find(p.first) != extracted_used_variables.end(),
                   {" expected to find variable ", p.first, " in the extracted variables\n"});
    }

    /// Test pre-processing
    std::string pre_processed_file;
    ecfFile.pre_process(pre_processed_file);
    //	cout << "pre_processed_file\n" << pre_processed_file << "\n";
    ECF_CHECKM(!pre_processed_file.empty(), "Expected file not to be empty");
    ECF_CHECKM(pre_processed_file.find("%include") == std::string::npos, "Expected all includes to be removed");

    /// Check generation of '.usr' and job files
    std::string man_file_location = ecf_home + task_t1->absNodePath() + File::MAN_EXTN();
    std::string usr_file_location = ecf_home + task_t1->absNodePath() + File::USR_EXTN();
    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    JobsParam jobsParam(true); // spawn_jobs = false
    jobsParam.set_user_edit_variables(extracted_used_variables);
    jobsParam.set_user_edit_file(script_lines);
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }
    ECF_CHECKM(fs::exists(usr_file_location), {"Expected File ", usr_file_location, " to exist"});
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    // Open the job file/
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    // Test the contents of the job file.
    //    std::cout << "\n" << job_file_contents << "\n";
    ECF_CHECKM(job_file_contents.find("%ECF_PORT%") == std::string::npos, "Expected variables to be substituted:");
    ECF_CHECKM(job_file_contents.find("%ECF_HOST%") == std::string::npos, "Expected variables to be substituted:");
    ECF_CHECKM(job_file_contents.find("%ECF_NAME%") == std::string::npos, "Expected variables to be substituted:");
    ECF_CHECKM(job_file_contents.find("%ECF_PASS%") == std::string::npos, "Expected variables to be substituted");
    ECF_CHECKM(job_file_contents.find("%ECF_TRYNO%") == std::string::npos, "Expected variables to be substituted");
    ECF_CHECKM(job_file_contents.find("%include") == std::string::npos, "Expected all includes to be expanded");
    ECF_CHECKM(job_file_contents.find("%manual") == std::string::npos, "%manual should have been removed");
    ECF_CHECKM(job_file_contents.find("%comment") == std::string::npos, "%comment should have been removed:");
    ECF_CHECKM(job_file_contents.find("%end") == std::string::npos, "%end should have been removed:");
    ECF_CHECKM(job_file_contents.find("%ecfmicro") == std::string::npos, "%ecfmicro should have been removed:");

    /// Remove all the generated files
    fs::remove(man_file_location);
    fs::remove(ecf_file_location);
    fs::remove(usr_file_location);
    fs::remove(job_file_location);
    fs::remove(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that includenopp inserts a file without substituting its variables, and without removing its
///        comments and manuals.
///
ECF_TEST_CASE(test_ecf_file_includenoop) {
    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // This test is used to check that %includenopp are expanded only.
    // There should be NO variable substitution, or removal of comments/manual

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name("test_ecf_file_includenoop"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addVariable(Variable::new_variable("SLEEPTIME", "1"));
        suite->addVariable(Variable::new_variable("ECF_CLIENT_EXE_PATH", "a/made/up/path"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }
    // std::cout << theDefs << "\n";

    // Override ECF_HOME. ECF_HOME is need to locate to the .ecf files
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the ecf files
    theDefs.beginAll();

    // generate the ecf file;
    std::string header   = "%includenopp <head.h>\n";
    std::string tail     = "%includenopp <tail.h>";
    std::string ecf_file = header;
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location),
               {"Could not create missing dir ", ecf_file_location, "\n"});

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables. Then EcfFile
    task_t1->update_generated_variables();
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of job files
    std::string man_file_location = ecf_home + task_t1->absNodePath() + File::MAN_EXTN();
    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }

    // Open the job file and check the contents
    ECF_CHECKM(fs::exists(job_file_location), {"Expected job File ", job_file_location, " to exist"});
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});

    // Test the contents of the job file. We expect includenopp to be expanded
    // The contents should be left as is: i.e no pre_processing,hence expect to find %manual %comment, %VARIABLES%
    // std::cout << "\n" << job_file_contents << "\n";
    ECF_CHECKM(job_file_contents.find("%includenopp") == std::string::npos, "Expected all includes to be removed");
    ECF_CHECKM(job_file_contents.find("%ECF_PORT%") != std::string::npos, "Expected variables as is:");
    ECF_CHECKM(job_file_contents.find("%ECF_HOST%") != std::string::npos, "Expected variables as is:");
    ECF_CHECKM(job_file_contents.find("%ECF_NAME%") != std::string::npos, "Expected variables as is:");
    ECF_CHECKM(job_file_contents.find("%ECF_PASS%") != std::string::npos, "Expected variables as is:");
    ECF_CHECKM(job_file_contents.find("%ECF_TRYNO%") != std::string::npos, "Expected variables as is:");
    ECF_CHECKM(job_file_contents.find("%manual") != std::string::npos, "%manual should exist inside %nopp/%end pair:");
    ECF_CHECKM(job_file_contents.find("%comment") != std::string::npos,
               "%comment should exist inside %nopp/%end pair:");
    ECF_CHECKM(job_file_contents.find("%end") != std::string::npos,
               "%end associated with comment and manual should exist:");

    // Remove all the generated files
    fs::remove(ecf_file_location);
    fs::remove(man_file_location);
    fs::remove(job_file_location);
    fs::remove(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a job is written to the path given by a user-defined ECF_JOB, with the missing directories
///        created.
///
ECF_TEST_CASE(test_ecf_file_override_ECF_JOB) {
    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // This test is used to check that when user has added a variable ECF_JOB
    // to specify the location of the job file, we use that, in preference
    // to generated ECF_JOB for the location of the job file.
    // Note: The directories to the job file should be created by EcfFile

    // SET ECF_HOME
    std::string ecf_home          = File::test_data("libs/node/test/data", "libs/node");
    std::string job_file_location = ecf_home + "/a/made/up/path/t1.job";

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    task_t1->addVariable(Variable::new_variable("ECF_JOB", job_file_location));
    suite_ptr suite = Suite::create(Pid::unique_name("test_ecf_file_override_ECF_JOB"));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addVariable(Variable::new_variable("SLEEPTIME", "1"));
        suite->addVariable(Variable::new_variable("ECF_CLIENT_EXE_PATH", "a/made/up/path"));
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }
    // std::cout << theDefs << "\n";

    // Override ECF_HOME. ECF_HOME is need to locate to the .ecf files
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the ecf files
    theDefs.beginAll();

    // generate the dummy ecf file;
    std::string header   = "%include <head.h>\n";
    std::string tail     = "%include <tail.h>";
    std::string ecf_file = header;
    ecf_file += "# ";
    ecf_file += tail;

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location),
               {"Could not create missing dir ", ecf_file_location, "\n"});

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables. Then EcfFile
    task_t1->update_generated_variables();
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of job files
    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }

    // Open the job file and check the contents
    ECF_CHECKM(fs::exists(job_file_location), {"Expected job File ", job_file_location, " to exist"});
    std::string job_file_contents;
    ECF_CHECKM(File::open(job_file_location, job_file_contents),
               {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});
    ECF_CHECKM(!job_file_contents.empty(), "Job should not be empty");

    // Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
    fs::remove_all(ecf_home + "/a");

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

///
/// @brief Verifies that the manuals of a task, a family and a suite are found with their includes expanded, also when a
///        manual file has no manual directive.
///
ECF_TEST_CASE(test_manual_files) {
    // The specific files are specified in ECF_INCLUDE and common files are specified in ECF_HOME.

    // SET ECF_HOME
    std::string ecf_home = File::test_data("libs/node/test/data/SMSHOME", "libs/node");

    // Create the defs file corresponding to the text below
    // suite suite
    // edit SLEEPTIME 10
    // edit ECF_INCLUDE $ECF_HOME/includes
    //  family
    //     task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    Defs theDefs;
    suite_ptr suite = theDefs.add_suite("suite"); // ** relies on name of suite, in SMSHOME/suite
    suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/../includes"));
    family_ptr family = suite->add_family("family");
    task_ptr task_t1  = family->add_task("t1");

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // Create the generated variables
    task_t1->update_generated_variables();

    // PrintStyle style(PrintStyle::STATE);
    // std::cout << theDefs << "\n";

    /// Now finally the test

    // Task
    {
        std::string manual;
        EcfFile ecf_file = task_t1->locatedEcfFile(); // will throw std::runtime_error for errors
        ecf_file.manual(manual);                      // will throw std::runtime_error for errors
        ECF_REQUIREM(!manual.empty(), "Manual not found");
        ECF_CHECKM(manual.find("ECF_MICRO=%") != std::string::npos,
                   "Variable pre-processing failed during manual extraction");
        ECF_CHECKM(manual.find("manual-1") != std::string::npos,
                   {"Pre-processing of ecfmicro in manuals failed, expected to find std::string 'manual-1'\n", manual});
        ECF_CHECKM(manual.find("end-1") != std::string::npos,
                   {"Pre-processing of ecfmicro in manuals failed, expected to find std::string 'end-1'\n", manual});
        ECF_CHECKM(manual.find("Test manual files are pre-processed") != std::string::npos,
                   {"%include <manual.h> pre-processing failed inside manual->end\n", manual});
    }

    {
        // Family, Check the suite manuals are pre-processed. i.e %includes are expanded
        // When the node container manual(family or suite) '.man' file, has content but *NO* %manual->%end directives
        // Just pre-process and return file as is. Since the whole file is a manual.
        std::string man_file = ecf_home + family->absNodePath() + File::MAN_EXTN();
        EcfFile ecf_file(family.get(), man_file);

        std::string manual;
        ecf_file.manual(manual);
        // std::cout << manual << "\n";
        ECF_CHECKM(!manual.empty(), "Manual not found");
        ECF_CHECKM(manual.find("Test manual files are pre-processed") != std::string::npos,
                   "Pre-processing in manual failed");
        ECF_CHECKM(manual.find("Special case where there are no manual directives") != std::string::npos,
                   "family manual extraction failed");
    }

    {
        // Suite, Check the suite manuals are pre-processed. i.e %includes are expanded
        std::string man_file = ecf_home + suite->absNodePath() + File::MAN_EXTN();
        EcfFile ecf_file(suite.get(), man_file);

        std::string manual;
        ecf_file.manual(manual);
        // std::cout << manual << "\n";
        ECF_CHECKM(!manual.empty(), "Manual not found");
        ECF_CHECKM(manual.find("Test manual files are pre-processed") != std::string::npos,
                   "Pre-processing in manual failed");
        ECF_CHECKM(manual.find("suite manual") != std::string::npos, "Suite manual extraction failed");
    }
}

///
/// @brief Verifies that a job is generated when the same file is included several times through different files,
///        without being taken as recursion.
///
ECF_TEST_CASE(test_ECFLOW_672) {
    // test for recursive includes that are not recursive

    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // Create the defs file corresponding to the text below
    // suite ECFLOW_672
    //  edit ECF_INCLUDE $ECF_HOME/ECFLOW_672
    //  task t
    // endsuite
    Defs theDefs;
    suite_ptr suite = theDefs.add_suite("ECFLOW_672");
    suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/ECFLOW_672"));
    task_ptr task_t1 = suite->add_task("t");

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the ecf files
    theDefs.beginAll();

    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    JobsParam jobsParam(true); // spawn_jobs = false
    try {
        ecfFile.create_job(jobsParam);
    }
    catch (std::exception& e) {
        ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
    }

    std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
    ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

    /// Remove generate file
    fs::remove(job_file_location);
}

static void basic_test_template(const std::string& test_name,
                                const std::string& ecf_file1,
                                const std::string& expected_job_file_contents,
                                const std::string& ecf_micro = "",
                                bool expect_success          = true) {
    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        std::cout
            << " **** SKIPPING test, until HPC team can  fix File::createMissingDirectories.(like mkdir -p)  *****\n";
        return;
    }

    // Create the defs file corresponding to the text below
    // suite suite
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  task t1
    // endsuite

    // Create a defs file, where the task name mirrors the ecf files in the given directory
    task_ptr task_t1 = Task::create("t1");
    suite_ptr suite  = Suite::create(Pid::unique_name(test_name));
    Defs theDefs;
    {
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->add_variable("simple", "simple");
        suite->add_variable("tail", "tail");
        if (!ecf_micro.empty()) {
            suite->add_variable("ECF_MICRO", ecf_micro);
        }
        suite->addTask(task_t1);
        theDefs.addSuite(suite);
    }

    // Override ECF_HOME. ECF_HOME is as default location for .ecf files, when ECF_INCLUDE not specified
    // or when file does not exist in ECF_INCLUDE
    std::string ecf_home = File::test_data("libs/node/test/data", "libs/node");
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are use in client scripts and used to locate the sms files
    theDefs.beginAll();

    // generate the ecf file;
    std::string ecf_file          = ecf_file1;
    std::string ecf_file_location = ecf_home + task_t1->absNodePath() + File::ECF_EXTN();
    // std::cout << "file_location = " << ecf_file_location << "\n";
    ECF_CHECKM(File::createMissingDirectories(ecf_file_location), "Could not create missing dir\n");

    std::string errormsg;
    ECF_CHECKM(File::create(ecf_file_location, ecf_file, errormsg), errormsg);
    ECF_CHECKM(fs::exists(ecf_file_location), {"Expected File ", ecf_file_location, " to exist"});

    // Create the generated variables
    task_t1->update_generated_variables();

    /// Now finally the test
    EcfFile ecfFile(task_t1.get(), ecf_file_location);

    /// Check generation of '.usr' and job files
    JobsParam jobsParam(true); // spawn_jobs = false
    if (expect_success) {
        std::string file_with_used_variables;
        try {
            ecfFile.edit_used_variables(file_with_used_variables);
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Expected edit_used_variables to succeed ", e.what()});
        }

        try {
            ecfFile.create_job(jobsParam);
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Expected job creation to succeed ", e.what()});
        }

        std::string job_file_location = ecf_home + task_t1->absNodePath() + File::JOB_EXTN() + task_t1->tryNo();
        ECF_CHECKM(fs::exists(job_file_location), {"Expected File ", job_file_location, " to exist"});

        // Open the job file, make sure it matches our expected file
        std::string job_file_contents;
        ECF_CHECKM(File::open(job_file_location, job_file_contents),
                   {"Could not open job file ", job_file_location, " (", strerror(errno), ")"});
        ECF_CHECKM(job_file_contents == expected_job_file_contents,
                   {"Expected\n", expected_job_file_contents, "' but found \n", job_file_contents, "'"});
    }
    else {
        ECF_REQUIRE_THROW(ecfFile.create_job(jobsParam), std::runtime_error);
    }

    /// Remove all the generated files
    fs::remove_all(ecf_home + suite->absNodePath());
}

///
/// @brief Verifies that a repeated includeonce of a file is ignored, while a plain include of the same file still
///        inserts it.
///
ECF_TEST_CASE(test_includeonce) {
    // simplest test of include once, no hierarchy
    // generate the ecf file;
    std::string ecf_file = "%includeonce <simple_head.h>\n";
    ecf_file += "%includeonce <simple_head.h>\n";
    ecf_file += "%include <simple_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%includeonce <simple_tail.h>\n";
    ecf_file += "%include <simple_tail.h>\n";

    std::string expected_job_file_contents = "#head.h\n#head.h\n#body\n#tail.h\n#tail.h";

    basic_test_template("test_includeonce", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that includeonce expands nested files depth first, so that files already included by the first one
///        are not inserted again.
///
ECF_TEST_CASE(test_includeonce_hierarchical) {
    // Test the pre-processing is done depth first, ( < 4.1.1 it was done breadth first)
    // generate the ecf file;
    std::string ecf_file = "%includeonce <AA.h>\n";
    ecf_file += "%includeonce <BB.h>\n";
    ecf_file += "%includeonce <CC.h>\n";

    std::string expected_job_file_contents = "#startAA\n#startBB\n#CC\n#endBB\n#endAA";

    basic_test_template("test_includeonce_hierarchical", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that variables inside the file name of an include are substituted.
///
ECF_TEST_CASE(test_include_with_variables) {
    // Test includes with variables %include <%head%.h> ECFLOW-765

    std::string ecf_file;
    ecf_file += "%include <%simple%_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%include <simple_%tail%.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";

    basic_test_template("test_include_with_variables", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that the default value of an undefined variable is used as the file name of an include.
///
ECF_TEST_CASE(test_include_with_variable_alternative) {
    std::string ecf_file;
    ecf_file += "%include %FRED:<simple_head.h>%\n";
    ecf_file += "#body\n";
    ecf_file += "%include %TAIL:<simple_tail.h>%\n";

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";

    basic_test_template("test_include_with_variable_alternative", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that the ecfmicro directive changes the micro character, more than once in a script, for includes
///        and their variables.
///
ECF_TEST_CASE(test_include_with_variables_change_micro) {
    std::string ecf_file;
    ecf_file += "%ecfmicro &\n"; // ecf_micro in script OVERRIDES ECF_MICRO variable, but *only* in script
    ecf_file += "&include <&simple&_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "&ecfmicro *\n";
    ecf_file += "*include <simple_*tail*.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";

    basic_test_template("test_include_with_variables_change_micro", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that the ecfmicro directive of a script overrides ECF_MICRO for the lines after it, including the
///        substitution of variables.
///
ECF_TEST_CASE(test_script_override_ecf_micro) {
    std::string ecf_file;        // ecf_micro in script OVERRIDES ECF_MICRO variable, but *only* in script
    ecf_file += "$simple$\n";    // ECF_MICRO is set to $
    ecf_file += "$ecfmicro &\n"; // ecfmicro change from $ -> &
    ecf_file += "&include <&simple&_head.h>\n";
    ecf_file += "#body$fred&simple&\n";
    ecf_file += "&ecfmicro *\n"; // ecfmicro change from & -> *
    ecf_file += "*include <simple_*tail*.h>\n";

    std::string expected_job_file_contents = "simple\n#head.h\n#body$fredsimple\n#tail.h";

    basic_test_template("test_script_override_ecf_micro", ecf_file, expected_job_file_contents, "$");
}

///
/// @brief Verifies that job generation throws when the ecfmicro directive is misspelt.
///
ECF_TEST_CASE(test_mistyped_ecf_micro) {
    // same test as above, but we have mistyped ecf_micro. Make sure we do not ignore this.
    std::string ecf_file;
    ecf_file += "$simple$\n";
    ecf_file += "$ecf_micro &\n"; // ecfmicro has been mistyped
    ecf_file += "&include <&simple&_head.h>\n";
    ecf_file += "#body$fred&simple&\n";
    ecf_file += "&ecf_micro *\n";
    ecf_file += "*include <simple_*tail*.h>\n";

    std::string expected_job_file_contents = "simple\n#head.h\n#body$fredsimple\n#tail.h";

    basic_test_template("test_mistyped_ecf_micro", ecf_file, expected_job_file_contents, "$", false);
}

///
/// @brief Verifies that job generation throws when the file name of an include has an unmatched micro character.
///
ECF_TEST_CASE(test_include_with_variables_mismatched_micros) {
    // generate the ecf file, where include file has missmatched ecf_micro
    std::string ecf_file;
    ecf_file += "%include <%simple%_head%.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%include <simple_%tail%.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";

    basic_test_template("test_include_with_variables_mismatched_micros",
                        ecf_file,
                        expected_job_file_contents,
                        "" /*ecf_micro*/,
                        false /*expect failure*/);
}

///
/// @brief Verifies that job generation throws when an include names an undefined variable without a default value.
///
ECF_TEST_CASE(test_include_with_variable_not_defined) {
    std::string ecf_file;
    ecf_file += "%include %simple_head.h%\n";
    ecf_file += "#body\n";
    ecf_file += "%include <simple_%tail%.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";

    basic_test_template("test_include_with_variable_not_defined",
                        ecf_file,
                        expected_job_file_contents,
                        "" /*ecf_micro*/,
                        false /*expect failure*/);
}

///
/// @brief Verifies that comment and manual blocks inside a nopp block are kept in the job file.
///
ECF_TEST_CASE(test_nopp_preserves_contents) {
    std::string ecf_file;
    ecf_file += "%include <simple_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%nopp\n";
    ecf_file += "%comment\n";
    ecf_file += "--comment\n";
    ecf_file += "%end\n";
    ecf_file += "%manual\n";
    ecf_file += "--manual\n";
    ecf_file += "%end\n";
    ecf_file += "%end\n";
    ecf_file += "%include <simple_tail.h>\n";

    std::string expected_job_file_contents =
        "#head.h\n#body\n%comment\n--comment\n%end\n%manual\n--manual\n%end\n#tail.h";

    basic_test_template("test_nopp_preserves_contents", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that an ecfmicro directive inside a nopp block is kept in the job file, and does not change the
///        micro character.
///
ECF_TEST_CASE(test_nopp_preserves_contents2) {
    std::string ecf_file;
    ecf_file += "%include <simple_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%nopp\n";
    ecf_file += "%ecfmicro @\n";
    ecf_file += "%end\n";
    ecf_file += "%include <simple_tail.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body\n%ecfmicro @\n#tail.h";

    basic_test_template("test_nopp_preserves_contents2", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that comment and manual blocks, with their content, are absent from the job file.
///
ECF_TEST_CASE(test_comment_and_manual_removal) {
    std::string ecf_file;
    ecf_file += "%include <simple_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%comment\n";
    ecf_file += "--comment\n";
    ecf_file += "%end\n";
    ecf_file += "%manual\n";
    ecf_file += "--manual\n";
    ecf_file += "%end\n";
    ecf_file += "%include <simple_tail.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body\n#tail.h";

    basic_test_template("test_comment_and_manual_removal", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that job generation throws when a manual block has no end.
///
ECF_TEST_CASE(test_unterminated_manual) {
    std::string ecf_file;
    ecf_file += "%include <simple_head.h>\n";
    ecf_file += "#body\n";
    ecf_file += "%comment\n";
    ecf_file += "--comment\n";
    ecf_file += "%end\n";
    ecf_file += "%manual\n";
    ecf_file += "%include <simple_tail.h>\n";

    std::string expected_job_file_contents = "#head.h\n#body%manual\n#tail.h";

    basic_test_template("test_unterminated_manual", ecf_file, expected_job_file_contents, "", false);
}

///
/// @brief Verifies that a hash sign inside a default value is kept, and that a comment directive that does not start
///        its line is ignored.
///
ECF_TEST_CASE(test_ecf_micro_with_comments_ECFLOW_1686) {
    std::string ecf_file;
    ecf_file += "%include <simple_head.h>\n";
    ecf_file += "var=%XXXX:2 # fred%\n";
    ecf_file += "# %comment\n";
    ecf_file += "var=%X:2 # CC% # comment\n";
    ecf_file += "%include <simple_tail.h>\n";

    std::string expected_job_file_contents = "#head.h\nvar=2 # fred\n# %comment\nvar=2 # CC # comment\n#tail.h";

    basic_test_template("test_ecf_micro_with_comments_ECFLOW_1686", ecf_file, expected_job_file_contents);
}

///
/// @brief Verifies that a path of ECF_INCLUDE is resolved when it mixes a variable with a dollar sign and one between
///        micro characters.
///
ECF_TEST_CASE(test_ecf_file_resolve_single_ecf_include_with_dollar) {
    Defs d;
    suite_ptr s = d.add_suite("suite");                      // suite suite
    s->add_variable("CORE", "/path/to/core");                //   edit CORE /path/to/core
    s->add_variable("ECF_INCLUDE", "$CORE/%SUITE%/include"); //   edit ECF_INCLUDE $CORE/include
    task_ptr t1 = s->add_task("t1");                         //   task t1

    std::string ecf_file_location;
    EcfFile ecf(t1.get(), ecf_file_location);

    auto ecf_include_paths = EcfFile::get_ecf_include_paths(ecf);
    ECF_REQUIRE_EQUAL(ecf_include_paths.size(), 1u);
    ECF_REQUIRE_EQUAL(ecf_include_paths[0], "/path/to/core/suite/include");
}

///
/// @brief Verifies that a single path of ECF_INCLUDE is resolved with several variables between micro characters.
///
ECF_TEST_CASE(test_ecf_file_resolve_single_ecf_include) {
    Defs d;
    suite_ptr s = d.add_suite("suite");                       // suite suite
    s->add_variable("CORE", "/path/to/core");                 //   edit CORE /path/to/core
    s->add_variable("ECF_INCLUDE", "%CORE%/%SUITE%/include"); //   edit ECF_INCLUDE %CORE%/%SUITE%/include
    task_ptr t1 = s->add_task("t1");                          //   task t1

    std::string ecf_file_location;
    EcfFile ecf(t1.get(), ecf_file_location);

    auto ecf_include_paths = EcfFile::get_ecf_include_paths(ecf);
    ECF_REQUIRE_EQUAL(ecf_include_paths.size(), 1u);
    ECF_REQUIRE_EQUAL(ecf_include_paths[0], "/path/to/core/suite/include");
}

///
/// @brief Verifies that ECF_INCLUDE with paths separated by a colon gives each path in order, with its variables
///        substituted.
///
ECF_TEST_CASE(test_ecf_file_resolve_multiple_ecf_include) {
    Defs d;
    suite_ptr s = d.add_suite("suite");                                   // suite suite
    s->add_variable("CORE", "/path/to/core");                             //   edit CORE /path/to/core
    s->add_variable("ECF_INCLUDE", "%CORE%/%SUITE%/include:%CORE%/more"); //   edit ECF_INCLUDE %CORE%/%SUITE%...
    task_ptr t1 = s->add_task("t1");                                      //   task t1

    std::string location;
    EcfFile ecf(t1.get(), location);

    auto ecf_include_paths = EcfFile::get_ecf_include_paths(ecf);
    ECF_REQUIRE_EQUAL(ecf_include_paths.size(), 2u);
    ECF_REQUIRE_EQUAL(ecf_include_paths[0], "/path/to/core/suite/include");
    ECF_REQUIRE_EQUAL(ecf_include_paths[1], "/path/to/core/more");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
