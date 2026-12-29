// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/Base64.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Base64)

ECF_TEST_CASE(test_base64_is_able_to_enconde) {
    std::string input    = "Hello, World!";
    std::string expected = "SGVsbG8sIFdvcmxkIQ==";
    ECF_CHECK_EQUAL(ecf::encode_base64(input), expected);
}

ECF_TEST_CASE(test_base64_is_able_to_decode) {
    std::string input    = "SGVsbG8sIFdvcmxkIQ==";
    std::string expected = "Hello, World!";
    ECF_CHECK_EQUAL(ecf::decode_base64(input), expected);
}

ECF_TEST_CASE(test_base64_is_able_to_decode_and_encode) {
    std::string input   = "Hello, World!";
    std::string encoded = ecf::encode_base64(input);
    std::string decoded = ecf::decode_base64(encoded);
    ECF_CHECK_EQUAL(decoded, input);
}

ECF_TEST_CASE(test_base64_is_able_to_decode_and_encode_empty_string) {
    std::string input   = "";
    std::string encoded = ecf::encode_base64(input);
    std::string decoded = ecf::decode_base64(encoded);
    ECF_CHECK_EQUAL(decoded, input);
}

ECF_TEST_CASE(test_base64_is_able_to_decode_and_encode_long_string) {
    std::string input =
        "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut "
        "labore et dolore magna aliqua. Ut enim ad minim veniam, quis nostrud exercitation ullamco "
        "laboris nisi ut aliquip ex ea commodo consequat. Duis aute irure dolor in reprehenderit in "
        "voluptate velit esse cillum dolore eu fugiat nulla pariatur. Excepteur sint occaecat cupidatat "
        "non proident, sunt in culpa qui officia deserunt mollit anim id est laborum.";
    std::string encoded = ecf::encode_base64(input);
    std::string decoded = ecf::decode_base64(encoded);
    ECF_CHECK_EQUAL(decoded, input);
}
ECF_TEST_CASE(test_base64_is_able_to_decode_and_encode_long_string_with_newlines) {
    std::string input =
        "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut "
        "labore et dolore magna aliqua.\nUt enim ad minim veniam, quis nostrud exercitation ullamco "
        "laboris nisi ut aliquip ex ea commodo consequat.\nDuis aute irure dolor in reprehenderit in "
        "voluptate velit esse cillum dolore eu fugiat nulla pariatur.\nExcepteur sint occaecat cupidatat "
        "non proident, sunt in culpa qui officia deserunt mollit anim id est laborum.";
    std::string encoded = ecf::encode_base64(input);
    std::string decoded = ecf::decode_base64(encoded);
    ECF_CHECK_EQUAL(decoded, input);
}

ECF_TEST_CASE(test_base64_is_able_to_validate) {
    ECF_CHECK(ecf::validate_base64(""));
    ECF_CHECK(ecf::validate_base64("Zm9v"));
    ECF_CHECK(ecf::validate_base64("Zm8="));
    ECF_CHECK(ecf::validate_base64("SGVsbG8sIFdvcmxkIQ=="));
    ECF_CHECK(ecf::validate_base64("U29tZSB0ZXh0IHdpdGggcGFkZGluZw=="));
    ECF_CHECK(!ecf::validate_base64("Invalid base64 string!")); // invalid size
    ECF_CHECK(!ecf::validate_base64("Invalid base64 !"));       // invalid characters
    ECF_CHECK(!ecf::validate_base64("SGVsbG8sIFdvcmxkIQ"));     // missing padding
    ECF_CHECK(!ecf::validate_base64("Zm8====="));               // padding too long
    ECF_CHECK(!ecf::validate_base64("Zm9vYg=x"));               // invalid padding characters
}

ECF_TEST_CASE(test_base64_rfc_test_cases) {
    // The following test cases are based on RFC 4648, Section 10.
    // The original tests can be found at https://datatracker.ietf.org/doc/html/rfc4648#section-10.

    // Encoding
    {
        ECF_CHECK_EQUAL(ecf::encode_base64(""), "");
        ECF_CHECK_EQUAL(ecf::encode_base64("f"), "Zg==");
        ECF_CHECK_EQUAL(ecf::encode_base64("fo"), "Zm8=");
        ECF_CHECK_EQUAL(ecf::encode_base64("foo"), "Zm9v");
        ECF_CHECK_EQUAL(ecf::encode_base64("foob"), "Zm9vYg==");
        ECF_CHECK_EQUAL(ecf::encode_base64("fooba"), "Zm9vYmE=");
        ECF_CHECK_EQUAL(ecf::encode_base64("foobar"), "Zm9vYmFy");
    }

    // Decoding
    {
        ECF_CHECK_EQUAL(ecf::decode_base64(""), "");
        ECF_CHECK_EQUAL(ecf::decode_base64("Zg=="), "f");
        ECF_CHECK_EQUAL(ecf::decode_base64("Zm8="), "fo");
        ECF_CHECK_EQUAL(ecf::decode_base64("Zm9v"), "foo");
        ECF_CHECK_EQUAL(ecf::decode_base64("Zm9vYg=="), "foob");
        ECF_CHECK_EQUAL(ecf::decode_base64("Zm9vYmE="), "fooba");
        ECF_CHECK_EQUAL(ecf::decode_base64("Zm9vYmFy"), "foobar");
    }
}

ECF_TEST_CASE(test_base64_error_cases) {
    {
        // invalid characters (' ' and '!')
        ECF_CHECK_THROW(ecf::decode_base64("Invalid base64 !"), std::invalid_argument);

        // invalid size (-2), missing padding
        ECF_CHECK_THROW(ecf::decode_base64("SGVsbG8sIFdvcmxkIQ"), std::invalid_argument);

        // invalid size (+1), newline after padding
        ECF_CHECK_THROW(ecf::decode_base64("SGVsbG8sIFdvcmxkIQ==\n"), std::invalid_argument);

        // invalid format, newline after padding
        ECF_CHECK_THROW(ecf::decode_base64("SGVsbG8sIFdvcmxkIQ=\n"), std::invalid_argument);

        // invalid format, valid base64 character but after padding
        ECF_CHECK_THROW(ecf::decode_base64("SGVsbG8sIFdvcmxkIQ=a"), std::invalid_argument);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
