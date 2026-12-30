// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>

#include "ecflow/service/mirror/MirrorService.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Mirror)

ECF_TEST_SUITE(T_MirrorController)

///
/// @brief Verifies that a mirror controller with one subscription to an unreachable host can be started, stopped and
///        terminated without throwing.
///
ECF_TEST_CASE(can_create_start_and_stop_mirror_controller) {
    using namespace ecf::service::mirror;

    MirrorController controller;

    controller.subscribe(MirrorRequest{"/path/to/node:mirror", "path", "host", "1234", 60, true, "auth"});

    controller.start();

    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    controller.stop();
    controller.terminate();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
