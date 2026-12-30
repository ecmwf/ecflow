// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iterator> // std::ostream_iterator
#include <string>

#include "ecflow/core/NodePath.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_NodePath)

///
/// @brief Verifies that a node path is split into its names, ignoring leading, trailing and repeated slashes.
///
ECF_TEST_CASE(test_unix_path_extractor) {
    struct tc
    {
        std::string path;
        std::vector<std::string> expected;
    };

    std::vector<tc> test_cases = {{"suite", {"suite"}},
                                  {"/suite", {"suite"}},
                                  {"/suite/family/task", {"suite", "family", "task"}},
                                  {"/suite/family/task/", {"suite", "family", "task"}},
                                  {"/suite///family////task", {"suite", "family", "task"}},
                                  {"/suite///family////task//", {"suite", "family", "task"}},
                                  {"//suite///family////task//", {"suite", "family", "task"}},
                                  {"///suite///family////task//", {"suite", "family", "task"}},
                                  {"///suite///family////task///", {"suite", "family", "task"}}};

    for (const auto& tc : test_cases) {

        std::vector<std::string> actual;
        ecf::node::split_path(tc.path, actual);
        ECF_CHECKM(actual == tc.expected,
                   {"Splitting ",
                    tc.path,
                    ", expected ",
                    ecf::algorithm::as_string(tc.expected),
                    ", found ",
                    ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that the host and port are extracted from a path with or without slashes and node names, and that
///        the extraction fails if either is missing.
///
ECF_TEST_CASE(test_extractHostPort) {
    struct tc
    {
        std::string path;
        bool expected;
        std::string expected_host;
        std::string expected_port;
    };

    std::vector<tc> test_cases = {{"", false, "", ""},
                                  {"Apath", false, "", ""},
                                  {" : ", false, "", ""},
                                  {"host:", false, "host", ""},
                                  {":port", false, "", "port"},
                                  {"host:port", true, "host", "port"},
                                  {"//host:port", true, "host", "port"},
                                  {"//host:port/", true, "host", "port"},
                                  {"//host:port/suite", true, "host", "port"},
                                  {"//host:port/suite/family/task", true, "host", "port"}};

    for (const auto& tc : test_cases) {
        std::string actual_host;
        std::string actual_port;
        auto actual = ecf::node::extract_host_and_port_from_path(tc.path, actual_host, actual_port);

        ECF_REQUIREM(actual == tc.expected, {"For path ", tc.path, ", expected ", tc.expected, " found ", actual});

        ECF_REQUIREM(actual_host == tc.expected_host,
                     {"For path '", tc.path, "', expected host '", tc.expected_host, "' found '", actual_host, "'"});
        ECF_REQUIREM(actual_port == tc.expected_port,
                     {"For path '", tc.path, "', expected port '", tc.expected_port, "' found '", actual_port, "'"});
    }
}

///
/// @brief Prints the time taken to split a long node path ten million times, without checking it; the test is disabled
///        by default.
///
ECF_TEST_CASE(test_NodePath_perf, *ecf::test::disabled()) {
    // Timing using:
    //    StringSplitter : 6.35
    //    Str::split     : 8.64

    ecf::ScopedPerformanceTimer timer;
    int n = 10000000;
    std::vector<std::string> thePath;
    thePath.reserve(20);
    for (int i = 0; i < n; i++) {
        thePath.clear();
        ecf::node::split_path("/this/is/a/test/string/that/will/be/used/to/check/perf/of/node/path/extraction",
                              thePath);
    }
    ECF_TEST_DBG("Timing for " << n << " NodePath is  " << timer);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
