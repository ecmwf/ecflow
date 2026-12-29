// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>

#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/Identity.hpp"
#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/server/AuthenticationService.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::AuthenticationService;
using ecf::Host;
using ecf::Identity;
using ecf::test::scaffold::AutomaticTestFile;
using ecf::test::scaffold::WithoutTestEnvironmentVariable;
using ecf::test::scaffold::WithTestEnvironmentVariable;
using ecf::test::scaffold::WithTestFile;

namespace {

///
/// @brief The host and port used, throughout the tests, to describe the server being authenticated against.
///
const std::string test_host = "testhost";
const std::string test_port = "31415";

///
/// @brief Compute the ciphertext the server expects a client to present for the given plain text password.
///
/// The password file stores every password as ciphertext, and the client is expected to present the
/// same ciphertext; the username acts as the salt.
///
std::string encrypted(const std::string& username, const std::string& plain_password) {
    return PasswordEncryption::encrypt(plain_password, username);
}

///
/// @brief Compose the content of a version 4.5.0 password file granting the given users access to the test server.
///
std::string passwd_file_content(std::initializer_list<std::pair<std::string, std::string>> users,
                                const std::string& host = test_host,
                                const std::string& port = test_port) {
    std::string content = "4.5.0\n";
    for (const auto& [user, password] : users) {
        content += user + " " + host + " " + port + " " + password + "\n";
    }
    return content;
}

///
/// @brief Create a service already configured with the given regular password file, and confirm it is valid.
///
void configure_and_validate(AuthenticationService& service, const std::string& passwd_file) {
    service.set_passwd_file(passwd_file);
    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), "unexpected validation failure: " << error);
}

} // namespace

ECF_TEST_SUITE(U_Server)

ECF_TEST_SUITE(T_Authentication)

// ===========================================================================
// Default state, accessors and constants
// ===========================================================================

ECF_TEST_CASE(test_authentication_default_constructed_service_has_no_files) {
    AuthenticationService service;

    ECF_CHECK(service.passwd_file().empty());
    ECF_CHECK(service.custom_passwd_file().empty());
}

ECF_TEST_CASE(test_authentication_default_file_names) {
    ECF_CHECK_EQUAL(Ecf::PASSWD_FILE(), "ecf.passwd");
    ECF_CHECK_EQUAL(Ecf::CUSTOM_PASSWD_FILE(), "ecf.custom_passwd");
}

ECF_TEST_CASE(test_authentication_setters_and_getters_round_trip) {
    AuthenticationService service;

    service.set_passwd_file("/some/where/regular.passwd");
    service.set_custom_passwd_file("/some/where/custom.passwd");

    ECF_CHECK_EQUAL(service.passwd_file(), "/some/where/regular.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), "/some/where/custom.passwd");

    // Setting an empty value is accepted, and clears the file name
    service.set_passwd_file("");
    service.set_custom_passwd_file("");

    ECF_CHECK(service.passwd_file().empty());
    ECF_CHECK(service.custom_passwd_file().empty());
}

// ===========================================================================
// init(): expansion of the default file names with host and port
// ===========================================================================

ECF_TEST_CASE(test_authentication_init_prefixes_default_file_names_with_host_and_port) {
    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());
    service.set_custom_passwd_file(Ecf::CUSTOM_PASSWD_FILE());

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK_EQUAL(service.passwd_file(), test_host + "." + test_port + ".ecf.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), test_host + "." + test_port + ".ecf.custom_passwd");
}

ECF_TEST_CASE(test_authentication_init_with_empty_port_prefixes_with_host_only) {
    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());
    service.set_custom_passwd_file(Ecf::CUSTOM_PASSWD_FILE());

    Host host(test_host);
    service.init(host, "");

    ECF_CHECK_EQUAL(service.passwd_file(), test_host + ".ecf.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), test_host + ".ecf.custom_passwd");
}

ECF_TEST_CASE(test_authentication_init_leaves_non_default_file_names_untouched) {
    AuthenticationService service;
    service.set_passwd_file("my.passwd");
    service.set_custom_passwd_file("/absolute/path/to/custom.passwd");

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK_EQUAL(service.passwd_file(), "my.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), "/absolute/path/to/custom.passwd");
}

ECF_TEST_CASE(test_authentication_init_leaves_empty_file_names_untouched) {
    AuthenticationService service;

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK(service.passwd_file().empty());
    ECF_CHECK(service.custom_passwd_file().empty());
}

ECF_TEST_CASE(test_authentication_init_is_not_applied_twice) {
    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());

    Host host(test_host);
    service.init(host, test_port);
    service.init(host, test_port);

    // Once expanded, the file name no longer matches the default, and is thus not expanded again
    ECF_CHECK_EQUAL(service.passwd_file(), test_host + "." + test_port + ".ecf.passwd");
}

ECF_TEST_CASE(test_authentication_init_expands_each_file_independently) {
    AuthenticationService service;
    service.set_passwd_file("regular.passwd");
    service.set_custom_passwd_file(Ecf::CUSTOM_PASSWD_FILE());

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK_EQUAL(service.passwd_file(), "regular.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), test_host + "." + test_port + ".ecf.custom_passwd");
}

// ===========================================================================
// valid(): validation and loading at server start-up
// ===========================================================================

ECF_TEST_CASE(test_authentication_valid_when_no_files_are_specified) {
    AuthenticationService service;

    std::string error;
    ECF_CHECK(service.valid(test_host, test_port, error));
    ECF_CHECK(error.empty());
}

ECF_TEST_CASE(test_authentication_valid_when_files_do_not_exist) {
    AuthenticationService service;
    service.set_passwd_file("this.file.does.not.exist.passwd");
    service.set_custom_passwd_file("this.file.does.not.exist.custom_passwd");

    std::string error;
    ECF_CHECK(service.valid(test_host, test_port, error));
    ECF_CHECK(error.empty());
}

ECF_TEST_CASE(test_authentication_valid_with_well_formed_files) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.valid(test_host, test_port, error), error);
    ECF_CHECK(error.empty());
}

