// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#define BOOST_TEST_MODULE Test_Server
#include <boost/test/included/unit_test.hpp>

#include "ecflow/test/scaffold/Provisioning.hpp"

///
/// @brief Clears an empty ECF_PASSWD and ECF_CUSTOM_PASSWD for the whole run of the unit tests.
///
/// The unit tests build the server environment in the test process, and the server environment refuses an empty
/// value of either variable; an empty value set for the clients of the tests is therefore cleared. No test of
/// u_server runs a client, which would find the variables undefined.
///
struct WithoutEmptyPasswordFileVariablesFixture
{
    ecf::test::scaffold::WithoutEmptyPasswordFileVariables without_empty_password_file_variables;
};

BOOST_TEST_GLOBAL_FIXTURE(WithoutEmptyPasswordFileVariablesFixture);
