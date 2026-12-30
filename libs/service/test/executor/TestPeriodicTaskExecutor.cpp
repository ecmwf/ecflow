// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>

#include "ecflow/service/executor/PeriodicTaskExecutor.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Aviso)

ECF_TEST_SUITE(T_PeriodicTaskExecutor)

///
/// @brief Verifies that a periodic task executor refuses to start with a period of 100 ms, shorter than its polling
///        time.
///
ECF_TEST_CASE(test_with_invalid_expiry) {
    ecf::service::executor::PeriodicTaskExecutor executor([](const std::chrono::system_clock::time_point& now) {});
    ECF_CHECK_THROW(executor.start(std::chrono::milliseconds(100)), ecf::service::executor::InvalidExecutorArgument);
}

///
/// @brief Verifies that a task configured with a two-second period runs four times before the executor is stopped after
///        seven seconds.
///
ECF_TEST_CASE(test_start_stop) {
    int counter = 0;
    ecf::service::executor::PeriodicTaskExecutor executor(
        [&counter](const std::chrono::system_clock::time_point& now) { ++counter; });
    executor.start(std::chrono::seconds(2));
    std::this_thread::sleep_for(std::chrono::seconds(7));
    executor.stop();
    ECF_CHECK_EQUAL(counter, 4);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
