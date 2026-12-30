// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/File.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/simulator/Simulator.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Simulator)

ECF_TEST_SUITE(T_Simulator)

void simulate(const std::string& directory, bool pass) {
    auto full_path = fs::absolute(directory);

    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));

    // std::cout << "\nIn directory: " << full_path.directory_string() << "\n\n";
    fs::directory_iterator end_iter;
    for (fs::directory_iterator dir_itr(full_path); dir_itr != end_iter; ++dir_itr) {

        try {
            fs::path relPath(directory + "/" + dir_itr->path().filename().string());

            // recurse down directories
            if (is_directory(dir_itr->status())) {
                simulate(relPath.string(), pass);
                continue;
            }

            // Only simulate file with .def file extension, i.e. ignore log files.
            // cout << "path = " << relPath << "\n";
            if (File::getExt(relPath.filename().string()) != "def" &&
                File::getExt(relPath.filename().string()) != "got") {
                continue;
            }

            // std::cout << "...............Simulating file " << relPath.string() << "\n";
            Simulator simulator;
            std::string errorMsg;
            bool simPass = simulator.run(relPath.string(), errorMsg);
            if (pass) {
                // Test expected to pass
                ECF_CHECKM(simPass, {"Simulator expected to pass for ", relPath, "\n", errorMsg});
            }
            else {
                // test expected to fail
                ECF_CHECKM(!simPass, {"Simulator expected to fail for ", relPath, "\n", errorMsg});
            }

            // remove generated log file. Comment out to debug
            std::string logFileName = relPath.string() + ".log";
            fs::remove(logFileName);
        }
        catch (const std::exception& ex) {
            std::cout << dir_itr->path().filename() << " " << ex.what() << std::endl;
        }
    }
}

///
/// @brief Verifies that the simulation succeeds for each definition file in the directory of good definitions.
///
ECF_TEST_CASE(test_simulate_good_defs) {
    std::cout << "Simulator:: ...test_simulate_good_defs\n";

    std::string path = File::test_data("libs/test/simulator/test/data/good_defs", "libs/test/simulator");

    // All the defs in this directory are expected to pass
    simulate(path, true);
}

///
/// @brief Verifies that the simulation fails for each definition file in the directory of bad definitions.
///
ECF_TEST_CASE(test_simulate_bad_defs) {
    std::cout << "Simulator:: ...test_simulate_bad_defs\n";

    std::string path = File::test_data("libs/test/simulator/test/data/bad_defs", "libs/test/simulator");

    // All the defs in this directory are expected to fail
    simulate(path, false);

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
