// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "ecflow/core/MaskCredentials.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::is_credential_name;
using ecf::mask_credentials;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_MaskCredentials)

ECF_TEST_CASE(test_mask_credentials_keeps_values_without_credentials) {
    ECF_CHECK_EQUAL(mask_credentials(""), "");
    ECF_CHECK_EQUAL(mask_credentials("%ECF_JOB% 1> %ECF_JOBOUT% 2>&1"), "%ECF_JOB% 1> %ECF_JOBOUT% 2>&1");
    ECF_CHECK_EQUAL(mask_credentials("https://host:8080/path?x=1"), "https://host:8080/path?x=1");
    ECF_CHECK_EQUAL(mask_credentials("https://user@host/path"), "https://user@host/path");
    ECF_CHECK_EQUAL(mask_credentials("ssh -i ~/.ssh/key host"), "ssh -i ~/.ssh/key host");
}

ECF_TEST_CASE(test_mask_credentials_masks_the_password_of_a_url) {
    ECF_CHECK_EQUAL(mask_credentials("https://user:s3cr3t@host:8080/path"), "https://user:***@host:8080/path");
    ECF_CHECK_EQUAL(mask_credentials("curl ftp://a:b@h/x && curl http://c:d@h/y"),
                    "curl ftp://a:***@h/x && curl http://c:***@h/y");
}

ECF_TEST_CASE(test_mask_credentials_masks_the_value_of_a_named_key) {
    ECF_CHECK_EQUAL(mask_credentials("API_KEY=abc123 submit %ECF_JOB%"), "API_KEY=*** submit %ECF_JOB%");
    ECF_CHECK_EQUAL(mask_credentials("MY_SECRET=s3cr3t"), "MY_SECRET=***");
    ECF_CHECK_EQUAL(mask_credentials("https://host/x?access_token=abc&y=1"), "https://host/x?access_token=***&y=1");
    ECF_CHECK_EQUAL(mask_credentials("db_passwd='p w'"), "db_passwd=***");
}

ECF_TEST_CASE(test_mask_credentials_masks_the_value_of_a_named_option) {
    ECF_CHECK_EQUAL(mask_credentials("submit --password=abc %ECF_JOB%"), "submit --password=*** %ECF_JOB%");
    ECF_CHECK_EQUAL(mask_credentials("submit --token abc %ECF_JOB%"), "submit --token *** %ECF_JOB%");
    ECF_CHECK_EQUAL(mask_credentials("submit -secret \"a b\" x"), "submit -secret *** x");
}

ECF_TEST_CASE(test_mask_credentials_masks_the_credential_of_an_authorization_scheme) {
    // The credential follows the scheme Bearer or Basic, in any case, quoted or not
    ECF_CHECK_EQUAL(mask_credentials("Bearer abc123"), "Bearer ***");
    ECF_CHECK_EQUAL(mask_credentials("submit Bearer abc123 %ECF_JOB%"), "submit Bearer *** %ECF_JOB%");
    ECF_CHECK_EQUAL(mask_credentials("curl -H 'Authorization: Bearer abc123' https://host/x"),
                    "curl -H 'Authorization: Bearer ***' https://host/x");
    ECF_CHECK_EQUAL(mask_credentials(R"(curl -H "Authorization: basic dXNlcjpwYXNz" host)"),
                    R"(curl -H "Authorization: basic ***" host)");
    ECF_CHECK_EQUAL(mask_credentials("AUTH='BEARER abc123'"), "AUTH='BEARER ***'");
    ECF_CHECK_EQUAL(mask_credentials("Bearer   abc123"), "Bearer   ***");

    // A scheme without a credential, or a word that merely starts or ends like a scheme, is kept
    ECF_CHECK_EQUAL(mask_credentials("submit Bearer"), "submit Bearer");
    ECF_CHECK_EQUAL(mask_credentials("Bearers abc"), "Bearers abc");
    ECF_CHECK_EQUAL(mask_credentials("basically fine"), "basically fine");
    ECF_CHECK_EQUAL(mask_credentials("x-basic abc"), "x-basic abc");
}

ECF_TEST_CASE(test_mask_credentials_ignores_the_case_of_the_name) {
    ECF_CHECK_EQUAL(mask_credentials("--Passwd=abc"), "--Passwd=***");
    ECF_CHECK_EQUAL(mask_credentials("Token=abc"), "Token=***");
}

