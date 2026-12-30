// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <functional>
#include <string>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/StringSplitter.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Str)

///
/// @brief Verifies that join places the delimiter only between elements, and that a delimiter given as a literal adds
///        no null character to the result.
///
ECF_TEST_CASE(test_algorithm_join) {
    struct tc
    {
        std::vector<std::string> input;
        std::string delimiter;
        std::string expected;
    };

    std::vector<tc> test_cases = {
        {{}, ",", ""},
        {{"a", "b", "c"}, "", "abc"},
        {{"a"}, ",", "a"},
        {{"a", "b"}, ",", "a,b"},
        {{"a", "b", "c"}, ",", "a,b,c"},
        {{"a", "b", "c"}, ";;", "a;;b;;c"},
    };

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::join(tc.input, tc.delimiter);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    }

    {
        // The separator may be given as a character array literal, in which case the terminating null
        // character must not be considered part of the separator. A null embedded in the result compares
        // equal to an equally affected expectation, so the size is checked explicitly.
        std::vector<std::string> input{"a", "b", "c"};

        auto actual = ecf::algorithm::join(input, " | ");

        ECF_CHECKM(actual == "a | b | c", {"Expected 'a | b | c', found '", actual, "'"});
        ECF_CHECKM(actual.size() == 9, {"Expected 9 characters, found ", actual.size()});
        ECF_CHECKM(actual.find('\0') == std::string::npos, "Expected no embedded null character");
    }
}

///
/// @brief Verifies that replace_first replaces only the first occurrence of the search string, and removes it when the
///        replacement is empty.
///
ECF_TEST_CASE(test_algorithm_replace_first) {
    struct tc
    {
        std::string input;
        std::string search;
        std::string replace;
        std::string expected;
    };

    std::vector<tc> test_cases = {
        {"abc def abc def abc", " ", "", "abcdef abc def abc"},
        {"abc def abc def abc", "a", "x", "xbc def abc def abc"},
        {"abc def abc def abc", "b", "x", "axc def abc def abc"},
        {"abc def abc def abc", "c", "x", "abx def abc def abc"},
        {"abc def abc def abc", "d", "x", "abc xef abc def abc"},
        {"abc def abc def abc", "abc", "xxx", "xxx def abc def abc"},
    };

    for (const auto& tc : test_cases) {
        auto actual = tc.input;
        ecf::algorithm::replace_first(actual, tc.search, tc.replace);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    }
}

///
/// @brief Verifies that split_at splits on spaces and tabs by default, drops empty tokens, keeps newlines, and returns
///        the vector that it fills.
///
ECF_TEST_CASE(test_algorithm_split_at) {
    struct tc
    {
        std::string input;
        std::vector<std::string> expected;
    };

    std::vector<tc> test_cases = {
        {"", {}},
        {"  ", {}},
        {"a", {"a"}},
        {" a", {"a"}},
        {"a ", {"a"}},
        {" a ", {"a"}},
        {"\ta", {"a"}},
        {"a\t", {"a"}},
        {"\ta\t", {"a"}},
        {"\n", {"\n"}},
        {" \t a\t \t", {"a"}},
        {"\t\t\ta\t\t\t", {"a"}},
        {"\n", {"\n"}},
        {"        a     b     c       d        ", {"a", "b", "c", "d"}},
        {" - !   $ % ^ & * ( ) - + ?", {"-", "!", "$", "%", "^", "&", "*", "(", ")", "-", "+", "?"}},
        {"This is a string", {"This", "is", "a", "string"}},
        {"		 verify complete:8	       # 4 sundays in october hence expect 8 task completions",
         {"verify",
          "complete:8",
          "#",
          "4",
          "sundays",
          "in",
          "october",
          "hence",
          "expect",
          "8",
          "task",
          "completions"}}};

    for (const auto& tc : test_cases) {
        std::vector<std::string> splits;

        auto& actual = ecf::algorithm::split_at(splits, tc.input);

        ECF_CHECKM(&actual == &splits, "Expected the returned value and the input vector to be the same object");
        ECF_CHECKM(actual == splits, "Expected the returned value and the input vector to have same content");
        ECF_CHECKM(splits == tc.expected,
                   {"Expected:\n",
                    ecf::algorithm::as_string(tc.expected),
                    "\nbut found:\n",
                    ecf::algorithm::as_string(splits)});
    }
}

