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

ECF_TEST_CASE(test_copy_constructors) {
    MyDefsFixture theDefsFixture;

    DebugEquality debug_equality; // only as affect in DEBUG build
    Defs copy = Defs(theDefsFixture.defsfile_);
    ECF_CHECK_MESSAGE(copy == theDefsFixture.defsfile_, "copy constructor failed");
}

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

ECF_TEST_CASE(test_default_constructors) {
    Task t;
    ECF_CHECK_MESSAGE(t.check_defaults(), "constructor test for defaults failed");

    Task t2("fred");
    ECF_CHECK_MESSAGE(t2.check_defaults(), "constructor test for defaults failed");

    Suite s;
    ECF_CHECK_MESSAGE(s.check_defaults(), "constructor test for defaults failed");

    Suite s2("fred");
    ECF_CHECK_MESSAGE(s2.check_defaults(), "constructor test for defaults failed");

    Family f;
    ECF_CHECK_MESSAGE(f.check_defaults(), "constructor test for defaults failed");

    Family f2("fred");
    ECF_CHECK_MESSAGE(f2.check_defaults(), "constructor test for defaults failed");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
