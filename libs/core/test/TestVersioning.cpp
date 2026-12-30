// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestVersioning.hpp"

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Versioning)

// This class will create a Class X. This is serialised.
// This class is then reloaded, with different kinds of version changes, to base version 0;
// Note: we simulate different release of class X, by using name spaces
//       This is possible since the name space is not written.

///
/// @brief Verifies that a class saved in its first version is restored after a data member is added, renamed, or
///        changed from integer to string.
///
ECF_TEST_CASE(test_versioning) {
    {
        // write out version 0; This will be reloaded with different version of X
        const version0::X t = version0::X(10);
        ecf::save("version0", t);
    }

    {
        // Version 1 adds a new data member: i.e min_
        version_new_data_member::X t;
        ecf::restore("version0", t);
        ECF_CHECKM(t == version_new_data_member::X(10, 0), "Should be the same");
    }

    {
        // Version 1 change data member name: from hour_ -> hours_:
        // This required no change at all. Since serialisation relies on order.
        version_change_dm_name::X t;
        ecf::restore("version0", t);
        ECF_CHECKM(t == version_change_dm_name::X(10), "Should be the same");
    }

    {
        // Version 1 change data member type: from int -> string :
        version_change_dm_type::X t;
        ecf::restore("version0", t);
        ECF_CHECKM(t == version_change_dm_type::X("10"),
                   {"Reading integer as string expected '10', but found string ", t.str()});
    }

    // remove the generate file
    fs::remove("version0");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
