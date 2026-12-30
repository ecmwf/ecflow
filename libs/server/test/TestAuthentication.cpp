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
    ECF_REQUIREM(service.valid(test_host, test_port, error), {"unexpected validation failure: ", error});
}

} // namespace

ECF_TEST_SUITE(U_Server)

ECF_TEST_SUITE(T_Authentication)

// ===========================================================================
// Default state, accessors and constants
// ===========================================================================

///
/// @brief Verifies that a new AuthenticationService has neither a regular nor a custom password file.
///
ECF_TEST_CASE(test_authentication_default_constructed_service_has_no_files) {
    AuthenticationService service;

    ECF_CHECK(service.passwd_file().empty());
    ECF_CHECK(service.custom_passwd_file().empty());
}

///
/// @brief Verifies that the default password file names are ecf.passwd and ecf.custom_passwd.
///
ECF_TEST_CASE(test_authentication_default_file_names) {
    ECF_CHECK_EQUAL(Ecf::PASSWD_FILE(), "ecf.passwd");
    ECF_CHECK_EQUAL(Ecf::CUSTOM_PASSWD_FILE(), "ecf.custom_passwd");
}

///
/// @brief Verifies that the names of both password files can be set, read back and cleared with an empty value.
///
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

///
/// @brief Verifies that init() adds the host and the port in front of both default password file names.
///
ECF_TEST_CASE(test_authentication_init_prefixes_default_file_names_with_host_and_port) {
    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());
    service.set_custom_passwd_file(Ecf::CUSTOM_PASSWD_FILE());

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK_EQUAL(service.passwd_file(), test_host + "." + test_port + ".ecf.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), test_host + "." + test_port + ".ecf.custom_passwd");
}

///
/// @brief Verifies that init() adds only the host in front of both default password file names when the port is empty.
///
ECF_TEST_CASE(test_authentication_init_with_empty_port_prefixes_with_host_only) {
    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());
    service.set_custom_passwd_file(Ecf::CUSTOM_PASSWD_FILE());

    Host host(test_host);
    service.init(host, "");

    ECF_CHECK_EQUAL(service.passwd_file(), test_host + ".ecf.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), test_host + ".ecf.custom_passwd");
}

///
/// @brief Verifies that init() does not change password file names that differ from the defaults, relative or absolute.
///
ECF_TEST_CASE(test_authentication_init_leaves_non_default_file_names_untouched) {
    AuthenticationService service;
    service.set_passwd_file("my.passwd");
    service.set_custom_passwd_file("/absolute/path/to/custom.passwd");

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK_EQUAL(service.passwd_file(), "my.passwd");
    ECF_CHECK_EQUAL(service.custom_passwd_file(), "/absolute/path/to/custom.passwd");
}

///
/// @brief Verifies that init() leaves the password file names empty when none was set.
///
ECF_TEST_CASE(test_authentication_init_leaves_empty_file_names_untouched) {
    AuthenticationService service;

    Host host(test_host);
    service.init(host, test_port);

    ECF_CHECK(service.passwd_file().empty());
    ECF_CHECK(service.custom_passwd_file().empty());
}

///
/// @brief Verifies that a second call to init() does not add the host and the port again to a password file name.
///
ECF_TEST_CASE(test_authentication_init_is_not_applied_twice) {
    AuthenticationService service;
    service.set_passwd_file(Ecf::PASSWD_FILE());

    Host host(test_host);
    service.init(host, test_port);
    service.init(host, test_port);

    // Once expanded, the file name no longer matches the default, and is thus not expanded again
    ECF_CHECK_EQUAL(service.passwd_file(), test_host + "." + test_port + ".ecf.passwd");
}

///
/// @brief Verifies that init() expands the default custom file name even when the regular file name is not the default.
///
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

///
/// @brief Verifies that the validation succeeds without an error when no password file is specified.
///
ECF_TEST_CASE(test_authentication_valid_when_no_files_are_specified) {
    AuthenticationService service;

    std::string error;
    ECF_CHECK(service.valid(test_host, test_port, error));
    ECF_CHECK(error.empty());
}

///
/// @brief Verifies that the validation succeeds without an error when the specified password files do not exist.
///
ECF_TEST_CASE(test_authentication_valid_when_files_do_not_exist) {
    AuthenticationService service;
    service.set_passwd_file("this.file.does.not.exist.passwd");
    service.set_custom_passwd_file("this.file.does.not.exist.custom_passwd");

    std::string error;
    ECF_CHECK(service.valid(test_host, test_port, error));
    ECF_CHECK(error.empty());
}

