// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <vector>

#include "ecflow/base/ClientOptionsParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_ClientOptionsParser)

namespace {

std::vector<std::string> parse_alter(std::vector<std::string> args) {
    ecf::ClientOptionsParser parser;
    auto options = parser(args);
    ECF_REQUIRE_EQUAL(options.size(), 1u);
    ECF_REQUIRE_EQUAL(options[0].string_key, "alter");
    ECF_REQUIREM(args.empty(), {"expected all args to be consumed, but ", args.size(), " remain"});
    return options[0].value;
}

} // namespace

ECF_TEST_SUITE(AddInLimit)

///
/// @brief Verifies that --alter add inlimit keeps a path-prefixed limit, its token count and the target path as
///        separate values.
///
ECF_TEST_CASE(add_inlimit_with_path_prefixed_limit_collects_all_tokens) {
    const auto values = parse_alter({"--alter", "add", "inlimit", "/s/limits:cpu", "5", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "inlimit", "/s/limits:cpu", "5", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter add inlimit accepts "1 -s" as one value after a path-prefixed limit.
///
ECF_TEST_CASE(add_inlimit_with_path_prefixed_limit_and_flag_value) {
    const auto values = parse_alter({"--alter", "add", "inlimit", "/s/limits:cpu", "1 -s", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "inlimit", "/s/limits:cpu", "1 -s", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter add inlimit accepts "-n 5", a value starting with a dash, after a path-prefixed limit.
///
ECF_TEST_CASE(add_inlimit_with_path_prefixed_limit_and_node_flag_value) {
    const auto values = parse_alter({"--alter", "add", "inlimit", "/s/limits:cpu", "-n 5", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "inlimit", "/s/limits:cpu", "-n 5", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter add inlimit collects a limit name without path, the value "-s 5" and the target path.
///
ECF_TEST_CASE(add_inlimit_without_path_prefix_collects_all_tokens) {
    const auto values = parse_alter({"--alter", "add", "inlimit", "cpu", "-s 5", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "inlimit", "cpu", "-s 5", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter add inlimit accepts a path-prefixed limit followed directly by the target path, without
///        a token count.
///
ECF_TEST_CASE(add_inlimit_with_default_token_count) {
    const auto values = parse_alter({"--alter", "add", "inlimit", "/s/limits:cpu", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "inlimit", "/s/limits:cpu", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter add inlimit collects every target path that follows the limit and its token count.
///
ECF_TEST_CASE(add_inlimit_with_multiple_target_nodes) {
    const auto values = parse_alter({"--alter", "add", "inlimit", "/s/limits:cpu", "2", "/s/f/t1", "/s/f/t2"});

    const std::vector<std::string> expected = {"add", "inlimit", "/s/limits:cpu", "2", "/s/f/t1", "/s/f/t2"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that the form --alter=add collects the same inlimit values as --alter followed by add.
///
ECF_TEST_CASE(add_inlimit_using_equals_form) {
    const auto values = parse_alter({"--alter=add", "inlimit", "/s/limits:cpu", "5", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "inlimit", "/s/limits:cpu", "5", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

ECF_TEST_SUITE_END() // AddInLimit

ECF_TEST_SUITE(DeleteInLimit)

///
/// @brief Verifies that --alter delete inlimit accepts a target path alone, without the name of an inlimit.
///
ECF_TEST_CASE(delete_inlimit_unnamed_collects_all_tokens) {
    const auto values = parse_alter({"--alter", "delete", "inlimit", "/s/f/t"});

    const std::vector<std::string> expected = {"delete", "inlimit", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter delete inlimit collects a plain limit name and the target path.
///
ECF_TEST_CASE(delete_inlimit_by_plain_name_collects_all_tokens) {
    const auto values = parse_alter({"--alter", "delete", "inlimit", "cpu", "/s/f/t"});

    const std::vector<std::string> expected = {"delete", "inlimit", "cpu", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter delete inlimit keeps a path-prefixed limit name separate from the target path.
///
ECF_TEST_CASE(delete_inlimit_by_path_prefixed_name_collects_all_tokens) {
    const auto values = parse_alter({"--alter", "delete", "inlimit", "/s/limits:cpu", "/s/f/t"});

    const std::vector<std::string> expected = {"delete", "inlimit", "/s/limits:cpu", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter delete inlimit collects several target paths when no inlimit is named.
///
ECF_TEST_CASE(delete_inlimit_unnamed_multiple_nodes) {
    const auto values = parse_alter({"--alter", "delete", "inlimit", "/s/f/t1", "/s/f/t2"});

    const std::vector<std::string> expected = {"delete", "inlimit", "/s/f/t1", "/s/f/t2"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(AddLabel)

///
/// @brief Verifies that --alter add label collects the name of the label, its value and the target path.
///
ECF_TEST_CASE(add_label_selector_does_not_interfere) {
    const auto values = parse_alter({"--alter", "add", "label", "my_label", "my_value", "/s/f/t"});

    const std::vector<std::string> expected = {"add", "label", "my_label", "my_value", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(DeleteLabel)

///
/// @brief Verifies that --alter delete label collects the name of the label and the target path.
///
ECF_TEST_CASE(delete_label_selector_does_not_interfere) {
    const auto values = parse_alter({"--alter", "delete", "label", "my_label", "/s/f/t"});

    const std::vector<std::string> expected = {"delete", "label", "my_label", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(ChangeRepeat)

///
/// @brief Verifies that --alter change repeat collects the new value and all the target paths.
///
ECF_TEST_CASE(change_repeat_collects_value_and_paths) {
    const auto values = parse_alter({"--alter", "change", "repeat", "20260101", "/s/f/t1", "/s/f/t2"});

    const std::vector<std::string> expected = {"change", "repeat", "20260101", "/s/f/t1", "/s/f/t2"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter change repeat keeps a quoted string of options, such as "--begin 20260101 --end
///        20261231", as one value.
///
ECF_TEST_CASE(change_repeat_keeps_a_quoted_option_string_as_one_value) {
    const auto values = parse_alter({"--alter", "change", "repeat", "--begin 20260101 --end 20261231", "/s/f/t"});

    const std::vector<std::string> expected = {"change", "repeat", "--begin 20260101 --end 20261231", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that --alter change repeat accepts a first value starting with a slash, and collects it together
///        with the target path.
///
ECF_TEST_CASE(change_repeat_takes_a_value_starting_with_slash_as_a_path) {
    const auto values = parse_alter({"--alter", "change", "repeat", "/20260101", "/s/f/t"});

    const std::vector<std::string> expected = {"change", "repeat", "/20260101", "/s/f/t"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

ECF_TEST_SUITE_END() // ChangeRepeat

ECF_TEST_SUITE_END() // T_ClientOptionsParser

ECF_TEST_SUITE_END() // U_Base
