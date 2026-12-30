// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/core/Converter.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Defs)

///
/// @brief Verifies that absorbing other definitions, one of whose suites has an existing name, leaves the other
///        definitions without suites.
///
ECF_TEST_CASE(test_defs_absorb) {
    // Create a defs file corresponding to:
    // suite suite1
    //  family family
    //   	task t1
    //  endfamily
    // endsuite
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("suite1");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
    }
    // Then ABSORB a new def
    // suite suite1-n
    //   family family
    //   		task suite1_task1
    //   endfamily
    // endsuite
    Defs otherDefs;
    {
        for (int i = 0; i < 14; ++i) {
            suite_ptr suite1 = otherDefs.add_suite("suite" + ecf::convert_to<std::string>(i));
            family_ptr fam   = suite1->add_family("family");
            fam->add_task("suite1_task1");
        }
    }

    theDefs.absorb(&otherDefs, true);
    ECF_CHECKM(otherDefs.suites().empty(), "absorb failed");
}

///
/// @brief Verifies that absorbing other definitions takes their suite and their server user variables.
///
ECF_TEST_CASE(test_defs_absorb_server_user_variables) {
    Defs theDefs;
    Defs otherDefs;
    {
        otherDefs.server_state().add_or_update_user_variables("VAR1", "VAL");
        otherDefs.server_state().add_or_update_user_variables("VAR2", "VAL");
        otherDefs.server_state().add_or_update_user_variables("VAR3", "VAL");
        otherDefs.add_suite("suite");
    }

    ECF_CHECKM(theDefs.server_state().user_variables().empty(), "Expected no server user variables");

    theDefs.absorb(&otherDefs, true);

    ECF_CHECKM(otherDefs.suites().empty(), "absorb failed");
    ECF_CHECKM(theDefs.suites().size() == 1, "absorb failed");
    ECF_CHECKM(theDefs.server_state().user_variables().size() == 3, "Expected 3 server user variables");
}

///
/// @brief Verifies that handle_migration removes the edit history of paths that do not exist, and keeps the history of
///        the root.
///
ECF_TEST_CASE(test_ECFLOW_1684) {
    Defs defs;
    defs.add_edit_history("/", "request");
    defs.add_edit_history("/a/made/up/path1", "request");
    defs.add_edit_history("/a/made/up/path1", "request2");
    defs.add_edit_history("/a/made/up/path2", "request2");
    defs.add_edit_history("/a/made/up/path3", "request2");

    ECF_CHECKM(defs.get_edit_history().size() == 4,
               {"Expected edit history of size 4 but found ", defs.get_edit_history().size()});

    // This should remove all edit history, where the history paths do not exist as nodes in a defs, BUT need to leave
    // ROOT as is though.
    defs.handle_migration();
    ECF_CHECKM(defs.get_edit_history().size() == 1,
               {"Expected edit history of size 1 but found ", defs.get_edit_history().size()});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
