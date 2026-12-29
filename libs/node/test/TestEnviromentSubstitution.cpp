// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_EnvironmentSubstitution)

ECF_TEST_CASE(test_environment_substitution) {
    Defs defs;
    Suite* s = nullptr;
    {
        suite_ptr suite = defs.add_suite("suite");
        s               = suite.get();
        suite->addVariable(Variable::new_variable("AVI", "avi"));

        std::vector<std::pair<std::string, std::string>> env;
        env.emplace_back(ecf::environment::ECF_HOME, std::string("/home/smshome"));
        env.emplace_back(std::string("FRED"), std::string("/home/fred"));
        env.emplace_back(std::string("BILL"), std::string("/home/bill"));
        env.emplace_back(std::string("JANE"), std::string("/home/jane"));
        env.emplace_back(std::string("REP"), std::string("$REP/bill"));
        defs.server_state().add_or_update_user_variables(env);
    }

    // Check for recursive, in which case we only substitute once
    std::string expected = "$REP/bill";
    std::string cmd      = "$REP";
    ECF_REQUIRE_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    // See page 31, section 5.1 variable inheritance, of SMS users guide
    cmd      = "$ECF_HOME";
    expected = "/home/smshome";
    ECF_REQUIRE_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "$ECF_HOME/include";
    expected = "/home/smshome/include";
    ECF_REQUIRE_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "$ECF_HOME$FRED$BILL$JANE";
    expected = "/home/smshome/home/fred/home/bill/home/jane";
    ECF_REQUIRE_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "$ECF_HOME/$FRED/$BILL/$JANE";
    expected = "/home/smshome//home/fred//home/bill//home/jane";
    ECF_CHECK_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%PATH";
    expected = "%PATH";
    ECF_CHECK_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "$$";
    expected = "$$";
    ECF_CHECK_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "$ERROR$";
    expected = "$ERROR$";
    ECF_CHECK_MESSAGE(!s->variable_dollar_substitution(cmd),
                      " substitution expected to fail since ERROR does not exist");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "";
    expected = "";
    ECF_CHECK_MESSAGE(s->variable_dollar_substitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