///
/// @brief Verifies that split_at splits on any character of the given separators, drops empty tokens, and discards the
///        previous content of the vector.
///
ECF_TEST_CASE(test_algorithm_split_at_with_separators) {
    struct tc
    {
        std::string input;
        std::string separator;
        std::vector<std::string> expected;
    };

    std::vector<tc> test_cases = {{"", ",", {}},
                                  {"abc,def,ghi", ",", {"abc", "def", "ghi"}},
                                  {"abc,,def,ghi", ",", {"abc", "def", "ghi"}},
                                  {",abc,def,ghi", ",", {"abc", "def", "ghi"}},
                                  {"abc,def,ghi,", ",", {"abc", "def", "ghi"}},
                                  {"xxx;,;yyy;,;zzz", ";,", {"xxx", "yyy", "zzz"}},
                                  {"xxx;a,b;yyy;c,d;zzz", ";,", {"xxx", "a", "b", "yyy", "c", "d", "zzz"}},
                                  {"aeiou,12345 12345,aeiou", " ", {"aeiou,12345", "12345,aeiou"}},
                                  {"a,,b,c;d; ;e;;;f;", ",,;", {"a", "b", "c", "d", " ", "e", "f"}}};

    for (const auto& tc : test_cases) {
        std::vector<std::string> splits{"this", "is", "garbage"};

        const auto& actual = ecf::algorithm::split_at(splits, tc.input, tc.separator);

        ECF_CHECKM(&actual == &splits, "Expected the returned value and the input vector to be the same object");
        ECF_CHECKM(actual == splits, "Expected the returned value and the input vector to have same content");
        ECF_CHECKM(actual == tc.expected,
                   {"Splitting >>>",
                    tc.input,
                    "<<<, Expected ",
                    ecf::algorithm::as_string(tc.expected),
                    ", found ",
                    ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that split_by splits on a whole pattern rather than on its characters, drops empty tokens, and keeps
///        the input whole when the pattern is absent.
///
ECF_TEST_CASE(test_algorithm_split_by_with_separators) {

    struct TestCase
    {
        std::string input;
        std::string pattern;
        std::vector<std::string> expected;
    };

    std::vector<TestCase> testCases = {
        {"This is a string", "...", {"This is a string"}},
        {"This...is...a...string", "...", {"This", "is", "a", "string"}},
        {"This...is...a...string...", "...", {"This", "is", "a", "string"}},
        {"...This...is...a...string", "...", {"This", "is", "a", "string"}},
        {"...This...is...a...string...", "...", {"This", "is", "a", "string"}},
        {"......This......is......a......string......", "...", {"This", "is", "a", "string"}},
        {"..This.....is.....a.....string.....", "...", {"..This", "..is", "..a", "..string", ".."}},
        {"expression 1==expression 2", "==", {"expression 1", "expression 2"}},
        {"expression 1==expression 2==expression 3", "==", {"expression 1", "expression 2", "expression 3"}},
        {"expression 1 == expression 2", " == ", {"expression 1", "expression 2"}},
        {"expression 1 == expression 2 == expression 3", " == ", {"expression 1", "expression 2", "expression 3"}},
        {"expression 1 eq expression 2", " eq ", {"expression 1", "expression 2"}},
        {"expression 1eqexpression 2", " eq ", {"expression 1eqexpression 2"}}};

    for (const auto& testCase : testCases) {
        std::vector<std::string> splits;
        auto& actual = ecf::algorithm::split_by(splits, testCase.input, testCase.pattern);

        ECF_CHECKM(&actual == &splits, "Expected the returned value and the input vector to be the same object");
        ECF_CHECKM(actual == splits, "Expected the returned value and the input vector to have same content");
        ECF_CHECKM(splits == testCase.expected,
                   {"Failed for input: '",
                    testCase.input,
                    "' pattern: '",
                    testCase.pattern,
                    "'. Expected: ",
                    ecf::algorithm::as_string(testCase.expected),
                    " but found: ",
                    ecf::algorithm::as_string(splits)});
    }
}

///
/// @brief Verifies that split_fields_at keeps an empty field between adjacent separators and at both ends, and gives no
///        field for an empty input.
///
ECF_TEST_CASE(test_algorithm_split_fields_at_with_separators) {
    struct tc
    {
        std::string input;
        std::string separator;
        std::vector<std::string> expected;
    };

    std::vector<tc> test_cases = {
        {"", ",", {}},
        {"abc,def,ghi", ",", {"abc", "def", "ghi"}},
        {"abc,def,ghi,", ",", {"abc", "def", "ghi", ""}},
        {",abc,def,ghi", ",", {"", "abc", "def", "ghi"}},
        {",abc,def,ghi,", ",", {"", "abc", "def", "ghi", ""}},
        {",abc,,def,,ghi,", ",", {"", "abc", "", "def", "", "ghi", ""}},
        {"abc,,def,ghi", ",", {"abc", "", "def", "ghi"}},
        {"abc,def,,ghi", ",", {"abc", "def", "", "ghi"}},
        {"abc,,def,,ghi,", ",", {"abc", "", "def", "", "ghi", ""}},
        {"xxx;,;yyy;,;zzz", ";,", {"xxx", "", "", "yyy", "", "", "zzz"}},
        {"xxx;a,b;yyy;c,d;zzz", ";,", {"xxx", "a", "b", "yyy", "c", "d", "zzz"}},
        {"aeiou,12345 12345,aeiou", " ", {"aeiou,12345", "12345,aeiou"}},
        {"a;,b,c;d; ;e;,; f;", ",,;", {"a", "", "b", "c", "d", " ", "e", "", "", " f", ""}},
        {",,a,,b,c;d; ;e,;f;", ",,;", {"", "", "a", "", "b", "c", "d", " ", "e", "", "f", ""}}};

    for (const auto& tc : test_cases) {
        std::vector<std::string> splits{"this", "is", "garbage"};

        const auto& actual = ecf::algorithm::split_fields_at(splits, tc.input, tc.separator);

        ECF_CHECKM(&actual == &splits, "Expected the returned value and the input vector to be the same object");
        ECF_CHECKM(actual == splits, "Expected the returned value and the input vector to have same content");
        ECF_CHECKM(actual == tc.expected,
                   {"Splitting >>>",
                    tc.input,
                    "<<<, Expected ",
                    ecf::algorithm::as_string(tc.expected),
                    ", found ",
                    ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that split_within_quotes keeps each quoted part whole, with its quotes, for single, double and mixed
///        quotes, including unbalanced ones.
///
ECF_TEST_CASE(test_algorithm_split_within_quotes) {
    struct tc
    {
        std::string input;
        std::string quotes;
        std::vector<std::string_view> expected;
    };

    std::vector<tc> test_cases = {{"", "'", {}},
                                  {"''", "'", {"''"}},
                                  {"''  ' '", "'", {"''", "' '"}},
                                  {"'a'  'b' ''", "'", {"'a'", "'b'", "''"}},
                                  {"'abc'  'def' 'ghi'", "'", {"'abc'", "'def'", "'ghi'"}},
                                  {"'a'  'b' '", "'", {"'a'", "'b'", "'"}},
                                  {"'a'  b' '", "'", {"'a'", "' '"}},
                                  {"'a'  x  'b' y 'c'  zz  ", "'", {"'a'", "x", "'b'", "y", "'c'", "zz"}},
                                  {"\"a\" x \"b\" x \"c\"", "\"", {"\"a\"", "x", "\"b\"", "x", "\"c\""}},
                                  {"'a \" b \" c' \"d ' e ' f\"", "\"'", {"'a \" b \" c'", "\"d ' e ' f\""}}};

    for (const auto& tc : test_cases) {
        const auto& actual = ecf::algorithm::split_within_quotes(tc.input, tc.quotes);

        ECF_CHECKM(actual == tc.expected,
                   {"Splitting >>>",
                    tc.input,
                    "<<<, Expected ",
                    ecf::algorithm::as_string(tc.expected),
                    ", found ",
                    ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that starts_with accepts an empty or matching prefix, and rejects one that differs, is longer than
///        the input, or occurs only later.
///
ECF_TEST_CASE(test_algorithm_starts_with) {
    struct tc
    {
        std::string input;
        std::string prefix;
        bool expected;
    };

    std::vector<tc> test_cases = {{"", "", true},
                                  {"abcdef", "", true},
                                  {"abcdef", "a", true},
                                  {"abcdef", "ab", true},
                                  {"abcdef", "abc", true},
                                  {"abcdef", "abcx", false},
                                  {"abcdef", "abcdefx", false},
                                  {"zabcdef", "abcdef", false}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::starts_with(tc.input, tc.prefix);
        ECF_CHECKM(
            actual == tc.expected,
            {"Expected ", ecf::algorithm::as_string(tc.expected), ", found ", ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that ends_with accepts an empty or matching suffix, and rejects one that differs, is longer than the
///        input, or occurs only earlier.
///
ECF_TEST_CASE(test_algorithm_ends_with) {
    struct tc
    {
        std::string input;
        std::string prefix;
        bool expected;
    };

    std::vector<tc> test_cases = {{"", "", true},
                                  {"abcdef", "", true},
                                  {"abcdef", "f", true},
                                  {"abcdef", "ef", true},
                                  {"abcdef", "def", true},
                                  {"abcdef", "xdef", false},
                                  {"abcdef", "xabcdef", false},
                                  {"abcdefz", "abcdef", false}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::ends_with(tc.input, tc.prefix);
        ECF_CHECKM(
            actual == tc.expected,
            {"Expected ", ecf::algorithm::as_string(tc.expected), ", found ", ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that the trim functions remove spaces, tabs and newlines from both ends in place, or only the
///        leading or trailing ones, in place and as a copy.
///
ECF_TEST_CASE(test_algorithm_trim) {
    struct tc
    {
        std::string input;
        std::string expected_trim_both;
        std::string expected_trim_leading;
        std::string expected_trim_trailing;
    };

    std::vector<tc> test_cases = {
        {"", "", "", ""},
        {" ", "", "", ""},
        {"  ", "", "", ""},
        {"abc", "abc", "abc", "abc"},
        {" abc", "abc", "abc", " abc"},
        {"abc ", "abc", "abc ", "abc"},
        {" abc ", "abc", "abc ", " abc"},
        {"\tabc\t", "abc", "abc\t", "\tabc"},
        {"\nabc\n", "abc", "abc\n", "\nabc"},
        {" \t\nabc \t\n", "abc", "abc \t\n", " \t\nabc"},
        {" \t\n abc \t\n ", "abc", "abc \t\n ", " \t\n abc"},
    };

    for (const auto& tc : test_cases) {
        auto actual = tc.input;
        ecf::algorithm::trim(actual);
        auto expected = tc.expected_trim_both;
        ECF_CHECKM(actual == expected, {"Expected '", expected, "', found '", actual, "'"});
    }

    for (const auto& tc : test_cases) {
        auto actual = tc.input;
        ecf::algorithm::trim_leading(actual);
        auto expected = tc.expected_trim_leading;
        ECF_CHECKM(actual == expected, {"Expected '", expected, "', found '", actual, "'"});
    }

    for (const auto& tc : test_cases) {
        auto actual   = ecf::algorithm::trim_leading_copy(tc.input);
        auto expected = tc.expected_trim_leading;
        ECF_CHECKM(actual == expected, {"Expected '", expected, "', found '", actual, "'"});
    }

    for (const auto& tc : test_cases) {
        auto actual = tc.input;
        ecf::algorithm::trim_trailing(actual);
        auto expected = tc.expected_trim_trailing;
        ECF_CHECKM(actual == expected, {"Expected '", expected, "', found '", actual, "'"});
    }

    for (const auto& tc : test_cases) {
        auto actual   = ecf::algorithm::trim_trailing_copy(tc.input);
        auto expected = tc.expected_trim_trailing;
        ECF_CHECKM(actual == expected, {"Expected '", expected, "', found '", actual, "'"});
    }
}

///
/// @brief Verifies that contains finds an empty pattern or one at any position, and rejects a pattern that is absent or
///        longer than the input.
///
ECF_TEST_CASE(test_algorithm_contains) {
    struct tc
    {
        std::string input;
        std::string pattern;
        bool expected;
    };

    std::vector<tc> test_cases = {{"", "", true},
                                  {"abcdef", "", true},
                                  {"abcdef", "a", true},
                                  {"abcdef", "ab", true},
                                  {"abcdef", "abc", true},
                                  {"abcdef", "abcx", false},
                                  {"abcdef", "abcdefx", false},
                                  {"zabcdef", "abcdef", true}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::contains(tc.input, tc.pattern);
        ECF_CHECKM(
            actual == tc.expected,
            {"Expected ", ecf::algorithm::as_string(tc.expected), ", found ", ecf::algorithm::as_string(actual)});
    }
}

///
/// @brief Verifies that remove_all removes every occurrence of a pattern, and leaves the input unchanged when the
///        pattern is empty or absent.
///
ECF_TEST_CASE(test_algorithm_remove_all) {
    struct tc
    {
        std::string input;
        std::string pattern;
        std::string expected;
    };

    std::vector<tc> test_cases = {{"", "", ""},
                                  {"abcdef", "", "abcdef"},
                                  {"abcdef", "a", "bcdef"},
                                  {"abcdef", "ab", "cdef"},
                                  {"abcdef", "abc", "def"},
                                  {"abcdef", "abcd", "ef"},
                                  {"abcdef", "abcx", "abcdef"},
                                  {"abcdef", "abcdefx", "abcdef"},
                                  {"zabcdef", "abcdef", "z"},
                                  {"abcxyzdef", "xyz", "abcdef"},
                                  {"xyzabcdef", "xyz", "abcdef"},
                                  {"abcxyzdef", "xyz", "abcdef"},
                                  {"xaxbxcxdxexfx", "x", "abcdef"},
                                  {"xyzaxyzbxyzcxyzdxyzexyzfxyz", "xyz", "abcdef"}};

    for (const auto& tc : test_cases) {
        auto actual = tc.input;
        ecf::algorithm::remove_all(actual, tc.pattern);
        ECF_CHECKM(actual == tc.expected, {"Expected ", tc.expected, ", found ", actual});
    }
}

///
/// @brief Verifies that transform_to_vector applies a function to each element in order, also when the type of the
///        elements changes.
///
ECF_TEST_CASE(test_algorithm_transform_to_vector) {
    using namespace ecf::algorithm;

    {
        std::vector<int> input    = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0};
        std::vector<int> expected = {1, 4, 9, 16, 25, 36, 49, 64, 81, 0};

        auto actual = ecf::algorithm::transform_to_vector(input, [](int v) { return v * v; });
        ECF_CHECKM(
            actual == expected,
            {"Expected '", ecf::algorithm::as_string(expected), "', found '", ecf::algorithm::as_string(actual), "'"});
    }

    {
        std::vector<int> input            = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0};
        std::vector<std::string> expected = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};

        auto actual = ecf::algorithm::transform_to_vector(input, [](int v) { return std::to_string(v); });
        ECF_CHECKM(
            actual == expected,
            {"Expected '", ecf::algorithm::as_string(expected), "', found '", ecf::algorithm::as_string(actual), "'"});
    }

    {
        std::vector<std::string> input = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
        std::vector<int> expected      = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0};

        auto actual = ecf::algorithm::transform_to_vector(input, [](const std::string& v) { return std::stoi(v); });
        ECF_CHECKM(
            actual == expected,
            {"Expected '", ecf::algorithm::as_string(expected), "', found '", ecf::algorithm::as_string(actual), "'"});
    }
}

///
/// @brief Verifies that tolower converts only the upper case letters, and leaves digits and symbols unchanged.
///
ECF_TEST_CASE(test_algorithm_tolower) {
    struct tc
    {
        std::string input;
        std::string expected;
    };

    std::vector<tc> test_cases = {{"", ""},
                                  {"a", "a"},
                                  {"A", "a"},
                                  {"a1", "a1"},
                                  {"A1", "a1"},
                                  {"abc", "abc"},
                                  {"ABC", "abc"},
                                  {"AbC", "abc"},
                                  {"aBc", "abc"},
                                  {"aBC", "abc"},
                                  {"Abc", "abc"},
                                  {"abC", "abc"},
                                  {"123", "123"},
                                  {"!@#$%^&*()_+", "!@#$%^&*()_+"},
                                  {"a1B2c3D4e5F6g7H8i9J0", "a1b2c3d4e5f6g7h8i9j0"}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::tolower(tc.input);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    }
}

///
/// @brief Verifies that a valid name is not empty, has no hyphen and does not start with a dot, and that an error
///        message is given only for an invalid name.
///
ECF_TEST_CASE(test_algorithm_is_valid_name) {
    struct tc
    {
        std::string input;
        bool expected;
    };

    std::vector<tc> test_cases = {
        {"", false},
        {"a", true},
        {"abc", true},
        {"1abc", true},
        {"abc1", true},
        {"a1b2c3", true},
        {"a1c", true},
        {"_abc", true},     // '_' is an allowed character as the first character of a name
        {"a_b_c", true},    // '_' is an allowed character as the first character of a name
        {"-abc", false},    // '-' is not an allowed character
        {"a-b-c", false},   // '-' is not an allowed character
        {".abc", false},    // '.' is an allowed character but not as the first character of a name'
        {"a.b.c", true},    // '.' is an allowed character but not as the first character of a name'
        {"a_b-c.d", false}, // '-' is not an allowed character
    };

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::is_valid_name(tc.input);
        ECF_CHECKM(actual == tc.expected,
                   {"Validating '", tc.input, "', Expected '", tc.expected, "', found '", actual, "'"});
    }

    for (const auto& tc : test_cases) {
        std::string error;
        auto actual = ecf::algorithm::is_valid_name(tc.input, error);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
        if (tc.expected) {
            ECF_CHECKM(error.empty(), {"Expected empty error, found '", error, "'"});
        }
        else {
            ECF_CHECKM(!error.empty(), {"Expected non-empty error, found '", error, "'"});
        }
    }
}

///
/// @brief Verifies that double quotes are removed only as a surrounding pair, in place and as a copy, while a lone
///        double quote and single quotes are kept.
///
ECF_TEST_CASE(test_algorithm_remove_double_quotes) {
    struct tc
    {
        std::string input;
        std::string expected;
    };

    const std::vector<tc> test_cases = {
        {"", ""},
        {"\"\"", ""},
        {"\"", "\""},
        {"''", "''"},
        {"'", "'"},
        {"abc", "abc"},
        {"\"abc\"", "abc"},
        {"\"abc", "\"abc"},
        {"abc\"", "abc\""},
        {"'abc", "'abc"},
        {"abc'", "abc'"},
        {"'abc'", "'abc'"},
    };

    for (const auto& tc : test_cases) {
        {
            std::string actual = tc.input;
            ecf::algorithm::remove_double_quotes(actual);
            ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
        }
        {
            std::string actual = ecf::algorithm::remove_double_quotes_copy(tc.input);
            ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
        }
    }
}

///
/// @brief Verifies that single quotes are removed only as a surrounding pair, in place and as a copy, while a lone
///        single quote and double quotes are kept.
///
ECF_TEST_CASE(test_algorithm_remove_single_quotes) {
    struct tc
    {
        std::string input;
        std::string expected;
    };

    std::vector<tc> test_cases = {
        {"", ""},
        {"\"\"", "\"\""},
        {"\"", "\""},
        {"''", ""},
        {"'", "'"},
        {"abc", "abc"},
        {"\"abc\"", "\"abc\""},
        {"\"abc", "\"abc"},
        {"abc\"", "abc\""},
        {"'abc", "'abc"},
        {"abc'", "abc'"},
        {"'abc'", "abc"},
    };

    for (const auto& tc : test_cases) {
        {
            std::string actual = tc.input;
            ecf::algorithm::remove_single_quotes(actual);
            ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
        }
        {
            std::string actual = ecf::algorithm::remove_single_quotes_copy(tc.input);
            ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
        }
    }
}

///
/// @brief Verifies that case_insensitive_compare finds strings equal when they differ only in case, and different when
///        their lengths differ.
///
ECF_TEST_CASE(test_algorithm_case_insensitive_compare) {
    struct tc
    {
        std::string lhs;
        std::string rhs;
        bool expected;
    };

    std::vector<tc> test_cases = {{"", "", true},
                                  {"a", "a", true},
                                  {"a", "A", true},
                                  {"A", "a", true},
                                  {"abc", "abc", true},
                                  {"abc", "ABC", true},
                                  {"Abc", "aBC", true},
                                  {"Str", "Str", true},
                                  {"Str", "Str1", false},
                                  {"", "Str1", false},
                                  {"Str", "STR", true},
                                  {"Case", "CaSE", true}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::case_insensitive_compare(tc.lhs, tc.rhs);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    }
}

///
/// @brief Verifies that case_insensitive_less orders strings regardless of case, with lower case first between equal
///        letters, and a prefix before the longer string.
///
ECF_TEST_CASE(test_algorithm_case_insensitive_less) {
    struct tc
    {
        std::string lhs;
        std::string rhs;
        bool expected;
    };

    std::vector<tc> test_cases = {{"", "", false},
                                  {"a", "a", false},
                                  {"a", "A", true},
                                  {"A", "a", false},
                                  {"abc", "abc", false},
                                  {"abc", "ABC", true},
                                  {"Abc", "aBC", false},
                                  {"Str", "Str", false},
                                  {"Str", "Str1", true},
                                  {"", "Str1", true},
                                  {"Str", "STR", true},
                                  {"Case", "CaSE", true},
                                  {"abc", "abd", true},
                                  {"abd", "abc", false}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::case_insensitive_less(tc.lhs, tc.rhs);
        ECF_CHECKM(actual == tc.expected,
                   {"Comparing '", tc.lhs, "' < '", tc.rhs, "' Expected '", tc.expected, "', found '", actual, "'"});
    }
}

///
/// @brief Verifies that case_insensitive_greater orders strings in reverse regardless of case, with upper case first
///        between equal letters, but a prefix before the longer string.
///
ECF_TEST_CASE(test_algorithm_case_insensitive_greater) {
    struct tc
    {
        std::string lhs;
        std::string rhs;
        bool expected;
    };

    std::vector<tc> test_cases = {{"", "", false},
                                  {"a", "a", false},
                                  {"a", "A", false},
                                  {"A", "a", true},
                                  {"abc", "abc", false},
                                  {"abc", "ABC", false},
                                  {"Abc", "aBC", true},
                                  {"Str", "Str", false},
                                  {"Str", "Str1", true},
                                  {"", "Str1", true},
                                  {"Str", "STR", false},
                                  {"Case", "CaSE", false},
                                  {"abc", "abd", false},
                                  {"abd", "abc", true}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::case_insensitive_greater(tc.lhs, tc.rhs);
        ECF_CHECKM(actual == tc.expected,
                   {"Comparing '", tc.lhs, "' > '", tc.rhs, "' Expected '", tc.expected, "', found '", actual, "'"});
    }
}

///
/// @brief Verifies that is_int accepts digits with an optional minus sign, and rejects empty text, a lone sign, letters
///        and embedded blanks.
///
ECF_TEST_CASE(test_algorithm_is_int) {
    struct test_case
    {
        std::string input;
        bool expected;
    };

    std::vector<test_case> test_cases = {{"0", true},
                                         {"1", true},
                                         {"-0", true},
                                         {"-1", true},
                                         {"", false},
                                         {"-", false},
                                         {" ", false},
                                         {"q", false},
                                         {"q22", false},
                                         {"99 99", false},
                                         {"99\t99", false}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::is_int(tc.input);
        ECF_CHECKM(actual == tc.expected, {"Checking '", tc.input, "', Expected ", tc.expected, ", found ", actual});
    }
}

///
/// @brief Verifies that to_int converts signed integers, and returns the largest int for any text that is not an
///        integer.
///
ECF_TEST_CASE(test_algorithm_to_int) {
    struct test_case
    {
        std::string input;
        int expected;
    };

    std::vector<test_case> test_cases = {{"0", 0},
                                         {"1", 1},
                                         {"-0", 0},
                                         {"-1", -1},
                                         {"", std::numeric_limits<int>::max()},
                                         {"-", std::numeric_limits<int>::max()},
                                         {" ", std::numeric_limits<int>::max()},
                                         {"q", std::numeric_limits<int>::max()},
                                         {"q22", std::numeric_limits<int>::max()},
                                         {"99 99", std::numeric_limits<int>::max()}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::to_int(tc.input);
        ECF_CHECKM(actual == tc.expected,
                   {"Converting '", tc.input, "' to int, Expected ", tc.expected, ", found ", actual});
    }
}

///
/// @brief Verifies that tail keeps the last lines of a text, and returns false without changing it when it has no more
///        lines than requested.
///
ECF_TEST_CASE(test_algorithm_tail) {
    std::string test;
    ECF_CHECKM(!ecf::algorithm::tail(test, 7), "Empty sring should return false");

    test                 = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    std::string expected = "line";
    ECF_CHECKM(ecf::algorithm::tail(test, 1) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});

    test     = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    expected = "a\nstring\nwith\nlots\nof\nnew\nline";
    ECF_CHECKM(ecf::algorithm::tail(test, 7) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});

    test     = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    expected = test;
    ECF_CHECKM(!ecf::algorithm::tail(test, 9) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});
}

///
/// @brief Verifies that head keeps the first lines of a text, and returns false without changing it when it has no more
///        lines than requested.
///
ECF_TEST_CASE(test_algorithm_head) {
    std::string test;
    ECF_CHECKM(!ecf::algorithm::head(test, 7), "Empty string should return false");

    test                 = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    std::string expected = "this\n";
    ECF_CHECKM(ecf::algorithm::head(test, 1) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});

    test     = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    expected = "this\nis\n";
    ECF_CHECKM(ecf::algorithm::head(test, 2) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});

    test     = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    expected = "this\nis\na\nstring\nwith\nlots\nof\n";
    ECF_CHECKM(ecf::algorithm::head(test, 7) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});

    test     = "this\nis\na\nstring\nwith\nlots\nof\nnew\nline";
    expected = test;
    ECF_CHECKM(!ecf::algorithm::head(test, 9) && test == expected, {"Expected:\n", expected, "\nbut found:\n", test});
}

///
/// @brief Verifies that as_string gives the words true and false for a boolean.
///
ECF_TEST_CASE(test_algorithm_as_string_for_bool) {
    struct tc
    {
        bool input;
        std::string expected;
    };

    std::vector<tc> test_cases = {{true, "true"}, {false, "false"}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::as_string(tc.input);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    };
}

///
/// @brief Verifies that as_string lists a vector of integers between square brackets, separated by commas, also when it
///        is empty.
///
ECF_TEST_CASE(test_algorithm_as_string_for_vector_of_arithmetic) {
    struct tc
    {
        std::vector<int> input;
        std::string expected;
    };

    std::vector<tc> test_cases = {
        {{}, "[  ]"}, {{1}, "[ 1 ]"}, {{1, 2}, "[ 1, 2 ]"}, {{123, 456, 789}, "[ 123, 456, 789 ]"}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::as_string(tc.input);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    };
}

///
/// @brief Verifies that as_string lists a vector of strings between square brackets, separated by commas and without
///        quotes.
///
ECF_TEST_CASE(test_algorithm_as_string_for_vector_of_strings) {
    struct tc
    {
        std::vector<std::string> input;
        std::string expected;
    };

    std::vector<tc> test_cases = {
        {{}, "[  ]"}, {{"a"}, "[ a ]"}, {{"a", "b"}, "[ a, b ]"}, {{"abc", "def", "ghi"}, "[ abc, def, ghi ]"}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::as_string(tc.input);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    };
}

///
/// @brief Verifies that as_string lists a vector of string views between square brackets, separated by commas and
///        without quotes.
///
ECF_TEST_CASE(test_algorithm_as_string_for_vector_of_string_views) {
    struct tc
    {
        std::vector<std::string_view> input;
        std::string expected;
    };

    std::vector<tc> test_cases = {
        {{}, "[  ]"}, {{"a"}, "[ a ]"}, {{"a", "b"}, "[ a, b ]"}, {{"abc", "def", "ghi"}, "[ abc, def, ghi ]"}};

    for (const auto& tc : test_cases) {
        auto actual = ecf::algorithm::as_string(tc.input);
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "', found '", actual, "'"});
    };
}

///
/// @brief Verifies that replace substitutes a found string and returns true, and returns false without any change when
///        the string is empty or absent.
///
ECF_TEST_CASE(test_algortihm_replace) {
    struct tc
    {
        std::string input;
        std::string find;
        std::string replace;
        std::string expected;
        bool result;
    };

    std::vector<tc> test_cases = {{"This is a string", "", "Replacement", "This is a string", false},
                                  {"This is a string", "Pattern", "Replacment", "This is a string", false},
                                  {"This is a string", "This", "That", "That is a string", true},
                                  {"This is a string", "This is a string", "", "", true},
                                  {"This is a string", "is a", "was a", "This was a string", true},
                                  {"This\n is a string", "\n", "\\n", "This\\n is a string", true}};

    for (const auto& tc : test_cases) {
        std::string actual = tc.input;

        auto result = ecf::algorithm::replace(actual, tc.find, tc.replace);

        ECF_CHECKM(result == tc.result,
                   {"Replace failed for ", actual, " find(", tc.find, ") replace(", tc.replace, ")"});
        ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "' but found '", actual, "'"});
    }
}

///
/// @brief Verifies that replace_all substitutes every occurrence and returns true, and returns false without any change
///        when no occurrence is left.
///
ECF_TEST_CASE(test_algorithm_replace_all) {
    struct tc
    {
        std::string input;
        std::string find;
        std::string replace;
        std::string expected;
        bool result;
    };

    std::vector<tc> test_cases = {
        {"This is a string", "", "Replacement", "This is a string", false},
        {"This is a string", "Pattern", "Replacement", "This is a string", false},
        {"This is a string", "This", "That", "That is a string", true},
        {"This is a string", "This is a string", "", "", true},
        {"This is a string", "is a", "was a", "This was a string", true},
        {"This\n is a string", "\n", "\\n", "This\\n is a string", true},
        {"This\n is\n a\n string\n", "\n", "\\n", R"(This\n is\n a\n string\n)", true},
        {"This\n is\n a\n string\n", "\n", "", "This is a string", true},
    };

    for (const auto& tc : test_cases) {
        auto actual = tc.input;

        { // Check that replacement happens as expected
            bool result = ecf::algorithm::replace_all(actual, tc.find, tc.replace);

            ECF_CHECKM(result == tc.result,
                       {"Replace successful for ", actual, " find(", tc.find, ") replace(", tc.replace, ")"});
            ECF_CHECKM(actual == tc.expected, {"Expected '", tc.expected, "' but found '", actual, "'"});
        }

        auto copy = actual;

        { // Ensure that attempting replacement again returns false and does not change the input string
            bool result = ecf::algorithm::replace_all(copy, tc.find, tc.replace);

            ECF_CHECKM(!result,
                       {"Replace unsuccessful for ",
                        copy,
                        " find(",
                        tc.find,
                        ") replace(",
                        tc.replace,
                        "), since no occurrences were left"});
            ECF_CHECKM(actual == copy, {"Expected '", actual, "' but found '", copy, "'"});
        }
    }
}

///
/// @brief Verifies the order given by std::sort with case_insensitive_less and case_insensitive_greater, for lists of
///        names that differ in case, letters or digits.
///
ECF_TEST_CASE(test_algorithm_sort_using_case_insensitive_order) {
    struct tc
    {
        std::vector<std::string> input;
        std::vector<std::string> expected_less;
        std::vector<std::string> expected_greater;
    };

    std::vector<tc> test_cases = {
        // clang-format off
        {
            {"c", "A2", "a1", "b1", "B2"},
            {"a1", "A2", "b1", "B2", "c"},
            {"c", "B2", "b1", "A2", "a1"}
        },
        {
            {"c", "B", "A", "b", "a"},
            {"a", "A", "b", "B", "c"},
            {"c", "B", "b", "A", "a"}
        },
        {
            {"suite", "SUITE", "baSE", "Base", "case", "CaSe", "1234"},
            {"1234", "baSE", "Base", "case", "CaSe", "suite", "SUITE"},
            {"SUITE", "suite", "CaSe", "case", "Base", "baSE", "1234"}
        }
        // clang-format on
    };

    for (const auto& tc : test_cases) {

        {
            auto actual = tc.input;
            std::sort(actual.begin(), actual.end(), ecf::algorithm::case_insensitive_less);
            ECF_REQUIREM(actual == tc.expected_less,
                         {"expected ",
                          ecf::algorithm::as_string(tc.expected_less),
                          " but found ",
                          ecf::algorithm::as_string(actual)});
        }

        {
            auto actual = tc.input;
            std::sort(actual.begin(), actual.end(), ecf::algorithm::case_insensitive_greater);
            ECF_REQUIREM(actual == tc.expected_greater,
                         {"expected ",
                          ecf::algorithm::as_string(tc.expected_greater),
                          " but found ",
                          ecf::algorithm::as_string(actual)});
        }
    }
}

///
/// @brief Verifies that get_token returns the token at a given index, for one or several delimiters, and fails when the
///        index is out of range.
///
ECF_TEST_CASE(test_algorithm_get_token) {

    struct TestCase
    {
        std::string input;
        size_t index;
        std::string delimiters;
        bool expected_outcome;
        std::string expected_token;
    };

    std::vector<TestCase> testCases = {
        // all tokens can be accessed
        {"0,1,2,3,4,5,6,7,8,9,10", 0, ",", true, "0"},
        {"0,1,2,3,4,5,6,7,8,9,10", 1, ",", true, "1"},
        {"0,1,2,3,4,5,6,7,8,9,10", 2, ",", true, "2"},
        {"0,1,2,3,4,5,6,7,8,9,10", 3, ",", true, "3"},
        {"0,1,2,3,4,5,6,7,8,9,10", 4, ",", true, "4"},
        {"0,1,2,3,4,5,6,7,8,9,10", 5, ",", true, "5"},
        {"0,1,2,3,4,5,6,7,8,9,10", 6, ",", true, "6"},
        {"0,1,2,3,4,5,6,7,8,9,10", 7, ",", true, "7"},
        {"0,1,2,3,4,5,6,7,8,9,10", 8, ",", true, "8"},
        {"0,1,2,3,4,5,6,7,8,9,10", 9, ",", true, "9"},
        {"0,1,2,3,4,5,6,7,8,9,10", 10, ",", true, "10"},

        // out-of-range tokens are correctly handled
        {"0,1,2,3,4,5,6,7,8,9,10", 11, ",", false, ""},
        {"0,1,2,3,4,5,6,7,8,9,10", 12, ",", false, ""},

        // now using another delimiter
        {"0 1 2 3 4 5 6 7 8 9 10", 0, " ", true, "0"},
        {"0 1 2 3 4 5 6 7 8 9 10", 5, " ", true, "5"},
        {"0 1 2 3 4 5 6 7 8 9 10", 10, " ", true, "10"},
        {"0 1 2 3 4 5 6 7 8 9 10", 42, " ", false, ""},

        // now using multiple delimiters
        {"0 1\t2 3\t4 5\t6 7\t8 9\t10", 0, " \t", true, "0"},
        {"0 1\t2 3\t4 5\t6 7\t8 9\t10", 5, " \t", true, "5"},
        {"0 1\t2 3\t4 5\t6 7\t8 9\t10", 10, " \t", true, "10"},
        {"0 1\t2 3\t4 5\t6 7\t8 9\t10", 42, " \t", false, ""},
    };

    for (const auto& testCase : testCases) {
        std::string actual_token;
        auto actual_outcome =
            ecf::algorithm::get_token(testCase.input, testCase.index, actual_token, testCase.delimiters);

        ECF_REQUIREM(actual_outcome == testCase.expected_outcome,
                     {"Correct output getting token from '",
                      testCase.input,
                      "' at index ",
                      testCase.index,
                      " with delimiters '",
                      testCase.delimiters,
                      "'"});

        if (testCase.expected_outcome) {
            ECF_CHECKM(actual_token == testCase.expected_token,
                       {"Found correct token with input: '",
                        testCase.input,
                        "' at index ",
                        testCase.index,
                        " with delimiters '",
                        testCase.delimiters,
                        "'. Expected '",
                        testCase.expected_token,
                        "' found '",
                        actual_token,
                        "'"});
        }
    }
}

///
/// @brief Prints the timings of four ways to iterate over a large vector, without checking them; disabled by default.
///
ECF_TEST_CASE(test_performance_loop, *ecf::test::disabled()) {
    //
    // The goal of this test is to investigate the fastest looping mechanism over an std::vector, by comparing:
    //  - raw for loop
    //  - std::for_each
    //  - std::vector<T>::iterator-based iteration
    //  - index-based iteration
    //

    class Fred {
    public:
        explicit Fred(int i = 0)
            : i_(i) {
            // Do nothing...
        }
        Fred(const Fred& rhs)            = default;
        Fred& operator=(const Fred& rhs) = default;
        ~Fred()                          = default;

        void inc() { i_++; }

    private:
        int i_;
    };

    const size_t size = 200000000;
    std::vector<Fred> vec;
    vec.reserve(size);
    for (size_t i = 0; i < size; i++) {
        vec.push_back(Fred(i));
    }

    {
        ecf::PerformanceTimer timer;
        for (auto& fred : vec) {
            fred.inc();
        }
        ECF_TEST_DBG("Time: for(auto &fred : vec) { fred.inc(); }                                                "
                     << timer);
    }

    {
        ecf::PerformanceTimer timer;
        std::for_each(vec.begin(), vec.end(), [](Fred& fred) { fred.inc(); });
        ECF_TEST_DBG("Time: std::for_each(vec.begin(),vec.end(),[](Fred& fred) { fred.inc();} );                 "
                     << timer);
    }

    {
        ecf::PerformanceTimer timer;
        auto theEnd = vec.end();
        for (auto i = vec.begin(); i < theEnd; i++) {
            (*i).inc();
        }
        ECF_TEST_DBG("Time: for (std::vector<Fred>::iterator  i = vec.begin(); i < theEnd ; i++) { (*i).inc(); } "
                     << timer);
    }

    {
        ecf::PerformanceTimer timer;
        size_t theSize = vec.size();
        for (size_t i = 0; i < theSize; i++) {
            vec[i].inc();
        }
        ECF_TEST_DBG("Time: for (size_t i = 0; i < theSize ; i++) { vec[i].inc(); }                              "
                     << timer);
    }
}

///
/// @brief Verifies that four methods to convert strings to integers separate numbers from other text alike, and prints
///        their timings; disabled by default.
///
ECF_TEST_CASE(test_performance_convert_string_to_int, *ecf::test::disabled()) {
    //
    // The goal of this test is to investigate the fastest mechanism to convert from string to int, by comparing:
    //  - methodX, using istringstream marshalling
    //  - method1, using ecf::convert_to with try/catch
    //  - method2, using ecf::convert_to with try/catch but only if the first character of the string is a numeric char
    //  - method3, using atoi (which we known to be fast but does not handle errors)
    //

    auto methodX = [](const std::string& str, std::vector<std::string>& stringRes, std::vector<int>& numberRes) {
        // 0.81
        // for bad conversion istringstream seems to return 0, hence add guard
        if (str.find_first_of(ecf::string_constants::numeric_chars, 0) == 0) {
            int number = 0;
            std::istringstream(str) >> number;
            numberRes.push_back(number);
        }
        else {
            stringRes.push_back(str);
        }
    };

    auto method1 = [](const std::string& str, std::vector<std::string>& stringRes, std::vector<int>& numberRes) {
        // 12.2
        try {
            int number = ecf::convert_to<int>(str);
            numberRes.push_back(number);
        }
        catch (const ecf::bad_conversion&) {
            stringRes.push_back(str);
        }
    };

    auto method2 = [](const std::string& str, std::vector<std::string>& stringRes, std::vector<int>& numberRes) {
        // 0.6
        if (str.find_first_of(ecf::string_constants::numeric_chars, 0) == 0) {
            try {
                int number = ecf::convert_to<int>(str);
                numberRes.push_back(number);
            }
            catch (const ecf::bad_conversion&) {
                stringRes.push_back(str);
            }
        }
        else {
            stringRes.push_back(str);
        }
    };

    auto method3 = [](const std::string& str, std::vector<std::string>& stringRes, std::vector<int>& numberRes) {
        // 0.14
        // atoi return 0 for errors,
        int number = atoi(str.c_str()); // does not handle errors
        if (number == 0 && str.size() != 1) {
            stringRes.push_back(str);
        }
        else {
            numberRes.push_back(number);
        }
    };

    size_t the_size = 1000000;
    std::vector<std::string> stringTokens;
    std::vector<std::string> numberTokens;
    std::vector<int> expectedNumberRes;
    for (size_t i = 0; i < the_size; i++) {
        stringTokens.push_back("astring");
    }
    for (size_t i = 0; i < the_size; i++) {
        numberTokens.push_back(ecf::convert_to<std::string>(i));
        expectedNumberRes.push_back(i);
    }

    std::vector<std::string> stringRes;
    stringTokens.reserve(stringTokens.size());
    std::vector<int> numberRes;
    numberRes.reserve(expectedNumberRes.size());

    {
        ecf::PerformanceTimer timer;
        for (size_t i = 0; i < stringTokens.size(); i++) {
            method1(stringTokens[i], stringRes, numberRes);
        }
        for (size_t i = 0; i < numberTokens.size(); i++) {
            method1(numberTokens[i], stringRes, numberRes);
        }
        ECF_TEST_DBG("Time for method1  elapsed time = " << timer);
        ECF_CHECKM(numberRes == expectedNumberRes, " method 1 wrong");
        ECF_CHECKM(stringTokens == stringRes, "method 1 wrong");
        numberRes.clear();
        stringRes.clear();
    }

    {
        ecf::PerformanceTimer timer;
        for (size_t i = 0; i < stringTokens.size(); i++) {
            methodX(stringTokens[i], stringRes, numberRes);
        }
        for (size_t i = 0; i < numberTokens.size(); i++) {
            methodX(numberTokens[i], stringRes, numberRes);
        }
        ECF_TEST_DBG("Time for methodX  elapsed time = " << timer);
        ECF_CHECKM(numberRes == expectedNumberRes, " method X wrong");
        ECF_CHECKM(stringTokens == stringRes, "method X wrong");
        numberRes.clear();
        stringRes.clear();
    }

    {
        ecf::PerformanceTimer timer;
        for (size_t i = 0; i < stringTokens.size(); i++) {
            method2(stringTokens[i], stringRes, numberRes);
        }
        for (size_t i = 0; i < numberTokens.size(); i++) {
            method2(numberTokens[i], stringRes, numberRes);
        }
        ECF_TEST_DBG("Time for method2  elapsed time = " << timer);
        ECF_CHECKM(numberRes == expectedNumberRes, "method 2 wrong");
        ECF_CHECKM(stringTokens == stringRes, "method 2 wrong");
        numberRes.clear();
        stringRes.clear();
    }

    {
        ecf::PerformanceTimer timer;
        for (size_t i = 0; i < stringTokens.size(); i++) {
            method3(stringTokens[i], stringRes, numberRes);
        }
        for (size_t i = 0; i < numberTokens.size(); i++) {
            method3(numberTokens[i], stringRes, numberRes);
        }
        ECF_TEST_DBG("Time for method3  elapsed time = " << timer);
        ECF_CHECKM(
            numberRes == expectedNumberRes,
            {" method3 wrong numberRes.size()=", numberRes.size(), " expected size = ", expectedNumberRes.size()});
        ECF_CHECKM(stringTokens == stringRes,
                   {" method3 wrong stringRes.size()=", stringRes.size(), " expected size = ", stringTokens.size()});
        numberRes.clear();
        stringRes.clear();
    }
}

///
/// @brief Prints the timings of two ways to convert integers to strings, without checking them; disabled by default.
///
ECF_TEST_CASE(test_performance_convert_int_to_string, *ecf::test::disabled()) {
    //
    // The goal of this test is to investigate the fastest mechanism to convert from string to int, by comparing:
    //  - ostream = 0.97
    //  - convert_to = 0.45
    //

    const int the_size = 1000000;

    {
        ecf::PerformanceTimer timer;
        for (size_t i = 0; i < the_size; i++) {
            std::ostringstream st;
            st << i;
            [[maybe_unused]] std::string s = st.str();
        }
        ECF_TEST_DBG("Time for int to string using ostringstream  elapsed time = " << timer);
    }

    {
        ecf::PerformanceTimer timer;
        for (size_t i = 0; i < the_size; i++) {
            [[maybe_unused]] std::string s = ecf::convert_to<std::string>(i);
        }
        ECF_TEST_DBG("Time for int to string using ecf::convert_to elapsed time = " << timer);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
