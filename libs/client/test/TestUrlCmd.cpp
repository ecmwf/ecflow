// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>
#include <string>

#include "ecflow/client/UrlCmd.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_UrlCmd)

//=============================================================================
// This will test the UrlCmd.

///
/// @brief Verifies that UrlCmd builds a task's browser command from inherited suite variables and throws for an unknown
///        path or a missing definition.
///
ECF_TEST_CASE(test_url_cmd) {
    std::string path = File::test_data("libs/client/test/data/lifecycle.txt", "libs/client");

    defs_ptr defs = Defs::create();

    std::string errorMsg, warningMsg;
    bool parse = defs->restore(path, errorMsg, warningMsg);
    ECF_CHECKM(parse, errorMsg);

    // Check error conditions
    ECF_REQUIRE_THROW(UrlCmd(defs, "a made up name"), std::runtime_error);
    ECF_REQUIRE_THROW(UrlCmd(defs_ptr(), "/suite1/family1/a"), std::runtime_error);

    // The Url command relies on variable substitution, hence we must ensure that
    // generated variables are created.
    defs->beginAll();

    UrlCmd urlCmd(defs, "/suite1/family1/a");
    std::string expected = "${BROWSER:=firefox} -new-tab https://confluence.ecmwf.int/display/ECFLOW/ecflow+home";
    std::string actual   = urlCmd.getUrl();
    ECF_CHECKM(expected == actual, {"Expected '", expected, "' but found ", actual});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
