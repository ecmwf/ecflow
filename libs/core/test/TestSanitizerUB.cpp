// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cstdlib>

#include "ecflow/core/Environment.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// @brief Returns whether the test cases of the undefined behaviour sanitizer have to run.
///
/// @return True when the environment variable ECF_TEST_SANITIZER_UB is defined
///
static bool is_sanitizer_available() {

    /*
     * This condition is used to skip the test if the sanitizer is not available.
     *
     * The implementation to skip a test is currently to short-circuit into early termination.
     * A better approach would be to use the ecf::test::precondition() decorator to skip the test based on
     * a runtime condition.
     */

    bool is_available = ecf::environment::has("ECF_TEST_SANITIZER_UB");
    return is_available;
}

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_SanitizerUB)

struct Base
{
    int pad1{0};
};
struct Derived : Base
{
    int pad2{0};
};
Derived* getDerived() {
    return static_cast<Derived*>(new Base); // Error: invalid downcast
}

#if defined(__GNUC__) and !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Warray-bounds"
#endif

///
/// @brief Reads a member through an invalid downcast, for the undefined behaviour sanitizer to report, only when
///        ECF_TEST_SANITIZER_UB is defined; checks no result.
///
ECF_TEST_CASE(test_sanitizer_invalid_object_size) {
    if (!is_sanitizer_available()) {
        return;
    }

    // This check detects pointer casts in which the size of the source type is less than the size of the
    // destination type. Using the result of such a cast to access out-of-bounds data has undefined behaviour
    std::cout << getDerived()->pad2 << "\n";
    ECF_CHECKM(true, "the test case has at least one assertion");
}

#if defined(__GNUC__) and !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

///
/// @brief Writes through a misaligned structure pointer, for the undefined behaviour sanitizer to report, and reads the
///        value back, only when ECF_TEST_SANITIZER_UB is defined.
///
ECF_TEST_CASE(test_sanitizer_misaligned_structure_pointer_assignment) {
    if (!is_sanitizer_available()) {
        return;
    }

    // In the following example, the pointer variable is required to have 8-byte alignment, but is only 1-byte

    struct A
    {
        int32_t i32;
        int64_t i64;
    };
    int8_t* buffer    = new int8_t[32];
    struct A* pointer = reinterpret_cast<struct A*>(buffer + 1);
    pointer->i32      = 7; // Error: pointer is misaligned

    ECF_CHECKM(pointer->i32 == 7, "expected error");

    // solution
    // One solution is to mark the struct as packed. In the following example, the A structure is packed,
    // preventing the compiler from adding padding between members.
    // struct A { ... } __attribute__((packed));
    ECF_CHECKM(true, "the test case has at least one assertion");
}

///
/// @brief Writes past the end of an array, for the undefined behaviour sanitizer to report, only when
///        ECF_TEST_SANITIZER_UB is defined; checks only that no exception is thrown.
///
ECF_TEST_CASE(test_sanitizer_out_of_bounds_array_access) {
    if (!is_sanitizer_available()) {
        return;
    }

    // This check detects out-of-bounds access of arrays with fixed or variable-length sizes.
    // Out-of-bounds array accesses have undefined behaviour, and can result in crashes or incorrect program output.
    std::array<int, 5> array = {0, 1, 2, 3, 4};
    for (int i = 0; i <= 5; ++i) {
        array[i] += 1; // Error: out-of-bounds access on the last iteration
        ECF_REQUIRE_NO_THROW(array[i] += 1);
    }
}

struct A
{
    int x;
    int getX() {
        //        if (!this) { // Warning: redundant null check may be removed
        //            return 0;
        //        }
        return x; // Warning: 'this' pointer is null, but is dereferenced here
    }
};

///
/// @brief Calls a member function through a null pointer, for the undefined behaviour sanitizer to report, only when
///        ECF_TEST_SANITIZER_UB is defined.
///
ECF_TEST_CASE(test_sanitizer_member_access_through_null_pointer) {
    if (!is_sanitizer_available()) {
        return;
    }

    A* a  = nullptr;
    int x = a->getX(); // Error: member access through null pointer
    ECF_CHECKM(x, "the test case has at least one assertion");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
