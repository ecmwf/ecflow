// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "MyDefsFixture.hpp"
#include "PersistHelper.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_DefsStructurePersisteAndReload)

//=============================================================================
// This test case will save the defs file in old style format
// and the parse it back in. As we add different types to our defs fixture
// we can automatically check that what we save can be parsed back in.
// Specifically written to test the parser.
// Note: Aliases are *NOT* written in the defs file BUT are when in MIGRATE

///
/// @brief Verifies that the fixture definition survives a cereal checkpoint and, once its aliases are removed, a
///        definition file.
///
ECF_TEST_CASE(test_defs_structure_persistence_and_reload) {
    MyDefsFixture theDefsFixture;
    PersistHelper helper;
    ECF_CHECKM(helper.test_cereal_checkpt_and_reload(theDefsFixture.defsfile_), helper.errorMsg());

    // Note: Aliases are *NOT* written in PrintStyle::DEFS file
    // Hence in order for this test to pass, we must delete the alias first & reset task alias_no
    auto aliases = ecf::get_all_aliases(theDefsFixture.defsfile_);
    for (auto alias : aliases) {
        alias->parent()->isTask()->reset_alias_number();
        alias->remove();
    }
    ECF_CHECKM(helper.test_persist_and_reload(theDefsFixture.defsfile_, PrintStyle::DEFS), helper.errorMsg());
}

///
/// @brief Verifies that the complete fixture definition, aliases included, survives both a cereal checkpoint and a
///        checkpoint in the definition format.
///
ECF_TEST_CASE(test_defs_checkpt_persistence_and_reload) {
    MyDefsFixture theDefsFixture;
    PersistHelper helper;
    ECF_CHECKM(helper.test_cereal_checkpt_and_reload(theDefsFixture.defsfile_), helper.errorMsg());
    ECF_CHECKM(helper.test_defs_checkpt_and_reload(theDefsFixture.defsfile_), helper.errorMsg());
}

// This test is used to find a task given a path of the form:
//   suite/family/task
//    suite/family/family/task
//
void test_find_task_using_path(NodeContainer* f, const Defs& defs) {
    ECF_CHECKM(f == defs.findAbsNode(f->absNodePath()).get(), {"Could not find path ", f->absNodePath(), "\n"});

    for (auto node : f->children()) {
        ECF_CHECKM(node.get() == defs.findAbsNode(node->absNodePath()).get(),
                   {"Could not find path ", node->absNodePath(), "\n"});
        Family* family = node->isFamily();
        if (family) {
            test_find_task_using_path(family, defs);
        }
    }
}

///
/// @brief Verifies that every suite, family and task of the fixture definition is found by its absolute path.
///
ECF_TEST_CASE(test_find_task_using_paths) {
    MyDefsFixture theDefsFixture;

    const auto& suites = theDefsFixture.defsfile_.suites();
    for (suite_ptr suite : suites) {
        test_find_task_using_path(suite.get(), theDefsFixture.defsfile_);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
