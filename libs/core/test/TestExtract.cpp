// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <utility>
#include <vector>

#include "ecflow/core/Extract.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Extract)

///
/// @brief Verifies that a token is split at the colon into path and name, and that a token without a colon is a path if
///        it starts with a slash and a name otherwise.
///
ECF_TEST_CASE(can_extract_path_and_name) {
    using namespace std::string_literals;
    {
        auto token = "/suite/family:obj"s;
        std::string path;
        std::string name;
        ECF_CHECK(Extract::pathAndName(token, path, name));
        ECF_CHECK_EQUAL(path, "/suite/family"s);
        ECF_CHECK_EQUAL(name, "obj"s);
    }
    {
        auto token = "/suite/family"s;
        std::string path;
        std::string name;
        ECF_CHECK(Extract::pathAndName(token, path, name));
        ECF_CHECK_EQUAL(path, "/suite/family"s);
        ECF_CHECK_EQUAL(name, ""s);
    }
    {
        auto token = "obj"s;
        std::string path;
        std::string name;
        ECF_CHECK(Extract::pathAndName(token, path, name));
        ECF_CHECK_EQUAL(path, ""s);
        ECF_CHECK_EQUAL(name, "obj"s);
    }
}

///
/// @brief Verifies that a valid date of eight digits, from 1400 to 9999 and on leap days, is returned as the same
///        number, without touching the text of the error.
///
ECF_TEST_CASE(can_extract_date) {
    // The dates are given and returned as text and numbers only, whatever the library that validates them
    for (const auto& [text, value] : std::vector<std::pair<std::string, int>>{{"20120716", 20120716},
                                                                              {"20120229", 20120229},
                                                                              {"20000229", 20000229},
                                                                              {"14000101", 14000101},
                                                                              {"99991231", 99991231}}) {
        std::string error = "context:";
        ECF_CHECK_EQUAL(Extract::ymd(text, error), value);
        ECF_CHECK_EQUAL(error, "context:");
    }
}

///
/// @brief Verifies that a date that does not exist, is not a number or does not have eight digits is refused, with a
///        message that starts with the text given and states the reason.
///
ECF_TEST_CASE(cannot_extract_invalid_date) {
    for (const std::string text : {"",
                                   "2012071",
                                   "201207160",
                                   "20110229",
                                   "19000229",
                                   "20120230",
                                   "20120431",
                                   "20120700",
                                   "20120732",
                                   "20120016",
                                   "20121316",
                                   "13991231",
                                   "00000101",
                                   "2012ab16",
                                   "abcdefgh"}) {
        std::string error = "context:";
        ECF_CHECK_EXCEPTION((void)Extract::ymd(text, error), std::runtime_error, [&text](const auto& e) {
            const std::string what = e.what();
            ECF_TEST_INFO("For '" << text << "': " << what);
            const std::string reason =
                text.size() == 8 ? " YMD is not a valid date" : " YMD must be 8 characters i.e yyyymmdd";
            return what.rfind("context:", 0) == 0 && what.find(reason) != std::string::npos;
        });
    }
}

///
/// @brief Verifies that the text after the colon of a token is extracted, both for a plain token and for a node path.
///
ECF_TEST_CASE(can_extract_second_token) {
    using namespace std::string_literals;
    {
        auto token = "First:Second"s;
        std::string second;
        ECF_CHECK(Extract::split_get_second(token, second));
        ECF_CHECK_EQUAL(second, "Second"s);
    }
    {
        auto token = "/suite/family:obj"s;
        std::string second;
        ECF_CHECK(Extract::split_get_second(token, second));
        ECF_CHECK_EQUAL(second, "obj"s);
    }
}

///
/// @brief Verifies that an integer is extracted from a token, and that any other token throws.
///
ECF_TEST_CASE(can_extract_integer_throw_on_failure) {
    using namespace std::string_literals;
    { ECF_CHECK_THROW(Extract::value<int>("", "error message"s), std::runtime_error); }
    { ECF_CHECK_THROW(Extract::value<int>("a", "error message"s), std::runtime_error); }
    { ECF_CHECK_THROW(Extract::value<int>("abc", "error message"s), std::runtime_error); }
    { ECF_CHECK_THROW(Extract::value<int>("#", "error message"s), std::runtime_error); }
    { ECF_CHECK_THROW(Extract::value<int>(":", "error message"s), std::runtime_error); }
    { ECF_CHECK_EQUAL(Extract::value<int>("42", "error message"s), 42); }
    { ECF_CHECK_EQUAL(Extract::value<int>("-42", "error message"s), -42); }
    { ECF_CHECK_THROW(Extract::value<int>("42 ", "error message"s), std::runtime_error); }
    { ECF_CHECK_THROW(Extract::value<int>("42 42", "error message"s), std::runtime_error); }
    { ECF_CHECK_THROW(Extract::value<int>("42.42", "error message"s), std::runtime_error); }
}

///
/// @brief Verifies that an integer is extracted from a token, and that any other token gives a failed result.
///
ECF_TEST_CASE(can_extract_integer_return_result) {
    {
        auto result = Extract::value<int>("");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>("a");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>("abc");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>("#");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>(":");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>("42");
        ECF_CHECK(result.ok());
        ECF_CHECK_EQUAL(result.value(), 42);
    }
    {
        auto result = Extract::value<int>("-42");
        ECF_CHECK(result.ok());
        ECF_CHECK_EQUAL(result.value(), -42);
    }
    {
        auto result = Extract::value<int>("42 ");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>("42 42");
        ECF_CHECK(!result.ok());
    }
    {
        auto result = Extract::value<int>("42.42");
        ECF_CHECK(!result.ok());
    }
}

///
/// @brief Verifies that an optional integer is read from a list of tokens, with the default when a comment is found
///        instead, and an error for any other token.
///
ECF_TEST_CASE(can_extract_optional_integer) {
    using namespace std::string_literals;
    {
        auto tokens = std::vector{"repeat"s, "integer"s, "variable"s, "1"s, "2"s, "#a"s, "comment"s};
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 0, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 1, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 2, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_EQUAL(Extract::optional_value<int>(tokens, 3, 42, "error message"), 1); }
        { ECF_CHECK_EQUAL(Extract::optional_value<int>(tokens, 4, 42, "error message"), 2); }
        { ECF_CHECK_EQUAL(Extract::optional_value<int>(tokens, 5, 42, "error message"), 42); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 6, 42, "error message"s), std::runtime_error); }
    }
    {
        auto tokens = std::vector{"repeat"s, "integer"s, "variable"s, "1"s, "2"s, "#"s, "a"s, "comment"s};
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 0, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 1, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 2, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_EQUAL(Extract::optional_value<int>(tokens, 3, 42, "error message"s), 1); }
        { ECF_CHECK_EQUAL(Extract::optional_value<int>(tokens, 4, 42, "error message"s), 2); }
        { ECF_CHECK_EQUAL(Extract::optional_value<int>(tokens, 5, 42, "error message"s), 42); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 6, 42, "error message"s), std::runtime_error); }
        { ECF_CHECK_THROW(Extract::optional_value<int>(tokens, 7, 42, "error message"s), std::runtime_error); }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
