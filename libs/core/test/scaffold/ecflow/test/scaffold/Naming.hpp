// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <unistd.h>

#include "ecflow/test/scaffold/UnitTest.hpp"

namespace ecf::test::scaffold {

///
/// @brief Describes the running test process and, when available, the test case currently executing.
///
/// The description is a sequence of "key: value" lines, intended for artefacts left on the filesystem
/// (such as lock files), so that a leftover artefact can be traced back to the test that created it.
/// The following keys are always present: created (UTC time stamp), host, pid, cwd, executable.
/// When a test case is executing, the following keys are also present: test (the full path of the
/// test case, as accepted by --run_test), and location (the source file and line where the test case
/// is declared). Outside any test case (for example, in a global fixture), only the test key is present.
///
/// @return The description, with each line terminated by a newline
///
inline std::string describe_current_test() {
    std::ostringstream out;

    {
        auto now   = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm tm = {};
        gmtime_r(&now, &tm);
        out << "created: " << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ") << '\n';
    }
    {
        char hostname[256] = {};
        if (gethostname(hostname, sizeof(hostname) - 1) != 0) {
            std::strcpy(hostname, "unknown");
        }
        out << "host: " << hostname << '\n';
    }
    out << "pid: " << getpid() << '\n';
    {
        std::error_code ec;
        auto cwd = std::filesystem::current_path(ec);
        out << "cwd: " << (ec ? std::string{"unknown"} : cwd.string()) << '\n';
    }
    { out << "executable: " << (program().argc > 0 ? program().argv[0] : "unknown") << '\n'; }
    if (const auto test = current_test()) {
        out << "test: " << test->path << '\n';
        out << "location: " << test->file << ':' << test->line << '\n';
    }
    else {
        out << "test: (outside any test case)\n";
    }

    return out.str();
}

} // namespace ecf::test::scaffold

// NOLINTBEGIN(bugprone-macro-parentheses)
#define ECF_TEST_DBG(ARGS)                         \
    do {                                           \
        std::cout << " +++ " << ARGS << std::endl; \
    } while (0)

#define ECF_TEST_ERR(ARGS)                         \
    do {                                           \
        std::cerr << " +++ " << ARGS << std::endl; \
    } while (0)
// NOLINTEND(bugprone-macro-parentheses)
