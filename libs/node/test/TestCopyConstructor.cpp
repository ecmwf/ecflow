// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include <boost/test/unit_test.hpp>

#include "MyDefsFixture.hpp"
#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(U_Node)

BOOST_AUTO_TEST_SUITE(T_CopyConstructor)

BOOST_AUTO_TEST_CASE(test_copy_constructors) {
    ECF_NAME_THIS_TEST();
    MyDefsFixture theDefsFixture;

    DebugEquality debug_equality; // only as affect in DEBUG build
    Defs copy = Defs(theDefsFixture.defsfile_);
    BOOST_CHECK_MESSAGE(copy == theDefsFixture.defsfile_, "copy constructor failed");
}

BOOST_AUTO_TEST_CASE(test_node_equality_continues_after_equal_autorestore) {
    ECF_NAME_THIS_TEST();

    Task original("task");
    original.add_autorestore(AutoRestoreAttr({"/suite/family"}));

    Task with_autocancel(original);
    Task with_autoarchive(original);
    BOOST_CHECK(original == with_autocancel);
    BOOST_CHECK(original == with_autoarchive);

    with_autocancel.addAutoCancel(AutoCancelAttr(1));
    BOOST_CHECK(!(original == with_autocancel));
    BOOST_CHECK(!(with_autocancel == original));

    with_autoarchive.add_autoarchive(AutoArchiveAttr(1));
    BOOST_CHECK(!(original == with_autoarchive));
    BOOST_CHECK(!(with_autoarchive == original));
}

BOOST_AUTO_TEST_CASE(test_default_constructors) {
    ECF_NAME_THIS_TEST();

    Task t;
    BOOST_CHECK_MESSAGE(t.check_defaults(), "constructor test for defaults failed");

    Task t2("fred");
    BOOST_CHECK_MESSAGE(t2.check_defaults(), "constructor test for defaults failed");

    Suite s;
    BOOST_CHECK_MESSAGE(s.check_defaults(), "constructor test for defaults failed");

    Suite s2("fred");
    BOOST_CHECK_MESSAGE(s2.check_defaults(), "constructor test for defaults failed");

    Family f;
    BOOST_CHECK_MESSAGE(f.check_defaults(), "constructor test for defaults failed");

    Family f2("fred");
    BOOST_CHECK_MESSAGE(f2.check_defaults(), "constructor test for defaults failed");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
