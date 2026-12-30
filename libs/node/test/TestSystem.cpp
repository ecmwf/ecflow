// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/node/Signal.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_System)

///
/// @brief Verifies that a command spawned by System runs, creates its output file and is reaped when it terminates.
///
ECF_TEST_CASE(test_system) {
    std::string file = "test_system.log";
    std::string cmd  = "echo sat siri akal dunyia > " + file;

    std::string errorMsg;
    ECF_REQUIREM(System::instance()->spawn(System::ECF_STATUS_CMD, cmd, cmd, {}, "", errorMsg),
                 {"System::instance()->spawn() failed: ", errorMsg});
    while (System::instance()->process() != 0) {
        // Capture child process termination. Child sends SIGNAl SIGCHLD, caught by parent
        Signal unblock_on_desctruction_then_reblock;
        // sleep(1); // Need to wait for child termination()
        System::instance()->processTerminatedChildren();
    }

    ECF_CHECKM(fs::exists(file), {"Expected cmd(", cmd, ") to produce a file ", file});

    fs::remove(file); // Remove the file. Comment out for debugging
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
