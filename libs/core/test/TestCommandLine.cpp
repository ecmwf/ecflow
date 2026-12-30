// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/core/CommandLine.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CommandLine)

static void doCheck(const std::vector<std::string>& theArgs) {
    CommandLine cl(theArgs);

    ECF_CHECKM(cl.size() == theArgs.size(), " argc incorrect");

    for (size_t i = 0; i < cl.size(); i++) {
        const auto& arg = cl.tokens()[i];
        ECF_CHECKM(std::string(arg) == theArgs[i], {"Mismatch in args expected ", theArgs[i], " but found ", arg});
    }
}

///
/// @brief Verifies that a command line created from an empty list of arguments has no tokens.
///
ECF_TEST_CASE(test_command_line_with_0_args) {
    std::vector<std::string> theArgs;
    doCheck(theArgs);
}

///
/// @brief Verifies that a command line created from one argument has that argument as its only token.
///
ECF_TEST_CASE(test_command_line_with_1_arg) {
    using namespace std::string_literals;

    std::vector theArgs = {"arg1"s};
    doCheck(theArgs);
}

///
/// @brief Verifies that a command line created from two arguments keeps both as tokens, in order.
///
ECF_TEST_CASE(test_command_line_with_2_args) {
    using namespace std::string_literals;

    std::vector theArgs = {"arg1"s, "arg2"s};
    doCheck(theArgs);
}

///
/// @brief Verifies that a command line created from a list of twenty arguments, the first ten of them empty, keeps
///        every one as a token.
///
ECF_TEST_CASE(test_command_line_with_10_args) {
    using namespace std::string_literals;

    std::vector<std::string> theArgs(10);
    for (int i = 0; i < 10; i++) {
        theArgs.push_back("arg"s + ecf::convert_to<std::string>(i));
    }
    doCheck(theArgs);
}

///
/// @brief Verifies that a value in double quotes is one token of the command line, without the quotes.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_command_line_with_even_quotes) {
    CommandLine cl{R"(ecflow_client --alter=change variable VARIABLE "some long value string" /path/to/task)"};

    ECF_REQUIRE_EQUAL(cl.size(), 6ul);
    ECF_REQUIRE_EQUAL(cl.tokens()[0], "ecflow_client");
    ECF_REQUIRE_EQUAL(cl.tokens()[4], "some long value string");
    ECF_REQUIRE_EQUAL(cl.tokens()[5], "/path/to/task");
}

///
/// @brief Verifies that a command line is refused when a quote remains open after an earlier value in quotes.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_command_line_with_incorrect_quotes) {
    ECF_REQUIRE_THROW(
        CommandLine{R"(ecflow_client --alter=change variable name "some incorrectly ' quoted value" "/some/path)"},
        std::runtime_error);
}

///
/// @brief Verifies that a command line is refused when its only double quote is never closed.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_command_line_with_unmatched_quotes) {
    ECF_REQUIRE_THROW(CommandLine{R"(ecflow_client --alter=change variable name "some unclosed value /some/path)"},
                      std::runtime_error);
}

///
/// @brief Verifies that values in double or single quotes are split into tokens, keeping single quotes found inside
///        double quotes.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_command_line_with_matched_quotes) {
    CommandLine cl{R"(ecflow_client --alter=change variable name "some correctly 'inner' quotes value" '/some/path')"};

    ECF_REQUIRE_EQUAL(cl.size(), 6ul);
    ECF_REQUIRE_EQUAL(cl.tokens()[0], "ecflow_client");
    ECF_REQUIRE_EQUAL(cl.tokens()[4], "some correctly 'inner' quotes value");
    ECF_REQUIRE_EQUAL(cl.tokens()[5], "/some/path");
}

///
/// @brief Verifies that a command line with a program and one option is split into two tokens.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_single_option) {
    CommandLine cl{R"(executable --option)"};

    ECF_CHECK_EQUAL(cl.tokens().size(), 2ul);
    ECF_CHECK_EQUAL(cl.tokens()[0], "executable");
    ECF_CHECK_EQUAL(cl.tokens()[1], "--option");
}

