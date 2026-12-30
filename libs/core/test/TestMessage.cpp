// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/Message.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Message)

///
/// @brief Verifies that a message joins texts, characters, numbers, booleans and other messages into one text, and is
///        empty without arguments.
///
ECF_TEST_CASE(test_message_can_create_from_various_arguments) {
    using namespace ecf;
    using namespace std::string_literals;

    ECF_CHECK_EQUAL(Message().str(), ""s);
    ECF_CHECK_EQUAL(Message("a", ' ', "1").str(), "a 1"s);
    ECF_CHECK_EQUAL(Message("a", ' ', "1.01").str(), "a 1.01"s);
    ECF_CHECK_EQUAL(Message("a", ' ', 1).str(), "a 1"s);
    ECF_CHECK_EQUAL(Message("a", ' ', 1.01).str(), "a 1.01"s);
    ECF_CHECK_EQUAL(Message("a", ' ', true).str(), "a 1"s);
    ECF_CHECK_EQUAL(Message("a", Message("b", 'c')).str(), "abc"s);
}

///
/// @brief Verifies that a message converts implicitly to a string holding its full text.
///
ECF_TEST_CASE(test_message_can_convert_to_string) {
    using namespace ecf;
    using namespace std::string_literals;

    std::string s = Message("a", Message("b", 'c'));
    ECF_CHECK_EQUAL(s, "abc"s);
}

///
/// @brief Verifies that a message, including a nested one, can be written to an output stream.
///
ECF_TEST_CASE(test_message_can_stream) {
    using namespace ecf;
    using namespace std::string_literals;

    std::ostringstream ss;
    ss << Message("a", Message("b", 'c'));

    ECF_CHECK_EQUAL(ss.str(), "abc"s);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
