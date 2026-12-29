// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/Identity.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::Identity;
using ecf::Password;
using ecf::Username;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Identity)

ECF_TEST_CASE(test_username_value) {
    ECF_CHECK_EQUAL(Username{"alice"}.value(), "alice");
}

ECF_TEST_CASE(test_username_equality) {
    ECF_CHECK(Username{"alice"} == Username{"alice"});
}

ECF_TEST_CASE(test_username_inequality) {
    ECF_CHECK(Username{"alice"} != Username{"bob"});
}

ECF_TEST_CASE(test_password_value) {
    ECF_CHECK_EQUAL(Password{"secret"}.value(), "secret");
}

ECF_TEST_CASE(test_password_equality) {
    ECF_CHECK(Password{"secret"} == Password{"secret"});
}

ECF_TEST_CASE(test_password_inequality) {
    ECF_CHECK(Password{"secret"} != Password{"other"});
}

ECF_TEST_CASE(test_identity_none_is_neither_user_nor_task) {
    const auto identity = Identity::make_none();
    ECF_CHECK(!identity.is_user());
    ECF_CHECK(!identity.is_task());
}

ECF_TEST_CASE(test_identity_none_has_empty_username) {
    ECF_CHECK_EQUAL(Identity::make_none().username().value(), "");
}

ECF_TEST_CASE(test_identity_none_has_empty_password) {
    ECF_CHECK_EQUAL(Identity::make_none().password().value(), "");
}

ECF_TEST_CASE(test_identity_user_preserves_username) {
    ECF_CHECK_EQUAL(Identity::make_user("alice", "secret").username().value(), "alice");
}

ECF_TEST_CASE(test_identity_user_preserves_password) {
    ECF_CHECK_EQUAL(Identity::make_user("alice", "secret").password().value(), "secret");
}

ECF_TEST_CASE(test_identity_user_is_user) {
    const auto identity = Identity::make_user("alice", "secret");
    ECF_CHECK(identity.is_user());
    ECF_CHECK(!identity.is_task());
}

ECF_TEST_CASE(test_identity_user_is_neither_custom_nor_secure) {
    const auto identity = Identity::make_user("alice", "secret");
    ECF_CHECK(!identity.is_custom());
    ECF_CHECK(!identity.is_secure());
}

ECF_TEST_CASE(test_identity_custom_user_preserves_password) {
    ECF_CHECK_EQUAL(Identity::make_custom_user("alice", "secret").password().value(), "secret");
}

ECF_TEST_CASE(test_identity_custom_user_is_user) {
    ECF_CHECK(Identity::make_custom_user("alice", "secret").is_user());
}

ECF_TEST_CASE(test_identity_custom_user_is_custom) {
    const auto identity = Identity::make_custom_user("alice", "secret");
    ECF_CHECK(identity.is_custom());
    ECF_CHECK(!identity.is_secure());
}

ECF_TEST_CASE(test_identity_secure_user_preserves_username) {
    ECF_CHECK_EQUAL(Identity::make_secure_user("alice").username().value(), "alice");
}

ECF_TEST_CASE(test_identity_secure_user_suppresses_password) {
    ECF_CHECK_EQUAL(Identity::make_secure_user("alice").password().value(), "");
}

ECF_TEST_CASE(test_identity_secure_user_is_user) {
    ECF_CHECK(Identity::make_secure_user("alice").is_user());
}

ECF_TEST_CASE(test_identity_secure_user_is_secure) {
    const auto identity = Identity::make_secure_user("alice");
    ECF_CHECK(identity.is_secure());
    ECF_CHECK(!identity.is_custom());
}

ECF_TEST_CASE(test_identity_task_is_task) {
    const auto identity = Identity::make_task("pid", "pass", "1");
    ECF_CHECK(identity.is_task());
    ECF_CHECK(!identity.is_user());
}

ECF_TEST_CASE(test_identity_task_maps_pid_to_username) {
    ECF_CHECK_EQUAL(Identity::make_task("pid", "pass", "1").username().value(), "pid");
}

ECF_TEST_CASE(test_identity_task_maps_pass_to_password) {
    ECF_CHECK_EQUAL(Identity::make_task("pid", "pass", "1").password().value(), "pass");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
