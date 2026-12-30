// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <sstream>
#include <stdexcept>
#include <string>

#include "ecflow/service/aviso/Aviso.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

template <typename T>
std::string to_string(const T& value) {
    std::ostringstream os;
    os << value;
    return os.str();
}

///
/// @brief Creates a credentials file with the given content, removed when the returned file is destroyed.
///
/// @param[in] content The content of the credentials file (JSON).
/// @return The credentials file, at a unique location.
///
ecf::test::scaffold::File make_auth_file(const std::string& content) {
    return ecf::test::scaffold::MakeTestFile{}
        .with(ecf::test::scaffold::AutomaticFileLocation{std::string{"aviso_auth"}})
        .with(content)
        .create();
}

} // namespace

ECF_TEST_SUITE(U_Aviso)

ECF_TEST_SUITE(T_AvisoSubscribe)

///
/// @brief Verifies that an AvisoSubscribe request keeps the path, listener, URL, revision and credentials file given at
///        construction.
///
ECF_TEST_CASE(can_create_subscribe_request) {
    using namespace ecf::service::aviso;

    AvisoSubscribe request{"/s/f/t:a", R"({"event": "mars"})", "http://aviso:8000", 42, "/path/to/auth"};

    ECF_CHECK_EQUAL(request.path(), "/s/f/t:a");
    ECF_CHECK_EQUAL(request.listener(), R"({"event": "mars"})");
    ECF_CHECK_EQUAL(request.url(), "http://aviso:8000");
    ECF_CHECK_EQUAL(request.revision(), 42u);
    ECF_CHECK_EQUAL(request.auth(), "/path/to/auth");
}

///
/// @brief Verifies that the text of an AvisoSubscribe request shows its path, listener, URL, revision and credentials
///        file.
///
ECF_TEST_CASE(can_print_subscribe_request) {
    using namespace ecf::service::aviso;

    AvisoSubscribe request{"/s/f/t:a", R"({"event": "mars"})", "http://aviso:8000", 42, "/path/to/auth"};

    ECF_CHECK_EQUAL(to_string(request),
                    R"(AvisoSubscribe{path: /s/f/t:a, listener: {"event": "mars"}, url: http://aviso:8000, )"
                    R"(revision: 42, auth: /path/to/auth})");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_AvisoResponse)

