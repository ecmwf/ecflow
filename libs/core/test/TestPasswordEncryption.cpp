// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// \brief Tests the functionality provided by PasswordEncryption
///

#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_PasswordEncryption)

///
/// @brief Verifies that a password encrypted with the user name as salt equals the hash given by openssl passwd for the
///        same input.
///
ECF_TEST_CASE(test_is_able_to_encrypt_password) {
    PasswordEncryption::username_t user               = "username";
    PasswordEncryption::plain_password_t plain        = "password";
    PasswordEncryption::encrypted_password_t expected = "usjRS48E8ZADM";
    // Expected was obtained by calling `$ openssl passwd -salt username password`

    auto encrypted = PasswordEncryption::encrypt(plain, user);

    ECF_REQUIRE(encrypted == expected);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
