// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <set>

#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

void findVariable(std::string& line, std::set<std::string>& variables) {
    // scan for variables
    // edit SMSFETCH "/home/ma/map/sms/smsfectch -F %ECF_FILES% -I %ECF_INCLUDE%"
    // We can also have
    //
    // "%<VAR>:<substitute>% i.e if VAR exist use it, else use substitute
    //
    // i.e VAR is defined as BILL
    //  %VAR:fred --f%  will either be "BILL" or if VAR is not defined "fred --f"
    while (true) {
        size_t firstPercentPos = line.find(Ecf::MICRO());
        if (firstPercentPos == std::string::npos) {
            break;
        }
        size_t secondPercentPos = line.find(Ecf::MICRO(), firstPercentPos + 1);
        if (secondPercentPos == std::string::npos) {
            break;
        }
        if (secondPercentPos - firstPercentPos <= 1) {
            break; // handle %% with no characters in between
        }

        std::string percentVar(line.begin() + firstPercentPos + 1, line.begin() + secondPercentPos);

        size_t firstColon = percentVar.find(':');
        if (firstColon != std::string::npos) {
            std::string var(percentVar.begin(), percentVar.begin() + firstColon);
            percentVar = var;
        }

        // Ignore auto-generated variables
        if (percentVar.find("ECF_") == std::string::npos && percentVar != "DATE" && percentVar != "DAY" &&
            percentVar != "DD" && percentVar != "DOW" && percentVar != "DOY" && percentVar != "MM" &&
            percentVar != "MONTH" && percentVar != "YYYY" && percentVar != "TASK" && percentVar != "FAMILY" &&
            percentVar != "FAMILY1" && percentVar != "SUITE") {
            variables.insert(percentVar);
        }

        // std::cerr << "line before delete " << line << "\n";
        line.erase(firstPercentPos, secondPercentPos - firstPercentPos + 1);
        // std::cerr << "line after delete " << line << "\n";
    }
}

void autoDiscoverVariables(const std::string& directory, std::set<std::string>& variables) {
    auto full_path = fs::absolute(directory);

    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));

    // std::cout << "\nIn directory: " << full_path << "\n\n";
    fs::directory_iterator end_iter;
    for (fs::directory_iterator dir_itr(full_path); dir_itr != end_iter; ++dir_itr) {
        try {
            fs::path relPath(directory + "/" + dir_itr->path().filename().string());

            // recurse down directories
            if (fs::is_directory(dir_itr->status())) {
                autoDiscoverVariables(relPath.string(), variables);
                continue;
            }
            // std::cout << "......autoDiscoverVariables for file " << relPath.string() << "\n";
            if (relPath.extension() != ".h") {
                continue; // Only look at .h files
            }

            // open the file, and find variables.
            std::vector<std::string> lines;
            if (File::splitFileIntoLines(relPath.string(), lines)) {
                for (auto& line : lines) {
                    findVariable(line, variables);
                }
            }
        }
        catch (const std::exception& ex) {
            std::cout << "Exception::" << dir_itr->path().filename() << " " << ex.what() << std::endl;
        }
    }
}

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_PreProcessing)

// *Auto* discover the good/bad sms files
void test_sms_preprocessing(const std::string& directory, bool pass) {
    // SET ECF_HOME
    std::string ecf_home = directory;

    auto full_path = fs::absolute(directory);
    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));

    // Create a defs file, where the task name mirrors the sms files in the given directory
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("suite");
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_INCLUDE, "$ECF_HOME/includes"));
        suite->addVariable(Variable::new_variable(ecf::environment::ECF_OUT, "$ECF_HOME"));
        suite->addVariable(Variable::new_variable("SLEEPTIME", "10"));
        family_ptr fam = suite->add_family("family");

        // for operations auto discover the variables used in the header files and give
        // them a dummy value. This would allow the test to pass when doing
        // variable substitution. hence if variable substitution fails its likely to be
        // a bug in autoDiscoverVariables
        std::set<std::string> discoveredVariables;
        autoDiscoverVariables(ecf_home + "/includes", discoveredVariables);
        for (const std::string& var : discoveredVariables) {
            // 			cerr << "autoDiscoverVariables = " << var << "\n";
            suite->addVariable(Variable::new_variable(var, "gobblygook"));
        }

        // std::cout << "\nIn directory: " << full_path.directory_string() << "\n\n";
        fs::directory_iterator end_iter;
        for (fs::directory_iterator dir_itr(full_path); dir_itr != end_iter; ++dir_itr) {
            try {
                fs::path relPath(directory + "/" + dir_itr->path().filename().string());

                // Ignore directories were only interested in .ecf files.
                if (fs::is_directory(relPath)) {
                    continue;
                }
                if (File::getExt(relPath.filename().string()) != "ecf") {
                    continue; // ignore other files
                }

                // std::cout << "......Parsing file " << relPath.string() << "\n";
                // std::cout << "      adding task name " << relPath.leaf() << "\n";
                fam->add_task(relPath.stem().string());
            }
            catch (const std::exception& ex) {
                std::cout << "Exception " << dir_itr->path().filename() << " " << ex.what() << std::endl;
            }
        }
        // cerr << "The defs\n" << theDefs << "\n";
    }

    // get all the task
    auto tasks = ecf::get_all_tasks(theDefs);

    // Override ECF_HOME.   ECF_HOME is need to locate the ecf files
    theDefs.server_state().add_or_update_user_variables(ecf::environment::ECF_HOME, ecf_home);

    /// begin , will cause creation of generated variables. The generated variables
    /// are used in client scripts(sms) and used to locate the sms files
    theDefs.beginAll();

    // Test Job creator, this will pre-process and perform variable substitution on ecf files
    for (auto task : tasks) {

        // cout << "  task " << t->absNodePath() << "\n";
        JobsParam jobsParam; // create jobs =  false, spawn_jobs = false
        bool ok = task->submitJob(jobsParam);

        if (pass) { // Test expected to pass
            ECF_CHECKM(ok, {"Failed to create jobs. ", jobsParam.getErrorMsg()});
        }
        else { // test expected to fail
            ECF_CHECKM(!ok, {"Expected failure ", jobsParam.getErrorMsg()});
            ECF_CHECKM(!ok, {"expected no passes but found ", task->absNodePath(), " passes"});
            // cerr << "\n" << jobsParam.getErrorMsg() << " \n"; // un-comment to ensure correct error message
        }
    }
}

///
/// @brief Verifies that every script of the directory of good scripts is pre-processed and its variables substituted
///        without error.
///
ECF_TEST_CASE(test_good_sms) {
    std::string path = File::test_data("libs/node/test/data/SMSHOME2/good", "libs/node");

    // All the sms in this directory are expected to pass
    test_sms_preprocessing(path, true);
}

///
/// @brief Verifies that every script of the directory of bad scripts, which includes recursive includes, fails to be
///        pre-processed.
///
ECF_TEST_CASE(test_bad_sms) {
    std::string path = File::test_data("libs/node/test/data/SMSHOME2/bad", "libs/node");

    // All the sms in this directory are expected to fail
    test_sms_preprocessing(path, false);

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
