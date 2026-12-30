// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "MyDefsFixture.hpp"
#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_CopyConstructor)

///
/// @brief Verifies that a copy of full definitions is equal to the original.
///
ECF_TEST_CASE(test_copy_constructors) {
    MyDefsFixture theDefsFixture;

    DebugEquality debug_equality; // only as affect in DEBUG build
    Defs copy = Defs(theDefsFixture.defsfile_);
    ECF_CHECKM(copy == theDefsFixture.defsfile_, "copy constructor failed");
}

///
/// @brief Verifies that tasks with the same autorestore still differ when only one of them has an autocancel or an
///        autoarchive.
///
ECF_TEST_CASE(test_node_equality_continues_after_equal_autorestore) {
    Task original("task");
    original.add_autorestore(AutoRestoreAttr({"/suite/family"}));

    Task with_autocancel(original);
    Task with_autoarchive(original);
    ECF_CHECK(original == with_autocancel);
    ECF_CHECK(original == with_autoarchive);

    with_autocancel.addAutoCancel(AutoCancelAttr(1));
    ECF_CHECK(!(original == with_autocancel));
    ECF_CHECK(!(with_autocancel == original));

    with_autoarchive.add_autoarchive(AutoArchiveAttr(1));
    ECF_CHECK(!(original == with_autoarchive));
    ECF_CHECK(!(with_autoarchive == original));
}

///
/// @brief Verifies that a task, suite or family has default values when constructed with or without a name.
///
ECF_TEST_CASE(test_default_constructors) {
    Task t;
    ECF_CHECKM(t.check_defaults(), "constructor test for defaults failed");

    Task t2("fred");
    ECF_CHECKM(t2.check_defaults(), "constructor test for defaults failed");

    Suite s;
    ECF_CHECKM(s.check_defaults(), "constructor test for defaults failed");

    Suite s2("fred");
    ECF_CHECKM(s2.check_defaults(), "constructor test for defaults failed");

    Family f;
    ECF_CHECKM(f.check_defaults(), "constructor test for defaults failed");

    Family f2("fred");
    ECF_CHECKM(f2.check_defaults(), "constructor test for defaults failed");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