///
/// @brief Verifies that the validation succeeds without an error when both the regular and the custom password files
///        are well formed.
///
ECF_TEST_CASE(test_authentication_valid_with_well_formed_files) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECKM(service.valid(test_host, test_port, error), error);
    ECF_CHECK(error.empty());
}

///
/// @brief Verifies that the validation succeeds when only a well-formed regular password file is specified.
///
ECF_TEST_CASE(test_authentication_valid_with_only_regular_file) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECKM(service.valid(test_host, test_port, error), error);
}

///
/// @brief Verifies that the validation succeeds when only a well-formed custom password file is specified.
///
ECF_TEST_CASE(test_authentication_valid_with_only_custom_file) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECKM(service.valid(test_host, test_port, error), error);
}

///
/// @brief Verifies that a password file with comments and blank lines, even before the version, is valid and that its
///        user is authenticated.
///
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
    ECF_CHECKM(service.valid(test_host, test_port, error), error);
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

///
/// @brief Verifies that validation fails with an error when the regular password file contains a user entry without a
///        preceding version number.
///
ECF_TEST_CASE(test_authentication_invalid_when_regular_file_cannot_be_parsed) {
    // The version number is mandatory, and must precede all users
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "alice " + test_host + " " + test_port + " secret\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(!error.empty());
}

///
/// @brief Verifies that the validation fails with an error when a port in the custom password file is not a number.
///
ECF_TEST_CASE(test_authentication_invalid_when_custom_file_cannot_be_parsed) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, "4.5.0\nbob " + test_host + " not_a_port hidden\n");

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(!error.empty());
}

///
/// @brief Verifies that the validation fails with an error about the version when the password file has an unsupported
///        one.
///
ECF_TEST_CASE(test_authentication_invalid_when_file_has_unsupported_version) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "4.4.0\nalice " + test_host + " " + test_port + " secret\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(error.find("version") != std::string::npos);
}

///
/// @brief Verifies that the validation fails when the same user appears twice in the password file for the same host
///        and port.
///
ECF_TEST_CASE(test_authentication_invalid_when_user_is_duplicated_for_host_and_port) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}, {"alice", "another"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
    ECF_CHECK(error.find("can only appear once") != std::string::npos);
}

///
/// @brief Verifies that the validation fails when every user of the regular password file belongs to another host.
///
ECF_TEST_CASE(test_authentication_invalid_when_regular_file_has_no_user_for_this_server) {
    // The file is well-formed, but every user targets another server
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}}, "otherhost", test_port));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

///
/// @brief Verifies that the validation fails when the users of the regular password file match the host of the server,
///        but not its port.
///
ECF_TEST_CASE(test_authentication_invalid_when_regular_file_only_matches_another_port) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}, test_host, "9999"));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

///
/// @brief Verifies that the validation fails when every user of the custom password file belongs to another host and
///        port.
///
ECF_TEST_CASE(test_authentication_invalid_when_custom_file_has_no_user_for_this_server) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"},
                        passwd_file_content({{"bob", "hidden"}}, "otherhost", "9999"));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

///
/// @brief Verifies that the validation succeeds when one user of the password file matches this server, even if another
///        does not.
///
ECF_TEST_CASE(test_authentication_valid_when_at_least_one_user_targets_this_server) {
    std::string content = "4.5.0\n"
                          "alice otherhost 9999 secret\n"
                          "bob " +
                          test_host + " " + test_port + " hidden\n";
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, content);

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECKM(service.valid(test_host, test_port, error), error);
}

///
/// @brief Verifies that the validation fails when the password file is empty, since it gives no user access to this
///        server.
///
ECF_TEST_CASE(test_authentication_invalid_when_file_is_empty) {
    // An empty file parses successfully, but grants no user access to this server
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

///
/// @brief Verifies that the validation fails when the password file holds a version but no user.
///
ECF_TEST_CASE(test_authentication_invalid_when_file_only_holds_version) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "4.5.0\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.valid(test_host, test_port, error));
}

///
/// @brief Verifies that the validation fails with an error when the custom password file is malformed, even if the
///        regular file is well formed.
///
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

///
/// @brief Verifies that the validation fails with an error when the regular password file is malformed, even if the
///        custom file is well formed.
///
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

///
/// @brief Verifies that the users of both password files are rejected before the validation, and authenticated after
///        it.
///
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
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

