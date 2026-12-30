// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <memory>

#include "TestHelper.hpp"
#include "ecflow/base/cts/user/AlterCmd.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_InLimitParsing)

auto is_invalid_inlimit_options = [](const std::runtime_error& e) {
    return ecf::algorithm::contains(e.what(), "an inlimit cannot be limited for both submission and node");
};

auto is_invalid_inlimit_value = [](const std::runtime_error& e) {
    return ecf::algorithm::contains(e.what(), "the inlimit value must be > 0, but value was: ");
};

auto is_invalid_inlimit_format = [](const std::runtime_error& e) {
    return ecf::algorithm::contains(e.what(), "the inlimit value") &&
           ecf::algorithm::contains(e.what(), "cannot be converted to an integer");
};

///
/// @brief Verifies that an inlimit value holding only a positive number of tokens is accepted, ignoring surrounding
///        spaces, and that zero and negative numbers are rejected.
///
ECF_TEST_CASE(test_inlimit_parse_just_tokens_value) {
    using namespace std::string_literals;

    {
        auto value = "42";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 42);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " -13 ";

        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_value);
    }

    {
        auto value = "  0 ";

        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_value);
    }

    {
        auto value = "1 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 1);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " 2 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 2);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " 3";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 3);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, false);
    }
}

///
/// @brief Verifies that -s in an inlimit value limits submission, with one token by default, wherever and however often
///        it appears.
///
ECF_TEST_CASE(test_inlimit_parse_with_submission_limiting_option) {
    {
        auto value = " -s ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 1);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " 10 -s ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " -s 10 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " -s -s 10 -s -s ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " 10-s0 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 100);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = " 10-s-s0 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 100);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = "-s10 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, true);
        ECF_CHECK_EQUAL(limited_node, false);
    }

    {
        auto value = "-s10 0 ";
        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_format);
    }
}

///
/// @brief Verifies that -n in an inlimit value limits the node only, with one token by default, wherever and however
///        often it appears.
///
ECF_TEST_CASE(test_inlimit_parse_with_node_limiting_option) {
    // Check if limited node is handled correctly

    {
        auto value = " -n ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 1);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = " 10 -n ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = " -n 10 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = " -n -n 10 -n -n ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = " 10-n0 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 100);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = " 10-n-n0 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 100);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = "-n10 ";

        auto [tokens, limited_submission, limited_node] = ecf::parse_inlimit_value(value);

        ECF_CHECK_EQUAL(tokens, 10);
        ECF_CHECK_EQUAL(limited_submission, false);
        ECF_CHECK_EQUAL(limited_node, true);
    }

    {
        auto value = "-n10 0 ";
        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_format);
    }
}

///
/// @brief Verifies that an inlimit value with both -s and -n is rejected, with or without a number of tokens.
///
ECF_TEST_CASE(test_inlimit_parse_with_both_node_and_submission_limiting_options) {
    // Check if limited node + limited submission is handled correctly

    {
        auto value = "-s -n";

        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_options);
    }

    {
        auto value = " -s -s -s -n -n ";

        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_options);
    }

    {
        auto value = " 10 -s -n";

        ECF_CHECK_EXCEPTION(ecf::parse_inlimit_value(value), std::runtime_error, is_invalid_inlimit_options);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
