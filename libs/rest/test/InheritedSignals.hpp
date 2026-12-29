// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <csignal>

#include "ecflow/test/scaffold/UnitTest.hpp"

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
/// @return Satisfied when SIGINT was not ignored at the start of the program; otherwise, the reason of the skip.
///
inline Precondition sigint_reaches_children() {
    return {!sigint_ignored_at_start, "the test program started with SIGINT ignored, which its children inherit"};
}

} // namespace ecf::test::rest
