// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "MyDefsFixture.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

// #define UPDATE_TESTS 1

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Migration)

///
/// @brief Verifies that default constructed definitions survive a save and restore, and that the stored files of an
///        empty suite, family, task and limit still restore to default objects.
///
ECF_TEST_CASE(test_default_constructor_persistence) {
    std::string file_name = File::test_data("libs/node/test/data/migration/", "libs/node");

    Defs defs;
    Suite suite;
    Family family;
    Task task;

    // Cannot persist server variable are dependent on HOST.i.e ECF_LISTS,ECF_CHECK,etc
    // Hence is not cross-platform
    doSave(file_name + "Defs.def", defs);

#ifdef UPDATE_TESTS
    doSave(file_name + "Suite.def", suite);
    doSave(file_name + "Family.def", family);
    doSave(file_name + "Task.def", task);
    doSave(file_name + "Limit.def", Limit());
#endif

    DebugEquality debug_equality; // only as affect in DEBUG build
    do_restore<Defs>(file_name + "Defs.def", defs);
    do_restore<Suite>(file_name + "Suite.def", suite);
    do_restore<Family>(file_name + "Family.def", family);
    do_restore<Task>(file_name + "Task.def", task);
    do_restore<Limit>(file_name + "Limit.def", Limit());

    fs::remove(file_name + "Defs.def"); // Remove the file. Comment out for debugging
}

///
/// @brief Verifies that the fixture definition is restored unchanged both from a cereal archive and from a checkpoint
///        file in the definition format.
///
ECF_TEST_CASE(test_compare_cereal_and_defs_checkpt_file) {
    std::string file_name = File::test_data("libs/node/test/data/migration/", "libs/node");

    // Cannot save these tests since server variable use HOST which is different for each platform
    MyDefsFixture fixture;
    doSave(file_name + "cereal.checkpt", fixture.fixtureDefsFile());
    fixture.fixtureDefsFile().write_to_checkpt_file(file_name + "defs.checkpt");

    DebugEquality debug_equality; // only as affect in DEBUG build
    do_restore<Defs>(file_name + "cereal.checkpt", fixture.fixtureDefsFile());

    Defs defs;
    defs.restore(file_name + "defs.checkpt");
    ECF_CHECKM(defs == fixture.fixtureDefsFile(), " ");

    fs::remove(file_name + "defs.checkpt");   // Remove the file. Comment out for debugging
    fs::remove(file_name + "cereal.checkpt"); // Remove the file. Comment out for debugging
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