///
/// @brief Verifies that an AvisoNotification keeps the event type, sequence, identifier and payload given at
///        construction.
///
ECF_TEST_CASE(can_create_notification) {
    using namespace ecf::service::aviso;

    AvisoNotification notification{"mars", 7, R"({"step": "6"})", R"({"location": "file:///x"})"};

    ECF_CHECK_EQUAL(notification.event_type(), "mars");
    ECF_CHECK_EQUAL(notification.sequence(), 7u);
    ECF_CHECK_EQUAL(notification.identifier_json(), R"({"step": "6"})");
    ECF_CHECK_EQUAL(notification.payload_json(), R"({"location": "file:///x"})");
}

///
/// @brief Verifies the text of an Aviso response holding a notification, and of one holding an error.
///
ECF_TEST_CASE(can_print_responses) {
    using namespace ecf::service::aviso;

    AvisoResponse notification = AvisoNotification{"mars", 7, R"({"step": "6"})", "null"};
    AvisoResponse error        = AvisoError{"connection refused"};

    ECF_CHECK_EQUAL(to_string(notification),
                    R"(AvisoNotification{event_type: mars, sequence: 7, identifier: {"step": "6"}, payload: null})");
    ECF_CHECK_EQUAL(to_string(error), "AvisoError{reason: connection refused}");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_AvisoListener)

///
/// @brief Verifies that an Aviso listener with an event but no request is parsed with an empty filter.
///
ECF_TEST_CASE(can_parse_listener_with_event_only) {
    using namespace ecf::service::aviso;

    auto listener = parse_listener(R"({ "event": "mars" })");

    ECF_CHECK_EQUAL(listener.event, "mars");
    ECF_CHECK_EQUAL(listener.filter_json, "");
}

///
/// @brief Verifies that the request of an Aviso listener becomes a filter in which a list of values is expressed with
///        the in operator.
///
ECF_TEST_CASE(can_translate_listener_request_into_filter) {
    using namespace ecf::service::aviso;

    auto listener = parse_listener(
        R"({ "event": "mars", "request": { "class": "od", "expver": "0001", "step": [0, 6, 12], "time": 0 } })");

    ECF_CHECK_EQUAL(listener.event, "mars");
    ECF_CHECK_EQUAL(listener.filter_json, R"({"class":"od","expver":"0001","step":{"in":[0,6,12]},"time":0})");
}

///
/// @brief Verifies that an Aviso listener is refused when it is not a JSON object, has no valid event name, or has a
///        request that is not an object.
///
ECF_TEST_CASE(cannot_parse_invalid_listener) {
    using namespace ecf::service::aviso;

    ECF_CHECK_THROW(parse_listener("not json"), std::runtime_error);
    ECF_CHECK_THROW(parse_listener(R"([ "mars" ])"), std::runtime_error);
    ECF_CHECK_THROW(parse_listener(R"({ "request": { "class": "od" } })"), std::runtime_error);
    ECF_CHECK_THROW(parse_listener(R"({ "event": "" })"), std::runtime_error);
    ECF_CHECK_THROW(parse_listener(R"({ "event": 1 })"), std::runtime_error);
    ECF_CHECK_THROW(parse_listener(R"({ "event": "mars", "request": [ 1 ] })"), std::runtime_error);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_AvisoAuth)

///
/// @brief Verifies that a credentials file with a user name and password gives basic Aviso credentials.
///
ECF_TEST_CASE(can_load_basic_credentials) {
    using namespace ecf::service::aviso;

    auto file = make_auth_file(R"({ "username": "user", "password": "pass" })");

    auto auth = load_auth(file.path().string());

    ECF_REQUIRE(std::holds_alternative<BasicAuth>(auth));
    ECF_CHECK_EQUAL(std::get<BasicAuth>(auth).username, "user");
    ECF_CHECK_EQUAL(std::get<BasicAuth>(auth).password, "pass");
}

///
/// @brief Verifies that an ECMWF API credentials file, with a URL, key and email, gives Aviso bearer credentials with
///        the key as token.
///
ECF_TEST_CASE(can_load_ecmwf_api_credentials_as_bearer_token) {
    using namespace ecf::service::aviso;

    // The content of an ECMWF API credentials file ($HOME/.ecmwfapirc): the key is the token, the email is ignored
    auto file = make_auth_file(R"({ "url": "https://api.ecmwf.int/v1", "key": "0123456789abcdef", "email": "a@b.c" })");

    auto auth = load_auth(file.path().string());

    ECF_REQUIRE(std::holds_alternative<BearerAuth>(auth));
    ECF_CHECK_EQUAL(std::get<BearerAuth>(auth).token, "0123456789abcdef");
}

///
/// @brief Verifies that Aviso uses the key as a bearer token in preference to basic credentials when the file contains
///        an email, key, user name and password.
///
ECF_TEST_CASE(prefers_key_over_basic_credentials) {
    using namespace ecf::service::aviso;

    auto file = make_auth_file(R"({ "username": "user", "password": "pass", "email": "a@b.c", "key": "abc" })");

    auto auth = load_auth(file.path().string());

    ECF_REQUIRE(std::holds_alternative<BearerAuth>(auth));
    ECF_CHECK_EQUAL(std::get<BearerAuth>(auth).token, "abc");
}

///
/// @brief Verifies that Aviso rejects an empty credentials file path, a nonexistent file and files containing only a
///        token or only a key.
///
ECF_TEST_CASE(cannot_load_missing_or_unusable_credentials) {
    using namespace ecf::service::aviso;

    // No credentials file given
    ECF_CHECK_THROW(load_auth(""), std::runtime_error);

    // Credentials file does not exist
    ECF_CHECK_THROW(load_auth("/this/file/does/not/exist.json"), std::runtime_error);

    // Neither email and key, nor username and password
    auto token = make_auth_file(R"({ "token": "abc" })");
    try {
        load_auth(token.path().string());
        ECF_FAIL("Expected credentials without email and key, or username and password, to be rejected");
    }
    catch (const std::runtime_error& e) {
        ECF_CHECK(std::string{e.what()}.find("neither user nor key credentials") != std::string::npos);
    }

    // A key without email is not a valid credentials file
    auto key_only = make_auth_file(R"({ "key": "abc" })");
    ECF_CHECK_THROW(load_auth(key_only.path().string()), std::runtime_error);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_AvisoError)

///
/// @brief Verifies that the description of an HTTP 404 Aviso error gives the kind, status and request, and ends with
///        the notice on unsupported Aviso v1.
///
ECF_TEST_CASE(can_describe_error_naming_aviso_v1) {
    using namespace ecf::service::aviso;

    auto description = describe_error("http", 404, "Not Found", std::string{"abc-123"});

    ECF_CHECK_EQUAL(description,
                    "Aviso error (http, HTTP 404): Not Found [request abc-123]; " +
                        std::string{ecf::service::aviso::unsupported_v1});
}

///
/// @brief Verifies that the description of an Aviso error replaces single quotes with backquotes and line breaks with
///        spaces.
///
ECF_TEST_CASE(can_describe_error_without_quotes_nor_line_breaks) {
    using namespace ecf::service::aviso;

    auto description = describe_error("http", 400, "Field 'step' is invalid\nsee details");

    ECF_CHECK(description.find('\'') == std::string::npos);
    ECF_CHECK(description.find('\n') == std::string::npos);
    ECF_CHECK(description.find("Field `step` is invalid see details") != std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