///
/// @brief Verifies that the validation and the authentication of a user still succeed when the debug output is enabled.
///
ECF_TEST_CASE(test_authentication_valid_with_debug_enabled) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    service.set_debug(true);
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECKM(service.valid(test_host, test_port, error), error);
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

// ===========================================================================
// is_authentic(): with no password file loaded
// ===========================================================================

///
/// @brief Verifies that, without password files, regular and custom users are accepted when their password is empty.
///
ECF_TEST_CASE(test_authentication_without_files_accepts_user_with_empty_password) {
    AuthenticationService service;

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", "")));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", "")));
}

///
/// @brief Verifies that, without password files, regular and custom users are rejected when they give a password.
///
ECF_TEST_CASE(test_authentication_without_files_rejects_user_with_non_empty_password) {
    AuthenticationService service;

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", "anything")));
}

///
/// @brief Verifies that, without password files, regular and custom identities with an empty user name are rejected,
///        with or without a password.
///
ECF_TEST_CASE(test_authentication_without_files_rejects_empty_username) {
    AuthenticationService service;

    ECF_CHECK(!service.is_authentic(Identity::make_user("", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("", "anything")));
}

///
/// @brief Verifies that, without password files, an identity of kind none is rejected.
///
ECF_TEST_CASE(test_authentication_without_files_rejects_none_identity) {
    AuthenticationService service;

    // The 'None' identity carries an empty username, and is never authentic
    ECF_CHECK(!service.is_authentic(Identity::make_none()));
}

///
/// @brief Verifies that, without password files, a secure user is accepted, even with an empty name.
///
ECF_TEST_CASE(test_authentication_without_files_accepts_secure_user) {
    AuthenticationService service;

    ECF_CHECK(service.is_authentic(Identity::make_secure_user("alice")));
    ECF_CHECK(service.is_authentic(Identity::make_secure_user("")));
}

// ===========================================================================
// is_authentic(): with a regular password file loaded
// ===========================================================================

///
/// @brief Verifies that each user of the password file is accepted with their own encrypted password.
///
ECF_TEST_CASE(test_authentication_accepts_known_user_with_correct_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}, {"carol", "s3cr3t"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
}

///
/// @brief Verifies that a user of the password file is rejected with the encrypted form of a wrong password.
///
ECF_TEST_CASE(test_authentication_rejects_known_user_with_wrong_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "wrong"))));
}

///
/// @brief Verifies that a user of the password file is rejected when the correct password is given in plain text.
///
ECF_TEST_CASE(test_authentication_rejects_known_user_with_plain_text_password) {
    // Only the ciphertext is accepted; presenting the plain text password is a failure
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "secret")));
}

///
/// @brief Verifies that a user of the password file is rejected when the password is empty.
///
ECF_TEST_CASE(test_authentication_rejects_known_user_with_empty_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "")));
}

///
/// @brief Verifies that a user is rejected when the correct password was encrypted with the name of another user as
///        salt.
///
ECF_TEST_CASE(test_authentication_rejects_password_encrypted_with_another_salt) {
    // The username is the salt; a ciphertext produced for another user is not accepted
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("bob", "secret"))));
}

///
/// @brief Verifies that a user missing from the password file is rejected, even with the encrypted password of a known
///        user.
///
ECF_TEST_CASE(test_authentication_rejects_unknown_user_with_any_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("mallory", encrypted("mallory", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("mallory", encrypted("alice", "secret"))));
}

///
/// @brief Verifies that a user missing from a loaded password file is rejected with an empty password too.
///
ECF_TEST_CASE(test_authentication_rejects_unknown_user_with_empty_password) {
    // Once a password file holds users, an unknown user is rejected even without password
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("mallory", "")));
}

///
/// @brief Verifies that an empty user name and an identity of kind none are rejected when a password file is loaded.
///
ECF_TEST_CASE(test_authentication_rejects_empty_username_with_file_loaded) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_none()));
}

///
/// @brief Verifies that a user name differing only in case from the name recorded in the password file is rejected.
///
ECF_TEST_CASE(test_authentication_username_is_case_sensitive) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("Alice", encrypted("Alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("ALICE", encrypted("alice", "secret"))));
}

///
/// @brief Verifies that a user listed for another host and port in a validated password file is authenticated with the
///        correct encrypted password.
///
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

///
/// @brief Verifies that a secure user is accepted when a password file is loaded, even if the file does not list the
///        user.
///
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

///
/// @brief Verifies that regular users are checked only against the regular password file, and custom users only against
///        the custom one.
///
ECF_TEST_CASE(test_authentication_custom_user_is_checked_against_custom_file_only) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    // Each identity kind is authenticated against its own file
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));

    // Credentials from one file are not accepted by the other
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("bob", encrypted("bob", "hidden"))));
}

