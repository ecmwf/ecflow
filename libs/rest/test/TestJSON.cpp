// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ecflow/http/JSON.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

BOOST_AUTO_TEST_SUITE(U_Http)

BOOST_AUTO_TEST_SUITE(T_JSON)

///
/// @brief Verifies the text of each kind of JSON value, in particular the digits of the numbers.
///
BOOST_AUTO_TEST_CASE(can_write_json_value_as_text) {
    ECF_NAME_THIS_TEST();

    const std::vector<std::pair<std::string, std::string>> expectations = {
        {"null", "null"},
        {"true", "true"},
        {"false", "false"},
        {R"("")", ""},
        {R"("some text")", "some text"},
        {R"([1,"a"])", R"([1,"a"])"},
        {R"({"b":1,"a":2})", R"({"b":1,"a":2})"},
        // Integers
        {"0", "0"},
        {"42", "42"},
        {"-42", "-42"},
        {"4294967295", "4294967295"},
        {"-2147483648", "-2147483648"},
        // Numbers with a fraction or an exponent
        {"0.0", "0"},
        {"-0.0", "-0"},
        {"1.0", "1"},
        {"2.5", "2.5"},
        {"-3.5", "-3.5"},
        {"0.1", "0.10000000000000001"},
        {"123456789.125", "123456789.125"},
        {"0.0001", "0.0001"},
        {"0.00001", "1.0000000000000001e-05"},
        {"1e16", "10000000000000000"},
        {"1e17", "1e+17"},
        {"-2.2250738585072014e-308", "-2.2250738585072014e-308"},
        {"1.7976931348623157e308", "1.7976931348623157e+308"},
    };
    for (const auto& [json, expected] : expectations) {
        BOOST_CHECK_EQUAL(ecf::http::json_type_to_string(ecf::http::ojson::parse(json)), expected);
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
