// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/Result.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

enum class some_error_t { io_error, unknown_error };

inline std::ostream& operator<<(std::ostream& os, const some_error_t& error) {
    os << "error_t(" << static_cast<int>(error) << ")";
    return os;
}

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Result)

///
/// @brief Verifies that a successful result is ok and holds the given value, for an integer and a string.
///
ECF_TEST_CASE(test_create_successful_result) {
    {
        const auto result = ecf::Result<int, some_error_t>::success(42);
        ECF_CHECK(result.ok());
        ECF_CHECK_EQUAL(result.value(), 42);
    }
    {
        const auto result = ecf::Result<std::string, some_error_t>::success("hello");
        ECF_CHECK(result.ok());
        ECF_CHECK_EQUAL(result.value(), std::string("hello"));
    }
}

///
/// @brief Verifies that a failed result is not ok and holds the given reason, either an enumerator or a string.
///
ECF_TEST_CASE(test_create_unsuccessful_result) {
    {
        const auto result = ecf::Result<int, some_error_t>::failure(some_error_t::io_error);
        ECF_CHECK(!result.ok());
        ECF_CHECK_EQUAL(result.reason(), some_error_t::io_error);
    }
    {
        const auto result = ecf::Result<std::string, some_error_t>::failure(some_error_t::unknown_error);
        ECF_CHECK(!result.ok());
        ECF_CHECK_EQUAL(result.reason(), some_error_t::unknown_error);
    }

    {
        const auto result = ecf::Result<std::string, std::string>::failure(std::string{"description"});
        ECF_CHECK(!result.ok());
        ECF_CHECK_EQUAL(result.reason(), "description");
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