ECF_TEST_CASE(test_authentication_valid_with_only_regular_file) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.valid(test_host, test_port, error), error);
}

ECF_TEST_CASE(test_authentication_valid_with_only_custom_file) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.valid(test_host, test_port, error), error);
}

ECF_TEST_CASE(test_authentication_valid_tolerates_comments_and_blank_lines) {
    std::string content = "# leading comment\n"
                          "\n"
                          "4.5.0\n"
                          "\n"
                          "   # indented comment\n"
                          "alice " +
                          test_host + " " + test_port + " secret # trailing comment\n";
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, content);

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.valid(test_host, test_port, error), error);
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_invalid_when_regular_file_cannot_be_parsed) {
    // The version number is mandatory, and must precede all users
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "alice " + test_host + " " + test_port + " secret\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(!error.empty());
}

ECF_TEST_CASE(test_authentication_invalid_when_custom_file_cannot_be_parsed) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, "4.5.0\nbob " + test_host + " not_a_port hidden\n");

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(!error.empty());
}

ECF_TEST_CASE(test_authentication_invalid_when_file_has_unsupported_version) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "4.4.0\nalice " + test_host + " " + test_port + " secret\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(error.find("version") != std::string::npos);
}

ECF_TEST_CASE(test_authentication_invalid_when_user_is_duplicated_for_host_and_port) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}, {"alice", "another"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(error.find("can only appear once") != std::string::npos);
}

ECF_TEST_CASE(test_authentication_invalid_when_regular_file_has_no_user_for_this_server) {
    // The file is well-formed, but every user targets another server
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}}, "otherhost", test_port));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

ECF_TEST_CASE(test_authentication_invalid_when_regular_file_only_matches_another_port) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}, test_host, "9999"));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

ECF_TEST_CASE(test_authentication_invalid_when_custom_file_has_no_user_for_this_server) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"},
                        passwd_file_content({{"bob", "hidden"}}, "otherhost", "9999"));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

ECF_TEST_CASE(test_authentication_valid_when_at_least_one_user_targets_this_server) {
    std::string content = "4.5.0\n"
                          "alice otherhost 9999 secret\n"
                          "bob " +
                          test_host + " " + test_port + " hidden\n";
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, content);

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.valid(test_host, test_port, error), error);
}

ECF_TEST_CASE(test_authentication_invalid_when_file_is_empty) {
    // An empty file parses successfully, but grants no user access to this server
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

ECF_TEST_CASE(test_authentication_invalid_when_file_only_holds_version) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "4.5.0\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

ECF_TEST_CASE(test_authentication_invalid_when_regular_file_is_ok_but_custom_is_not) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, "this is not a password file\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(!error.empty());
}

