// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_AvisoAttr)

///
/// @brief Verifies that an Aviso attribute keeps the name, URL, authentication path and quoted reason it is created
///        with, and adds single quotes to the listener.
///
ECF_TEST_CASE(can_create_aviso_attribute_with_all_parameters) {

    using namespace ecf;

    auto aviso = AvisoAttr{nullptr,
                           "A",
                           R"({ "event": "mars", "request": { "class": "od"} })",
                           "http://host:port",
                           0,
                           "/path/to/auth",
                           "'this is a reason'"};

    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.listener(), R"('{ "event": "mars", "request": { "class": "od"} }')");
    ECF_CHECK_EQUAL(aviso.url(), "http://host:port");
    ECF_CHECK_EQUAL(aviso.auth(), "/path/to/auth");
    ECF_CHECK_EQUAL(aviso.reason(), "'this is a reason'");
}

///
/// @brief Verifies that an Aviso attribute created without single quotes around the listener and the reason adds them
///        to both.
///
ECF_TEST_CASE(can_create_aviso_attribute_ensuring_single_quotes_when_absent) {

    using namespace ecf;

    // Notice the absence of single quotes, on both the listener and reason
    auto aviso = AvisoAttr{nullptr,
                           "A",
                           R"({ "event": "mars", "request": { "class": "od"} })",
                           "http://host:port",
                           0,
                           "/path/to/auth",
                           "this is a reason"};

    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.listener(), R"('{ "event": "mars", "request": { "class": "od"} }')");
    ECF_CHECK_EQUAL(aviso.url(), "http://host:port");
    ECF_CHECK_EQUAL(aviso.auth(), "/path/to/auth");
    ECF_CHECK_EQUAL(aviso.reason(), "'this is a reason'");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
