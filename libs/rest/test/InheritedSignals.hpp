// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <csignal>

#include <boost/test/unit_test.hpp>

namespace ecf::test::rest {

///
/// @brief Whether the test program started with SIGINT ignored, as a background job of a shell script does.
///
/// Recorded before the program enters main(), and so before any test or fixture can change it. Its children inherit an
/// ignored SIGINT, which no test can then deliver to them.
///
inline const bool sigint_ignored_at_start = []() {
    struct sigaction current{};
    return ::sigaction(SIGINT, nullptr, &current) == 0 && current.sa_handler == SIG_IGN;
}();

///
/// @brief Returns whether a test that delivers SIGINT to a child of the test program can run.
///
/// Use it as the precondition of such a test: the test is skipped, with the reason, when the program started with
/// SIGINT ignored.
///
/// @param[in] id The test unit checked, supplied by Boost.Test; unused, since the answer is the same for every test.
/// @return Success when SIGINT was not ignored at the start of the program; otherwise, the reason of the skip.
///
inline boost::test_tools::assertion_result sigint_reaches_children([[maybe_unused]] boost::unit_test::test_unit_id id) {
    boost::test_tools::assertion_result result{!sigint_ignored_at_start};
    if (sigint_ignored_at_start) {
        result.message() << "the test program started with SIGINT ignored, which its children inherit";
    }
    return result;
}

} // namespace ecf::test::rest