ECF_TEST_CASE(test_authentication_invalid_when_custom_file_is_ok_but_regular_is_not) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "this is not a password file\n");
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(!error.empty());
}

ECF_TEST_CASE(test_authentication_valid_loads_the_files_for_subsequent_authentication) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    // Before validation, nothing is loaded, so credentials for known users are rejected
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));

    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

ECF_TEST_CASE(test_authentication_valid_with_debug_enabled) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    service.set_debug(true);
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.valid(test_host, test_port, error), error);
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

// ===========================================================================
// is_authentic(): with no password file loaded
// ===========================================================================

ECF_TEST_CASE(test_authentication_without_files_accepts_user_with_empty_password) {
    AuthenticationService service;

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", "")));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", "")));
}

ECF_TEST_CASE(test_authentication_without_files_rejects_user_with_non_empty_password) {
    AuthenticationService service;

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", "anything")));
}

ECF_TEST_CASE(test_authentication_without_files_rejects_empty_username) {
    AuthenticationService service;

    ECF_CHECK(!service.is_authentic(Identity::make_user("", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("", "anything")));
}

ECF_TEST_CASE(test_authentication_without_files_rejects_none_identity) {
    AuthenticationService service;

    // The 'None' identity carries an empty username, and is never authentic
    ECF_CHECK(!service.is_authentic(Identity::make_none()));
}

ECF_TEST_CASE(test_authentication_without_files_accepts_secure_user) {
    AuthenticationService service;

    ECF_CHECK(service.is_authentic(Identity::make_secure_user("alice")));
    ECF_CHECK(service.is_authentic(Identity::make_secure_user("")));
}

// ===========================================================================
// is_authentic(): with a regular password file loaded
// ===========================================================================

ECF_TEST_CASE(test_authentication_accepts_known_user_with_correct_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}, {"carol", "s3cr3t"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
}

ECF_TEST_CASE(test_authentication_rejects_known_user_with_wrong_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "wrong"))));
}

ECF_TEST_CASE(test_authentication_rejects_known_user_with_plain_text_password) {
    // Only the ciphertext is accepted; presenting the plain text password is a failure
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "secret")));
}

ECF_TEST_CASE(test_authentication_rejects_known_user_with_empty_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "")));
}

ECF_TEST_CASE(test_authentication_rejects_password_encrypted_with_another_salt) {
    // The username is the salt; a ciphertext produced for another user is not accepted
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("bob", "secret"))));
}

ECF_TEST_CASE(test_authentication_rejects_unknown_user_with_any_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("mallory", encrypted("mallory", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("mallory", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_rejects_unknown_user_with_empty_password) {
    // Once a password file holds users, an unknown user is rejected even without password
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("mallory", "")));
}

ECF_TEST_CASE(test_authentication_rejects_empty_username_with_file_loaded) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_none()));
}

ECF_TEST_CASE(test_authentication_username_is_case_sensitive) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("Alice", encrypted("Alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("ALICE", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_user_of_another_server_in_same_file_is_still_accepted) {
    // Authentication matches on username only; the host/port on a line is used solely for validation
    std::string content = "4.5.0\n"
                          "alice otherhost 9999 secret\n"
                          "bob " +
                          test_host + " " + test_port + " hidden\n";
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, content);

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("bob", encrypted("bob", "hidden"))));
}

ECF_TEST_CASE(test_authentication_secure_user_bypasses_password_file) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    // Secure identities are trusted regardless of whether the user is known
    ECF_CHECK(service.is_authentic(Identity::make_secure_user("alice")));
    ECF_CHECK(service.is_authentic(Identity::make_secure_user("mallory")));
}

// ===========================================================================
// is_authentic(): regular versus custom identities and files
// ===========================================================================

ECF_TEST_CASE(test_authentication_custom_user_is_checked_against_custom_file_only) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    // Each identity kind is authenticated against its own file
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));

    // Credentials from one file are not accepted by the other
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("bob", encrypted("bob", "hidden"))));
}

ECF_TEST_CASE(test_authentication_same_user_with_different_passwords_in_each_file) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "regular"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"alice", "custom"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "regular"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "custom"))));

    ECF_CHECK(service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "custom"))));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "regular"))));
}

ECF_TEST_CASE(test_authentication_custom_user_without_custom_file_behaves_as_without_file) {
    // Only the regular file is loaded; custom identities are checked against an empty custom database
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_regular_user_without_regular_file_behaves_as_without_file) {
    // Only the custom file is loaded; regular identities are checked against an empty regular database
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("bob", encrypted("bob", "hidden"))));
}

