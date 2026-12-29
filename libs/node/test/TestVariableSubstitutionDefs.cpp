// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_VariableSubstitutionDefs)

ECF_TEST_CASE(test_defs_variable_substitution) {
    Defs defs;
    {
        std::vector<std::pair<std::string, std::string>> pairs = {{"AVI", "avi"},
                                                                  {"BAHRA", "bahra"},
                                                                  {"LOWER", "10"},
                                                                  {"PATH", "/fred/bill/joe"},
                                                                  {"fred", "%bill%"},
                                                                  {"bill", "%fred%"},
                                                                  {"hello", "%hello%"},
                                                                  {"mary", "%jane%"},
                                                                  {"jane", "10"}};

        std::vector<Variable> vec;
        for (auto& [name, value] : pairs) {
            vec.push_back(Variable::new_variable(name, value));
        }
        defs.server_state().add_or_update_user_variables(vec);
    }

    // See page 31, section 5.1 variable inheritance, of SMS users guide
    std::string cmd      = "%AVI%-%BAHRA%-%LOWER%-%AVI%";
    std::string expected = "avi-bahra-10-avi";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), "substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%ECF_VERSION%";
    expected = Version::full();
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), "substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%PATH%";
    expected = "/fred/bill/joe";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "/%AVI%/%BAHRA%/%LOWER%%PATH%";
    expected = "/avi/bahra/10/fred/bill/joe";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%mary%";
    expected = "10"; // double substitution
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%fred%";
    expected = "%fred%"; // infinite substitution
    ECF_CHECK_MESSAGE(!defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%hello%";
    expected = "%hello%"; // infinite substitution
    ECF_CHECK_MESSAGE(!defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = Ecf::MICRO();
    expected = Ecf::MICRO();
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%PATH";
    expected = "%PATH";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%%";
    expected = "%";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%ERROR%";
    expected = "%ERROR%";
    ECF_CHECK_MESSAGE(!defs.variableSubstitution(cmd), " substitution expected to fail since ERROR does not exist");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "";
    expected = "";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    // new rules
    // %<VAR>:substitute %
    // If we find VAR, then use it, else use substitute
    cmd      = "%AVI:goblly gook%";
    expected = "avi";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%PATH:goblly::: gook%";
    expected = "/fred/bill/joe";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%LOWER:fred% %AVI:fred2%";
    expected = "10 avi";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%LOWER:fred% %AVI:fred2";
    expected = "10 %AVI:fred2";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%NULL:goblly gook%";
    expected = "goblly gook";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%NULL::goblly gook%";
    expected = ":goblly gook";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%NULL:%";
    expected = "";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%:%";
    expected = "";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed ");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");
}

ECF_TEST_CASE(test_defs_variable_substitution_double_micro) {
    Defs defs;

    std::string cmd      = "%%";
    std::string expected = "%";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%%%";
    expected = "%%";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%%%%";
    expected = "%%";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "%%%%%";
    expected = "%%%";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), " substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "date +%%Y.%%m.%%d";
    expected = "date +%Y.%m.%d";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), "substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    cmd      = "printf %%02d %HOUR:00%";
    expected = "printf %02d 00";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), "substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");

    defs.server_state().add_or_update_user_variables("HOUR", "hammer time");
    cmd      = "printf %%02d %HOUR:00%";
    expected = "printf %02d hammer time";
    ECF_CHECK_MESSAGE(defs.variableSubstitution(cmd), "substitution failed");
    ECF_CHECK_MESSAGE(cmd == expected, "expected '" << expected << "' but found '" << cmd << "'");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