///
/// @brief Verifies that empty and blank values in quotes are kept as tokens, while repeated spaces between tokens are
///        ignored.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_empty_value_parameters) {
    CommandLine cl{R"(   executable --option parameter  type name    ""   "   "   " value " "\"" /some/path  )"};

    ECF_REQUIRE_EQUAL(cl.tokens().size(), 10ul);
    ECF_REQUIRE_EQUAL(cl.tokens()[0], "executable");
    ECF_REQUIRE_EQUAL(cl.tokens()[1], "--option");
    ECF_REQUIRE_EQUAL(cl.tokens()[2], "parameter");
    ECF_REQUIRE_EQUAL(cl.tokens()[3], "type");
    ECF_REQUIRE_EQUAL(cl.tokens()[4], "name");
    ECF_REQUIRE_EQUAL(cl.tokens()[5], "");
    ECF_REQUIRE_EQUAL(cl.tokens()[6], "   ");
    ECF_REQUIRE_EQUAL(cl.tokens()[7], " value ");
    ECF_REQUIRE_EQUAL(cl.tokens()[8], "\"");
    ECF_REQUIRE_EQUAL(cl.tokens()[9], "/some/path");
}

///
/// @brief Verifies that single quotes around a whole value are kept when the value is also in double quotes.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_single_quotes_in_double_quotes) {
    CommandLine cl{R"(ecflow_client --alter change variable name "'value'" /some/path  )"};

    ECF_REQUIRE_EQUAL(cl.tokens().size(), 7ul);
    ECF_REQUIRE_EQUAL(cl.tokens()[0], "ecflow_client");
    ECF_REQUIRE_EQUAL(cl.tokens()[1], "--alter");
    ECF_REQUIRE_EQUAL(cl.tokens()[2], "change");
    ECF_REQUIRE_EQUAL(cl.tokens()[3], "variable");
    ECF_REQUIRE_EQUAL(cl.tokens()[4], "name");
    ECF_REQUIRE_EQUAL(cl.tokens()[5], "'value'");
    ECF_REQUIRE_EQUAL(cl.tokens()[6], "/some/path");
}

///
/// @brief Verifies that spaces and tabs before, between and after tokens are ignored, and that a blank command line has
///        no tokens.
///
ECF_TEST_CASE(test_command_line_ignores_surrounding_separators) {
    for (const std::string empty : {"", " ", "\t", " \t  "}) {
        ECF_CHECK_EQUAL(CommandLine{empty}.size(), 0ul);
    }

    const std::vector<std::string> expected{"executable", "--option", "value"};
    for (const std::string text : {"executable --option value",
                                   "  executable --option value",
                                   "executable --option value  ",
                                   "\texecutable \t --option\tvalue\t"}) {
        CommandLine cl{text};
        ECF_CHECK_EQUAL_COLLECTIONS(cl.tokens().begin(), cl.tokens().end(), expected.begin(), expected.end());
    }
}

///
/// @brief Verifies that escaped spaces, newlines, backslashes and quotes are replaced by the characters they represent.
///
ECF_TEST_CASE(test_command_line_is_able_to_handle_escape_sequences) {
    CommandLine cl{R"(executable a\ b a\nb a\\b \"a\' "a \" b")"};

    const std::vector<std::string> expected{"executable", "a b", "a\nb", "a\\b", "\"a'", "a \" b"};
    ECF_CHECK_EQUAL_COLLECTIONS(cl.tokens().begin(), cl.tokens().end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that a command line is refused when it has an unknown escape sequence or ends with a backslash.
///
ECF_TEST_CASE(test_command_line_refuses_invalid_escape_sequences) {
    ECF_CHECK_THROW(CommandLine{R"(executable a\xb)"}, std::runtime_error);
    ECF_CHECK_THROW(CommandLine{"executable a\\"}, std::runtime_error);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