///
/// @brief Verifies that a user listed in both password files with different passwords is accepted only with the
///        password of the matching file.
///
ECF_TEST_CASE(test_authentication_same_user_with_different_passwords_in_each_file) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "regular"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"alice", "custom"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "regular"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "custom"))));

    ECF_CHECK(service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "custom"))));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "regular"))));
}

///
/// @brief Verifies that, with only a regular password file, a custom user is accepted only with an empty password.
///
ECF_TEST_CASE(test_authentication_custom_user_without_custom_file_behaves_as_without_file) {
    // Only the regular file is loaded; custom identities are checked against an empty custom database
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("alice", encrypted("alice", "secret"))));
}

///
/// @brief Verifies that, with only a custom password file, a regular user is accepted only with an empty password.
///
ECF_TEST_CASE(test_authentication_regular_user_without_regular_file_behaves_as_without_file) {
    // Only the custom file is loaded; regular identities are checked against an empty regular database
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", "")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", "anything")));
    ECF_CHECK(!service.is_authentic(Identity::make_user("bob", encrypted("bob", "hidden"))));
}

// ===========================================================================
// reload_*_passwd_file(): reloading at runtime
// ===========================================================================

///
/// @brief Verifies that reloading the regular password file fails, naming ECF_PASSWD, when no such file was specified.
///
ECF_TEST_CASE(test_authentication_reload_fails_when_no_regular_file_specified) {
    AuthenticationService service;

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(error.find("ECF_PASSWD") != std::string::npos);
    ECF_CHECK(error.find("has not been specified") != std::string::npos);
}

///
/// @brief Verifies that reloading the custom password file fails, naming ECF_CUSTOM_PASSWD, when no such file was
///        specified.
///
ECF_TEST_CASE(test_authentication_reload_fails_when_no_custom_file_specified) {
    AuthenticationService service;

    std::string error;
    ECF_CHECK(!service.reload_custom_passwd_file(error));
    ECF_CHECK(error.find("ECF_CUSTOM_PASSWD") != std::string::npos);
    ECF_CHECK(error.find("has not been specified") != std::string::npos);
}

///
/// @brief Verifies that reloading the regular password file fails, naming the file, when it does not exist.
///
ECF_TEST_CASE(test_authentication_reload_fails_when_regular_file_does_not_exist) {
    AuthenticationService service;
    service.set_passwd_file("this.file.does.not.exist.passwd");

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(error.find("this.file.does.not.exist.passwd") != std::string::npos);
    ECF_CHECK(error.find("does not exist") != std::string::npos);
}

///
/// @brief Verifies that reloading the custom password file fails, naming the file, when it does not exist.
///
ECF_TEST_CASE(test_authentication_reload_fails_when_custom_file_does_not_exist) {
    AuthenticationService service;
    service.set_custom_passwd_file("this.file.does.not.exist.custom_passwd");

    std::string error;
    ECF_CHECK(!service.reload_custom_passwd_file(error));
    ECF_CHECK(error.find("this.file.does.not.exist.custom_passwd") != std::string::npos);
    ECF_CHECK(error.find("does not exist") != std::string::npos);
}

///
/// @brief Verifies that reloading the regular password file fails with an error when its content is malformed.
///
ECF_TEST_CASE(test_authentication_reload_fails_when_regular_file_cannot_be_parsed) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, "this is not a password file\n");

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECK(!service.reload_passwd_file(error));
    ECF_CHECK(!error.empty());
}

///
/// @brief Verifies that reloading the custom password file fails with an error when its content is malformed.
///
ECF_TEST_CASE(test_authentication_reload_fails_when_custom_file_cannot_be_parsed) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, "this is not a password file\n");

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECK(!service.reload_custom_passwd_file(error));
    ECF_CHECK(!error.empty());
}

///
/// @brief Verifies that reloading the regular password file loads its users even when valid() was never called.
///
ECF_TEST_CASE(test_authentication_reload_loads_regular_file_without_prior_validation) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));

    std::string error;
    ECF_REQUIREM(service.reload_passwd_file(error), error);
    ECF_CHECK(error.empty());

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

///
/// @brief Verifies that reloading the custom password file loads its users even when valid() was never called.
///
ECF_TEST_CASE(test_authentication_reload_loads_custom_file_without_prior_validation) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());

    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));

    std::string error;
    ECF_REQUIREM(service.reload_custom_passwd_file(error), error);
    ECF_CHECK(error.empty());

    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