// ===========================================================================
// reload_*_passwd_file(): reloading at runtime
// ===========================================================================

ECF_TEST_CASE(test_authentication_reload_fails_when_no_regular_file_specified) {
    AuthenticationService service;

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(error.find("ECF_PASSWD") != std::string::npos);
    ECF_CHECK(error.find("has not been specified") != std::string::npos);
}

ECF_TEST_CASE(test_authentication_reload_fails_when_no_custom_file_specified) {
    AuthenticationService service;

    std::string error;
    ECF_CHECK(!service.reload_custom_passwd_file(error));
    ECF_CHECK(error.find("ECF_CUSTOM_PASSWD") != std::string::npos);
    ECF_CHECK(error.find("has not been specified") != std::string::npos);
}

ECF_TEST_CASE(test_authentication_reload_fails_when_regular_file_does_not_exist) {
    AuthenticationService service;
    service.set_passwd_file("this.file.does.not.exist.passwd");

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(error.find("this.file.does.not.exist.passwd") != std::string::npos);
    ECF_CHECK(error.find("does not exist") != std::string::npos);
}

ECF_TEST_CASE(test_authentication_reload_fails_when_custom_file_does_not_exist) {
    AuthenticationService service;
    service.set_custom_passwd_file("this.file.does.not.exist.custom_passwd");

    std::string error;
    ECF_CHECK(!service.reload_custom_passwd_file(error));
    ECF_CHECK(error.find("this.file.does.not.exist.custom_passwd") != std::string::npos);
    ECF_CHECK(error.find("does not exist") != std::string::npos);
}

ECF_TEST_CASE(test_authentication_reload_fails_when_regular_file_cannot_be_parsed) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "this is not a password file\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(!error.empty());
}

ECF_TEST_CASE(test_authentication_reload_fails_when_custom_file_cannot_be_parsed) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, "this is not a password file\n");

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.reload_custom_passwd_file(error));
    ECF_CHECK(!error.empty());
}

ECF_TEST_CASE(test_authentication_reload_loads_regular_file_without_prior_validation) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));

    std::string error;
    ECF_REQUIRE_MESSAGE(service.reload_passwd_file(error), error);
    ECF_CHECK(error.empty());

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_reload_loads_custom_file_without_prior_validation) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));

    std::string error;
    ECF_REQUIRE_MESSAGE(service.reload_custom_passwd_file(error), error);
    ECF_CHECK(error.empty());

    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

ECF_TEST_CASE(test_authentication_reload_does_not_check_users_for_host_and_port) {
    // Unlike valid(), reloading accepts a file whose users all target another server
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}}, "otherhost", "9999"));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.reload_passwd_file(error), error);
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_reload_picks_up_added_user) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));

    // Rewrite the file, in place, with an additional user
    {
        std::ofstream os(passwd.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"alice", "secret"}, {"carol", "s3cr3t"}});
    }

    std::string error;
    ECF_REQUIRE_MESSAGE(service.reload_passwd_file(error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
}

ECF_TEST_CASE(test_authentication_reload_picks_up_removed_user) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}, {"carol", "s3cr3t"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));

    {
        std::ofstream os(passwd.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"alice", "secret"}});
    }

    std::string error;
    ECF_REQUIRE_MESSAGE(service.reload_passwd_file(error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
}

ECF_TEST_CASE(test_authentication_reload_picks_up_changed_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    {
        std::ofstream os(passwd.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"alice", "rotated"}});
    }

    std::string error;
    ECF_REQUIRE_MESSAGE(service.reload_passwd_file(error), error);

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "rotated"))));
}

ECF_TEST_CASE(test_authentication_reload_of_custom_file_picks_up_changes) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    {
        std::ofstream os(custom.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"dave", "other"}});
    }

    ECF_REQUIRE_MESSAGE(service.reload_custom_passwd_file(error), error);

    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("dave", encrypted("dave", "other"))));
}

ECF_TEST_CASE(test_authentication_reload_of_regular_file_does_not_affect_custom_users) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    {
        std::ofstream os(passwd.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"carol", "s3cr3t"}});
    }

    ECF_REQUIRE_MESSAGE(service.reload_passwd_file(error), error);

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

