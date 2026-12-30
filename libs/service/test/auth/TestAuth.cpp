// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestContentProvider.hpp"
#include "ecflow/core/Overload.hpp"
#include "ecflow/service/auth/Credentials.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Auth)

ECF_TEST_SUITE(T_Credentials)

///
/// @brief Verifies that default credentials give no value for an unknown key.
///
ECF_TEST_CASE(can_create_default_credentials) {
    using namespace ecf::service::auth;

    Credentials credentials;

    auto found = credentials.value("inexistent");
    ECF_CHECK(!found.has_value());
}

///
/// @brief Verifies that a value added to the credentials can be retrieved by its key.
///
ECF_TEST_CASE(can_retrieve_existing_key) {
    using namespace ecf::service::auth;

    Credentials credentials;
    credentials.add("key", "value");

    auto found = credentials.value("key");
    ECF_REQUIRE(found.has_value());
    if (found.has_value()) {
        auto value = found.value();
        ECF_CHECK_EQUAL(value, "value");
    }
}

///
/// @brief Verifies that loading credentials from malformed JSON returns an error stating that the content cannot be
///        parsed.
///
ECF_TEST_CASE(throw_exceptions_when_unable_to_parse_credentials) {
    using namespace ecf::service::auth;

    std::string content = R"(
        {
            INVALID JSON
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) { ECF_FAIL("Expected error, but got credential"); },
                             [](const Credentials::Error& error) {
                                 ECF_CHECK(error.message.find("Credentials: Unable to parse content, due to ") !=
                                           std::string::npos);
                             }},
               loaded);
}

///
/// @brief Verifies that loading credentials returns an error when the content has neither a key nor a user name and
///        password.
///
ECF_TEST_CASE(can_return_error_when_invalid_content_found) {
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "email": "user@host.int"
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) { ECF_FAIL("Expected error, but got credential"); },
                             [](const Credentials::Error& error) {
                                 ECF_CHECK(error.message.find("Credentials: Invalid content found") !=
                                           std::string::npos);
                             }},
               loaded);
}

///
/// @brief Verifies that credentials holding a key are loaded from JSON, and that the key can be retrieved.
///
ECF_TEST_CASE(can_load_credentials_with_key) {
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "key": "00000000111111110000000011111111",
            "email": "user@host.int"
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) {
                                 auto found = credentials.key();
                                 ECF_CHECK(found);
                                 ECF_CHECK_EQUAL(found->key, "00000000111111110000000011111111");
                             },
                             [](const Credentials::Error& error) {
                                 ECF_FAIL("Expected credentials, but got error: " + error.message);
                             }},
               loaded);
}

///
/// @brief Verifies that credentials holding a user name and a password are loaded from JSON, and that both can be
///        retrieved.
///
ECF_TEST_CASE(can_load_credentials_with_username_and_password) {
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "username": "user",
            "password": "pass",
            "email": "user@host.int"
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) {
                                 auto found = credentials.user();
                                 ECF_CHECK(found);
                                 ECF_CHECK_EQUAL(found->username, "user");
                                 ECF_CHECK_EQUAL(found->password, "pass");
                             },
                             [](const Credentials::Error& error) {
                                 ECF_FAIL("Expected credentials, but got error: " + error.message);
                             }},
               loaded);
}

///
/// @brief Verifies that credentials holding a key, a user name and a password give access to both the key and the user.
///
ECF_TEST_CASE(can_load_credentials_with_key_and_username_and_password) {
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "key": "00000000111111110000000011111111",
            "username": "user",
            "password": "pass",
            "email": "user@host.int"
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) {
                                 {
                                     auto found = credentials.key();
                                     ECF_CHECK(found);
                                     ECF_CHECK_EQUAL(found->key, "00000000111111110000000011111111");
                                 }

                                 {
                                     auto found = credentials.user();
                                     ECF_CHECK(found);
                                     ECF_CHECK_EQUAL(found->username, "user");
                                     ECF_CHECK_EQUAL(found->password, "pass");
                                 }
                             },
                             [](const Credentials::Error& error) {
                                 ECF_FAIL("Expected credentials, but got error: " + error.message);
                             }},
               loaded);
}

///
/// @brief Verifies that loading credentials returns an error when the key is an array instead of a string.
///
ECF_TEST_CASE(can_handle_invalid_credentials_with_array_type) {
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "key": ["00000000111111110000000011111111", "11111111000000001111111100000000"],
            "email": "user@host.int"
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) { ECF_FAIL("Expected error, but got credentials"); },
                             [](const Credentials::Error& error) {
                                 ECF_CHECK(error.message.find("Credentials: Unable to retrieve content, due to") !=
                                           std::string::npos);
                             }},
               loaded);
}

///
/// @brief Verifies that loading credentials returns an error when the key is an object instead of a string.
///
ECF_TEST_CASE(can_handle_invalid_credentials_with_object_type) {
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "key": {},
            "email": "user@host.int"
        }
    )";

    auto loaded = Credentials::load_content(content);

    std::visit(ecf::overload{[](const Credentials credentials) { ECF_FAIL("Expected error, but got credentials"); },
                             [](const Credentials::Error& error) {
                                 ECF_CHECK(error.message.find("Credentials: Unable to retrieve content, due to") !=
                                           std::string::npos);
                             }},
               loaded);
}

///
/// @brief Verifies that credentials holding a key, a user name and a password are loaded from a file.
///
ECF_TEST_CASE(can_load_credentials_from_file) {
    using namespace ecf::test;
    using namespace ecf::service::auth;

    // Does not provide neither 'key' nor 'username'+'password'
    std::string content = R"(
        {
            "url": "http://address:1234",
            "key": "00000000111111110000000011111111",
            "username": "user",
            "password": "pass",
            "email": "user@host.int"
        }
    )";

    TestContentProvider provider("credentials", content);

    auto loaded = Credentials::load(provider.file());

    std::visit(ecf::overload{[](const Credentials credentials) {
                                 {
                                     auto found = credentials.key();
                                     ECF_CHECK(found);
                                     ECF_CHECK_EQUAL(found->key, "00000000111111110000000011111111");
                                 }

                                 {
                                     auto found = credentials.user();
                                     ECF_CHECK(found);
                                     ECF_CHECK_EQUAL(found->username, "user");
                                     ECF_CHECK_EQUAL(found->password, "pass");
                                 }
                             },
                             [](const Credentials::Error& error) {
                                 ECF_FAIL("Expected credentials, but got error: " + error.message);
                             }},
               loaded);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
