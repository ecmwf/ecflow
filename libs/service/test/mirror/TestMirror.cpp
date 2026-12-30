// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/service/mirror/Mirror.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Mirror)

ECF_TEST_SUITE(T_MirrorRequest)

///
/// @brief Verifies that a MirrorRequest keeps the attribute, path, host, port, polling, SSL and credentials values
///        given at construction.
///
ECF_TEST_CASE(can_create_parameterised_mirror_request) {
    using namespace ecf::service::mirror;

    MirrorRequest request{"/path/to/node:mirror", "path", "host", "1234", 60, true, "auth"};

    ECF_CHECK_EQUAL(request.attribute, "/path/to/node:mirror");
    ECF_CHECK_EQUAL(request.path, "path");
    ECF_CHECK_EQUAL(request.host, "host");
    ECF_CHECK_EQUAL(request.port, "1234");
    ECF_CHECK_EQUAL(request.polling, static_cast<uint32_t>(60));
    ECF_CHECK_EQUAL(request.ssl, true);
    ECF_CHECK_EQUAL(request.auth, "auth");
}

///
/// @brief Verifies that the text of a MirrorRequest contains the name of its type.
///
ECF_TEST_CASE(can_print_mirror_request) {
    using namespace ecf::service::mirror;

    MirrorRequest request{"/path/to/node:mirror", "path", "host", "1234", 60, true, "auth"};

    ECF_CHECK(MESSAGE(request).find("MirrorRequest") != std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_MirrorNotification)

///
/// @brief Verifies that a MirrorNotification keeps the path and the state given at construction.
///
ECF_TEST_CASE(can_create_parameterised_mirror_notification) {
    using namespace ecf::service::mirror;

    MirrorNotification notification{"path", MirrorData{1}};

    ECF_CHECK_EQUAL(notification.path(), "path");
    ECF_CHECK_EQUAL(notification.data().state, 1);
}

///
/// @brief Verifies that the text of a MirrorNotification contains the name of its type.
///
ECF_TEST_CASE(can_print_mirror_notification) {
    using namespace ecf::service::mirror;

    MirrorNotification notification{"path", MirrorData{1}};

    ECF_CHECK(MESSAGE(notification).find("MirrorNotification") != std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_MirrorError)

///
/// @brief Verifies that a MirrorError keeps the path given at construction, and gives its reason in single quotes.
///
ECF_TEST_CASE(can_create_parameterised_mirror_error) {
    using namespace ecf::service::mirror;

    MirrorError error{"path", "reason"};

    ECF_CHECK_EQUAL(error.path(), "path");
    ECF_CHECK_EQUAL(error.reason(), "'reason'");
}

///
/// @brief Verifies that the text of a MirrorError contains the name of its type.
///
ECF_TEST_CASE(can_print_mirror_error) {
    using namespace ecf::service::mirror;

    MirrorError error{"path", "reason"};

    ECF_CHECK(MESSAGE(error).find("MirrorError") != std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_MirrorResponse)

///
/// @brief Verifies that a MirrorResponse made from a notification holds that notification, with its path and state.
///
ECF_TEST_CASE(can_create_mirror_response_with_notification) {
    using namespace ecf::service::mirror;

    MirrorNotification notification{"path", MirrorData{1}};
    MirrorResponse response = notification;

    ECF_CHECK(std::holds_alternative<MirrorNotification>(response));
    ECF_CHECK_EQUAL(std::get<MirrorNotification>(response).path(), "path");
    ECF_CHECK_EQUAL(std::get<MirrorNotification>(response).data().state, 1);
}

///
/// @brief Verifies that a MirrorResponse made from an error holds that error, with its path and quoted reason.
///
ECF_TEST_CASE(can_create_mirror_response_with_error) {
    using namespace ecf::service::mirror;

    MirrorError error{"path", "reason"};
    MirrorResponse response = error;

    ECF_CHECK(std::holds_alternative<MirrorError>(response));
    ECF_CHECK_EQUAL(std::get<MirrorError>(response).path(), "path");
    ECF_CHECK_EQUAL(std::get<MirrorError>(response).reason(), "'reason'");
}

///
/// @brief Verifies that the text of a MirrorResponse holding a notification contains the name of the notification type.
///
ECF_TEST_CASE(can_print_mirror_response_with_notification) {
    using namespace ecf::service::mirror;

    MirrorNotification notification{"path", MirrorData{1}};
    MirrorResponse response = notification;

    ECF_CHECK(MESSAGE(response).find("MirrorNotification") != std::string::npos);
}

///
/// @brief Verifies that the text of a MirrorResponse holding an error contains the name of the error type.
///
ECF_TEST_CASE(can_print_mirror_response_with_error) {
    using namespace ecf::service::mirror;

    MirrorError error{"path", "reason"};
    MirrorResponse response = error;

    ECF_CHECK(MESSAGE(response).find("MirrorError") != std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