///
/// @brief Verifies that reloading a password file whose only user belongs to another server succeeds and allows that
///        user to authenticate.
///
ECF_TEST_CASE(test_authentication_reload_does_not_check_users_for_host_and_port) {
    // Unlike valid(), reloading accepts a file whose users all target another server
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"},
                        passwd_file_content({{"alice", "secret"}}, "otherhost", "9999"));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());

    std::string error;
    ECF_CHECKM(service.reload_passwd_file(error), error);
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
}

///
/// @brief Verifies that a user added to the regular password file is authenticated after a reload, together with the
///        previous one.
///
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
    ECF_REQUIREM(service.reload_passwd_file(error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
}

///
/// @brief Verifies that a user removed from the regular password file is rejected after a reload, while the remaining
///        one is accepted.
///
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
    ECF_REQUIREM(service.reload_passwd_file(error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
}

///
/// @brief Verifies that, after a reload, a user is accepted with the new password of the regular file and rejected with
///        the old one.
///
ECF_TEST_CASE(test_authentication_reload_picks_up_changed_password) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));

    AuthenticationService service;
    configure_and_validate(service, passwd.path().string());

    {
        std::ofstream os(passwd.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"alice", "rotated"}});
    }

    std::string error;
    ECF_REQUIREM(service.reload_passwd_file(error), error);

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "rotated"))));
}

///
/// @brief Verifies that, after a reload of the custom password file, the new custom user is accepted and the replaced
///        one is rejected.
///
ECF_TEST_CASE(test_authentication_reload_of_custom_file_picks_up_changes) {
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    {
        std::ofstream os(custom.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"dave", "other"}});
    }

    ECF_REQUIREM(service.reload_custom_passwd_file(error), error);

    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("dave", encrypted("dave", "other"))));
}

///
/// @brief Verifies that a reload of the regular password file replaces the regular users without affecting the custom
///        users.
///
ECF_TEST_CASE(test_authentication_reload_of_regular_file_does_not_affect_custom_users) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());
    std::string error;
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    {
        std::ofstream os(passwd.path().string(), std::ios::out | std::ios::trunc);
        os << passwd_file_content({{"carol", "s3cr3t"}});
    }

    ECF_REQUIREM(service.reload_passwd_file(error), error);

    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_user("carol", encrypted("carol", "s3cr3t"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

///
/// @brief Verifies that a reload fails when the password file was removed, and that the users loaded before are still
///        accepted.
///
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

///
/// @brief Verifies that reloading both password files succeeds, and loads their users, when the debug output is
///        enabled.
///
ECF_TEST_CASE(test_authentication_reload_with_debug_enabled) {
    WithTestFile passwd(AutomaticTestFile{"ecf.passwd"}, passwd_file_content({{"alice", "secret"}}));
    WithTestFile custom(AutomaticTestFile{"ecf.custom_passwd"}, passwd_file_content({{"bob", "hidden"}}));

    AuthenticationService service;
    service.set_debug(true);
    service.set_passwd_file(passwd.path().string());
    service.set_custom_passwd_file(custom.path().string());

    std::string error;
    ECF_CHECKM(service.reload_passwd_file(error), error);
    ECF_CHECKM(service.reload_custom_passwd_file(error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
}

///
/// @brief Verifies that the error of a failed reload is added after the text already present in the message.
///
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
                ECF_REQUIREM(service.valid(test_host, test_port, error), error);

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
                ECF_CHECKM(error.find(path.string()) != std::string::npos, error);
                const std::string cause = replacement == "directory" ? "is not a regular file"
                                          : custom                   ? "Could not reload ECF_CUSTOM_PASSWD file"
                                                                     : "Could not reload ECF_PASSWD file";
                ECF_CHECKM(error.find(cause) != std::string::npos, error);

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

///
/// @brief Verifies that password files named after the host and port are found from the default names, validated and
///        used to authenticate users.
///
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
    ECF_REQUIREM(service.valid(test_host, test_port, error), error);

    ECF_CHECK(service.is_authentic(Identity::make_user("alice", encrypted("alice", "secret"))));
    ECF_CHECK(!service.is_authentic(Identity::make_user("alice", encrypted("alice", "wrong"))));
    ECF_CHECK(service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "hidden"))));
    ECF_CHECK(!service.is_authentic(Identity::make_custom_user("bob", encrypted("bob", "wrong"))));
    ECF_CHECK(service.is_authentic(Identity::make_secure_user("anyone")));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
