// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>

#include "ecflow/core/Environment.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// @brief Returns whether the test cases of the address sanitizer have to run.
///
/// @return True when the environment variable ECF_TEST_SANITIZER_AS is defined
///
static bool is_sanitizer_available() {

    /*
     * This condition is used to skip the test if the sanitizer is not available.
     *
     * The implementation to skip a test is currently to short-circuit into early termination.
     * A better approach would be to use the ecf::test::precondition() decorator to skip the test based on
     * a runtime condition.
     */

    bool is_available = ecf::environment::has("ECF_TEST_SANITIZER_AS");
    return is_available;
}

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_SanitizerAS)

bool bool_returning_function() {
    return true;
}
int integer_returning_function() {
    return 3;
}

#if defined(__GNUC__) and !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif

// *** This test does not seem work with address sanitiser ****

///
/// @brief Reads and writes a variable out of its scope, for the address sanitizer to report, only when
///        ECF_TEST_SANITIZER_AS is defined; checks no result.
///
ECF_TEST_CASE(test_sanitizer_use_of_out_of_scope_stack_memory) {
    if (!is_sanitizer_available()) {
        return;
    }

    int* pointer = nullptr;
    if (bool_returning_function()) {
        int value = integer_returning_function();
        pointer   = &value;
    }
    std::cout << "dodgy pointer:" << *pointer << "\n"; // Error: invalid access of stack memory out of declaration scope
    *pointer = 42;
    std::cout << "dodgy pointer:" << *pointer << "\n";
    ECF_CHECKM(true, "the test case has at least one assertion");
}

#if defined(__GNUC__) and !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

#if defined(__GNUC__) and !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Warray-bounds"
#endif

///
/// @brief Reads past the end of a vector, for the address sanitizer to report, only when ECF_TEST_SANITIZER_AS is
///        defined; checks no result.
///
ECF_TEST_CASE(test_sanitizer_vector_overflow) {
    if (!is_sanitizer_available()) {
        return;
    }

    // This check detects when a libc++ container is accessed beyond the region [container.begin(), container.end())
    // — even when the accessed memory is in a heap-allocated buffer used internally by a container.

    // the following example, the vector variable has valid indexes in the range [0, 2], but is accessed at index 3,
    // causing an overflow.
    std::vector<int> vector{0, 1, 2};
    auto* pointer = &vector[0];
    std::cout << pointer[3]; // Error: out of bounds access for vector
    ECF_CHECKM(true, "the test case has at least one assertion");
}

#if defined(__GNUC__) and !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
