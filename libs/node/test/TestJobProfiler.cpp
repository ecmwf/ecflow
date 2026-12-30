// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstring>
#include <iostream>

#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using ecf::test::scaffold::TestLog;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_JobProfiler)

///
/// @brief Verifies that a job generation slower than the task threshold, forced here by a negative submit interval, is
///        reported in the log as exceeding ECF_TASK_THRESHOLD.
///
ECF_TEST_CASE(test_job_profiler) {
    // delete the log file if it exists.
    std::string log_path = File::test_data("libs/node/test/logfile.txt", "libs/node");
    fs::remove(log_path);
    ECF_CHECKM(!fs::exists(log_path), {"log file ", log_path, " not deleted "});

    // Create a new log, file, we will look in here to see if job profiling is working
    // Hence this test relies on output to be flushed
    TestLog test_log(log_path); // will create log file, and destroy log and remove file at end of scope

    // SET ECF_HOME, re-use exist test of directory and scripts
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("suite");
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE,
                                                  File::test_data("libs/node/test/data/includes", "libs/node")));
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_HOME,
                                                  File::test_data("libs/node/test/data/SMSHOME", "libs/node")));
        suite->addVariable(Variable::new_variable("SLEEPTIME", "10"));
        family_ptr fam = suite->add_family("family");
        fam->add_task("t1");
    }
    // cerr << theDefs << "\n";

    // begin , will cause creation of generated variables. The generated variables
    // are use in client scripts and used to locate the ecf files
    theDefs.beginAll();

    // By setting submitJobsInterval to -1, we enable the jobs profiling testing
    // createJobs enables us to ensure job size is profiled
    // spawn jobs set to false, do not create a separate process to spawn jobs
    JobsParam jobParam(-1 /*submitJobsInterval*/, true /*createJobs*/, false /* spawn jobs */);
    Jobs job(&theDefs);
    bool ok = job.generate(jobParam);
    ECF_CHECKM(ok, {"generate failed: ", jobParam.getErrorMsg()});

    // Check the log file, has the profiling
    Log::instance()->flush_only();
    std::string log_file_contents;
    ECF_CHECKM(File::open(log_path, log_file_contents),
               {"Could not open log file at ", log_path, " (", strerror(errno), ")"});
    ECF_CHECKM(!log_file_contents.empty(), "log file is is empty ?");
    ECF_CHECKM(log_file_contents.find("Exceeds ECF_TASK_THRESHOLD") != std::string::npos,
               "Exceeds ECF_TASK_THRESHOLD  not in profile");

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
