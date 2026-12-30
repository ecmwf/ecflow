// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "ecflow/core/Collections.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Collections)

///
/// @brief Verifies that the reversed adapter visits every element of a vector from last to first.
///
ECF_TEST_CASE(can_reverse_iterate_a_vector) {
    std::vector<int> values{1, 2, 3, 4, 5};

    std::vector<int> collected;
    for (auto& v : ecf::collections::reversed(values)) {
        collected.push_back(v);
    }

    std::vector<int> expected{5, 4, 3, 2, 1};
    ECF_CHECK_EQUAL(collected.size(), 5u);
    ECF_CHECK_EQUAL_COLLECTIONS(collected.begin(), collected.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that the reversed adapter visits nothing for an empty vector.
///
ECF_TEST_CASE(can_reverse_iterate_an_empty_vector) {
    std::vector<int> values;

    int count = 0;
    for ([[maybe_unused]] auto& v : ecf::collections::reversed(values)) {
        ++count;
    }

    ECF_CHECK_EQUAL(count, 0);
}

///
/// @brief Verifies that the reversed adapter visits the elements of a constant vector from last to first.
///
ECF_TEST_CASE(can_reverse_iterate_a_const_vector) {
    const std::vector<int> values{10, 20, 30};

    std::vector<int> collected;
    for (const auto& v : ecf::collections::reversed(values)) {
        collected.push_back(v);
    }

    std::vector<int> expected{30, 20, 10};
    ECF_CHECK_EQUAL_COLLECTIONS(collected.begin(), collected.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that changes made through the reversed adapter are applied to the elements of the original vector.
///
ECF_TEST_CASE(can_modify_a_vector_through_reversed_adapter) {
    std::vector<int> values{1, 2, 3};

    int next = 100;
    for (auto& v : ecf::collections::reversed(values)) {
        v = next++;
    }

    // The adapter visits elements back-to-front, so the assignment order is reflected in reverse.
    std::vector<int> expected{102, 101, 100};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that the reversed adapter visits the pairs held by a deque from last to first.
///
ECF_TEST_CASE(can_reverse_iterate_a_deque_of_pairs) {
    using entry_t = std::pair<std::string, int>;
    std::deque<entry_t> values{{"a", 1}, {"b", 2}, {"c", 3}};

    std::deque<entry_t> collected;
    for (auto& v : ecf::collections::reversed(values)) {
        collected.push_back(v);
    }

    std::deque<entry_t> expected{{"c", 3}, {"b", 2}, {"a", 1}};
    ECF_REQUIRE_EQUAL(collected.size(), expected.size());
    for (size_t i = 0; i < collected.size(); ++i) {
        ECF_CHECK(collected[i] == expected[i]);
    }
}

///
/// @brief Verifies that the reversed adapter visits nothing for an empty deque.
///
ECF_TEST_CASE(can_reverse_iterate_an_empty_deque) {
    using entry_t = std::pair<std::string, int>;
    std::deque<entry_t> values;

    int count = 0;
    for ([[maybe_unused]] auto& v : ecf::collections::reversed(values)) {
        ++count;
    }

    ECF_CHECK_EQUAL(count, 0);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
