// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iostream>

#include "TestUtil.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/simulator/Simulator.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Simulator)

ECF_TEST_SUITE(T_SingleSimulator)

///
/// @brief Verifies that the simulator reports a deadlock between two tasks as a failure, in the single-simulation
///        executable (disabled by default).
///
ECF_TEST_CASE(test_analysys, *ecf::test::disabled()) {
    std::cout << "Simulator:: ...test_analysys\n";
    // suite suite
    //   family family
    //     task t1
    //       trigger t2 == complete
    //     task t2
    //       trigger t1 == complete
    //   endfamily
    // endsuite

    // This simulation is expected to fail, since we have a deadlock/ race condition
    // It will produce a defs.depth and defs.flat files. Make sure to remove them
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_analysys");
        family_ptr fam  = suite->add_family("family");

        task_ptr task1 = fam->add_task("t1");
        task1->add_trigger("t2 == complete");

        task_ptr task2 = fam->add_task("t2");
        task2->add_trigger("t1 == complete");

        //    cout << theDefs << "\n";
    }

    Simulator simulator;
    std::string errorMsg;
    ECF_CHECKM(!simulator.run(theDefs, findTestDataLocation("test_analysys.def"), errorMsg), errorMsg);

    // remove generated log file. Comment out to debug
    std::string logFileName = findTestDataLocation("test_analysys.def") + ".log";
    fs::remove(logFileName);

    // cout << theDefs << "\n";
    fs::remove("defs.depth");
    fs::remove("defs.flat");

    /// Destroy singleton's to avoid valgrind from complaining
    System::destroy();
}

///
/// @brief Verifies that the simulation of one definition file, with a day attribute on a task and times on its family,
///        succeeds.
///
ECF_TEST_CASE(test_single_from_file) {
    std::cout << "Simulator:: ...test_single_from_file\n";

    std::string path = File::test_data("libs/test/simulator/test/data/good_defs/day/family.def", "libs/test/simulator");

    Simulator simulator;
    std::string errorMsg;
    bool passed = simulator.run(path, errorMsg);

    ECF_REQUIREM(passed, {path, " failed simulation \n", errorMsg});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
