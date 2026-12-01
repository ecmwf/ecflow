// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <chrono>
    #include <fstream>
    #include <sstream>
    #include <string>
    #include <vector>

    #include <boost/test/unit_test.hpp>

    #include "ecflow/attribute/PersonaAttr.hpp"
    #include "ecflow/core/File.hpp"
    #include "ecflow/core/Log.hpp"
    #include "ecflow/node/Defs.hpp"
    #include "ecflow/node/Flag.hpp"
    #include "ecflow/node/Signal.hpp"
    #include "ecflow/node/Suite.hpp"
    #include "ecflow/node/System.hpp"
    #include "ecflow/node/Task.hpp"
    #include "ecflow/test/scaffold/Naming.hpp"
    #include "ecflow/test/scaffold/TestLog.hpp"

using namespace ecf::test::persona;

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_System)

///
/// @brief With Personas enabled, System runs a command as its Persona, resolved in the account database of the
///        system, then collects its termination and reports its failure as for a command run as the server account
///        (R-EXE-0800).
///
BOOST_AUTO_TEST_CASE(test_command_of_a_persona_is_collected_and_reported) {
    ECF_NAME_THIS_TEST();

    AccountDirectory shared(server_account, 01777);
    InProcess harness;
    const int status = harness.run([&](const fs::path& observations) {
        const auto log_path = (observations / "system.log").string();
        ecf::test::scaffold::TestLog log(log_path);
        ecf::System::Configuration configuration;
        configuration.log_commands     = true;
        configuration.personas_enabled = true;
        auto* system                   = ecf::System::instance();
        system->set_configuration(configuration);
        auto defs = Defs::create();
        auto task = defs->add_suite("s")->add_task("t");
        system->setDefs(defs);

        const auto persona    = ecf::PersonaAttr::create(alice);
        const std::string cmd = "id -u > '" + (shared.path() / "uid").string() + "'; exit 3";
        std::string error;
        if (!system->spawn(ecf::System::ECF_JOB_CMD, cmd, cmd, {}, "/s/t", error, &persona)) {
            throw std::runtime_error("System::spawn failed: " + error);
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (system->process() != 0) {
            if (std::chrono::steady_clock::now() > deadline) {
                throw std::runtime_error("The command did not terminate");
            }
            ecf::Signal unblock_on_destruction_then_reblock;
            system->processTerminatedChildren();
        }
        ecf::Log::instance()->flush_only();
        std::string contents;
        ecf::File::open(log_path, contents);
        std::ofstream(observations / "log") << contents;
        std::ofstream(observations / "task") << NState::toString(task->state()) << "\n"
                                             << task->get_flag().is_set(ecf::Flag::JOBCMD_FAILED) << "\n"
                                             << task->abortedReason();
        ecf::System::destroy();
        return 0;
    });
    BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << harness.observation("harness.error"));

    BOOST_CHECK_EQUAL(read_file(shared.path() / "uid"), std::to_string(ids_of(alice).first) + "\n");
    const auto log = harness.observation("log");
    BOOST_CHECK_MESSAGE(log.find("path(/s/t) status(3)") != std::string::npos, log);
    BOOST_CHECK_MESSAGE(log.find("path(/s/t) exited with status 3") != std::string::npos, log);
    // The task is failed as for a command run as the server account: aborted, its flag set, with the reason
    const auto task = harness.observation("task");
    BOOST_CHECK_MESSAGE(task.rfind("aborted\n1\n", 0) == 0, task);
    BOOST_CHECK_MESSAGE(task.find("exited with status 3") != std::string::npos, task);
}

///
/// @brief In a server, every thread blocks SIGCHLD, so that only the end of a job-generation pass, which unblocks it,
///        collects the children (D26); the server runs a single thread once ready, today, and any later one inherits
///        the block.
///
BOOST_AUTO_TEST_CASE(test_every_thread_of_the_server_blocks_sigchld) {
    ECF_NAME_THIS_TEST();

    LaunchedServer server(Launch{});
    server.require_ready();

    const std::string tasks = "/proc/" + std::to_string(server.pid()) + "/task";
    std::vector<std::string> threads;
    for (const auto& entry : fs::directory_iterator(tasks)) {
        threads.push_back(entry.path().filename().string());
    }
    BOOST_REQUIRE(!threads.empty());
    const unsigned long long sigchld = 1ULL << (SIGCHLD - 1);
    for (const auto& thread : threads) {
        const auto status = read_file(fs::path(tasks) / thread / "status");
        std::istringstream lines(status);
        std::string blocked;
        for (std::string line; std::getline(lines, line);) {
            if (line.rfind("SigBlk:", 0) == 0) {
                blocked = line.substr(7);
            }
        }
        BOOST_TEST_CONTEXT("thread " << thread) {
            BOOST_REQUIRE(!blocked.empty());
            BOOST_CHECK((std::stoull(blocked, nullptr, 16) & sigchld) != 0);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