ECF_TEST_CASE(test_authentication_reload_after_file_removed_fails_and_keeps_previous_users) {
    AuthenticationService service;
    {
        WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
        configure_and_validate(service, passwd.path().string());
    } // The file is removed here

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(error.find("does not exist") != std::string::npos);

    // A failed reload, due to a missing file, leaves the previously loaded users in place
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

ECF_TEST_CASE(test_authentication_reload_with_debug_enabled) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_debug(true);
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK_MESSAGE(service.reload_passwd_file(error), error);
    ECF_CHECK_MESSAGE(service.reload_custom_passwd_file(error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

ECF_TEST_CASE(test_authentication_reload_error_is_appended_to_existing_message) {
    AuthenticationService service;

    std::string error = "prefix: ";
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK_EQUAL(error.rfind("prefix: ", 0), 0u);
    ECF_CHECK(error.size() > std::string("prefix: ").size());
}

///
/// @brief Verifies that a failed reload of either password file installs nothing and keeps the active users.
///
/// Replacements:
/// - malformed after a valid entry, which a partial load would install;
/// - a directory at the selected path;
/// - malformed from the first line.
///
ECF_TEST_CASE(test_authentication_failed_reload_keeps_previous_users) {
    for (const bool custom : {false, true}) {
        for (const std::string replacement : {"partial", "directory", "malformed"}) {
            ECF_TEST_CONTEXT((custom ? "Custom" : "Regular") << " file, replacement " << replacement) {
                auto passwd     = std::make_unique<WithTestFile>(AutomaticTestFile{"ecf.passwd"},
                                                             passwd_file_content({{"alice", "secret"}}));
                const auto path = passwd->path();

                AuthenticationService service;
                if (custom) {
                    service.set_custom_passwd_file(path.string());
                }
                else {
                    service.set_passwd_file(path.string());
                }
                std::string error;
                ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

                const auto make = [custom](const std::string& user, const std::string& password) {
                    return custom ? Identity::make_custom_user(user, encrypted(user, password))
                                  : Identity::make_user(user, encrypted(user, password));
                };
                ECF_REQUIRE(service.is_authentic(make("alice", "secret")));

                if (replacement == "directory") {
                    passwd.reset();
                    fs::create_directory(path);
                }
                else {
                    std::ofstream output(path);
                    output << (replacement == "partial"
                                   ? passwd_file_content({{"mallory", "intruder"}}) + "not_a_valid_entry\n"
                                   : std::string("not_a_version\n"));
                }

                error = "prefix: ";
                const bool reloaded =
                    custom ? service.reload_custom_passwd_file(error) : service.reload_passwd_file(error);
                ECF_CHECK(!reloaded);
                ECF_CHECK_EQUAL(error.rfind("prefix: ", 0), 0u);
                ECF_CHECK_MESSAGE(error.find(path.string()) != std::string::npos, error);
                const std::string cause = replacement == "directory" ? "is not a regular file"
                                          : custom                   ? "Could not reload ECF_CUSTOM_PASSWD file"
                                                                     : "Could not reload ECF_PASSWD file";
                ECF_CHECK_MESSAGE(error.find(cause) != std::string::npos, error);

                ECF_CHECK(service.is_authentic(make("alice", "secret")));
                ECF_CHECK(!service.is_authentic(make("mallory", "intruder")));

                if (replacement == "directory") {
                    fs::remove(path);
                }
            }
        }
    }
}

// ===========================================================================
// End-to-end: the sequence performed by the server at start-up
// ===========================================================================

ECF_TEST_CASE(test_authentication_server_start_up_sequence_with_default_file_names) {
    // Files named as the server would expect, once the default names are expanded with host and port
    std::string regular_name = test_host + "." + test_port + ".ecf.passwd";
    std::string custom_name  = test_host + "." + test_port + ".ecf.custom_passwd";
    WithTestFile passwd(ecf::test::scaffold::NamedTestFile{regular_name}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(ecf::test::scaffold::NamedTestFile{custom_name}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());
    service.set_custom_passwd_file(Ecf::CUSTOM_PASSWD_FILE());

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK_EQUAL(service.passwd_file(), regular_name);
    ECF_CHECK_EQUAL(service.custom_passwd_file(), custom_name);

    std::string error;
    ECF_REQUIRE_MESSAGE(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "wrong"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "wrong"))));
    ECF_CHECK(service.is_authentic(Identity::make_secure_user("anyone")));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
