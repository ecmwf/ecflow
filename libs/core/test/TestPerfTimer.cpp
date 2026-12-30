// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_PerfTimer)

static void func(int const count = 100000) {
    for (int i = 0; i < count; i++) {
        std::string s = std::string("fred");
        s += ecf::convert_to<std::string>(i);
    }
}

///
/// @brief Runs a function under FunctionPerformanceTimer with several time units, without checking the measured
///        durations.
///
ECF_TEST_CASE(test_perf_with_chrono) {
    [[maybe_unused]] auto t = ecf::FunctionPerformanceTimer<>::duration(func, 100000);

    // This does not work, i.e., calling func with no arguments ?? with our hacked invoke, wait till c++ 17
    // auto t0= perf_timer<std::chrono::nanoseconds>::duration(func);

    [[maybe_unused]] auto t1 = ecf::FunctionPerformanceTimer<std::chrono::nanoseconds>::duration(func, 10);
    [[maybe_unused]] auto t2 = ecf::FunctionPerformanceTimer<std::chrono::microseconds>::duration(func, 100);
    [[maybe_unused]] auto t3 = ecf::FunctionPerformanceTimer<std::chrono::milliseconds>::duration(func, 100000);

#if PRINT_TIMING_RESULTS
    ECF_TEST_DBG("   " << std::chrono::duration<double, std::micro>(t).count() << " micro");
    ECF_TEST_DBG("   " << std::chrono::duration<double, std::milli>(t).count() << " milli");
    ECF_TEST_DBG("   " << std::chrono::duration<double, std::nano>(t).count() << " nano");
    ECF_TEST_DBG("   " << std::chrono::duration<double, std::milli>(t1 + t2 + t3).count() << " milli");
#endif

    ECF_CHECKM(true, "dummy to keep unit test happy");
}

///
/// @brief Runs Timer with four time units and prints the elapsed times, without checking them.
///
ECF_TEST_CASE(test_chrono_timer) {
    {
        Timer<std::chrono::milliseconds> timer;
        func();
        timer.elapsed("   func with default args , milliseconds");

#if PRINT_TIMING_RESULTS
        using namespace std::chrono;
        ECF_TEST_DBG("    " << duration<double, std::micro>(timer.elapsed()).count() << " micro");
        ECF_TEST_DBG("    " << duration<double, std::milli>(timer.elapsed()).count() << " milli");
        ECF_TEST_DBG("    " << duration<double, std::nano>(timer.elapsed()).count() << " nano");
#endif
    }
    {
        Timer<std::chrono::microseconds> timer;
        func();
        timer.elapsed("   func with default args , microseconds");
    }
    {
        Timer<std::chrono::nanoseconds> timer;
        func();
        timer.elapsed("   func with default args , nanoseconds");
    }
    {
        Timer<std::chrono::seconds> timer;
        func();
        timer.elapsed("   func with default args , seconds");
    }
    ECF_CHECKM(true, "dummy to keep unit test happy");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