ECF_TEST_CASE(test_mask_credentials_masks_the_whole_shell_word) {
    // A value is a complete shell word: adjacent quoted segments, escaped spaces and escaped quotes included
    ECF_CHECK_EQUAL(mask_credentials("PASSWORD=ab'cd' submit"), "PASSWORD=*** submit");
    ECF_CHECK_EQUAL(mask_credentials(R"(PASSWORD=abc\ def submit)"), "PASSWORD=*** submit");
    ECF_CHECK_EQUAL(mask_credentials(R"(TOKEN="a b"'c d'e submit)"), "TOKEN=*** submit");
    ECF_CHECK_EQUAL(mask_credentials(R"(submit --password "a\" b secret-tail" job)"), "submit --password *** job");
    ECF_CHECK_EQUAL(mask_credentials(R"(submit --token a\ b job)"), "submit --token *** job");
}

ECF_TEST_CASE(test_mask_credentials_masks_the_rest_of_an_unterminated_quote) {
    ECF_CHECK_EQUAL(mask_credentials("submit --token 'abc def job"), "submit --token ***");
    ECF_CHECK_EQUAL(mask_credentials(R"(PASSWORD="abc def job)"), "PASSWORD=***");
}

ECF_TEST_CASE(test_mask_credentials_leaves_no_fragment_of_the_secret) {
    for (const auto* value : {"PASSWORD=ab'SECRET' submit",
                              R"(PASSWORD=abc\ SECRET submit)",
                              R"(submit --password "a\" b SECRET" job)",
                              R"(TOKEN="a b"'SECRET'SECRET submit)",
                              "https://user:SECRET@host/?api_key=SECRET&x=1"}) {
        auto masked = mask_credentials(value);
        ECF_CHECK_MESSAGE(masked.find("SECRET") == std::string::npos, "Unmasked fragment in: " << masked);
    }
}

ECF_TEST_CASE(test_mask_credentials_masks_each_named_key_of_a_query) {
    ECF_CHECK_EQUAL(mask_credentials("https://host/x?a=1&token=abc&b=2&secret=def"),
                    "https://host/x?a=1&token=***&b=2&secret=***");
}

ECF_TEST_CASE(test_mask_credentials_matches_whole_parts_of_the_name) {
    // A name is a credential name when one of its parts, split at '_', '-', '.' or ':', is a credential word
    ECF_CHECK_EQUAL(mask_credentials("keyfile=/etc/x"), "keyfile=/etc/x");
    ECF_CHECK_EQUAL(mask_credentials("MONKEY=3"), "MONKEY=3");
    ECF_CHECK_EQUAL(mask_credentials("ssh_keys_dir=/x"), "ssh_keys_dir=/x");
    ECF_CHECK_EQUAL(mask_credentials("submit --keyfile /etc/x"), "submit --keyfile /etc/x");
    ECF_CHECK_EQUAL(mask_credentials("api.key=abc"), "api.key=***");
    ECF_CHECK_EQUAL(mask_credentials("--api-token abc"), "--api-token ***");
}

ECF_TEST_CASE(test_mask_credentials_handles_long_values) {
    // A huge command is about 4096 characters long, as one word or as many
    std::string word(4096, 'a');
    ECF_CHECK_EQUAL(mask_credentials(word), word);

    std::string words;
    while (words.size() < 4096) {
        words += "argument ";
    }
    ECF_CHECK_EQUAL(mask_credentials(words + "--token abc"), words + "--token ***");
}

ECF_TEST_CASE(test_is_credential_name_accepts_a_credential_part_in_any_case) {
    for (const auto* name : {"PASSWORD", "db_passwd", "API_TOKEN", "my-Secret", "api.key", "KEY", "API_TOKEN:0"}) {
        ECF_TEST_CONTEXT("Name: " << name) {
            ECF_CHECK(is_credential_name(name));
        }
    }
}

ECF_TEST_CASE(test_is_credential_name_rejects_other_names) {
    // ECF_PASS identifies the task, and is not a credential; user names are kept
    for (const auto* name : {"ECF_PASS", "USER", "HOST", "keyfile", "MONKEY", "ssh_keys_dir", "", "A:0", "TOKENS:0"}) {
        ECF_TEST_CONTEXT("Name: " << name) {
            ECF_CHECK(!is_credential_name(name));
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
