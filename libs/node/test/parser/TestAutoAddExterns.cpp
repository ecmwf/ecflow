// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/File.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_AutoAddExterns)

// Test that automatic add of externs
ECF_TEST_CASE(test_auto_add_externs) {
    std::string path = File::test_data("libs/node/test/parser/data/single_defs/test_auto_add_extern.def", "parser");
    size_t mega_file_size = fs::file_size(path);
    ECF_TEST_DBG("using file: " << path << " of size(" << mega_file_size << " MB)");

    Defs defs;
    std::string errorMsg, warningMsg;
    ECF_REQUIRE_MESSAGE(defs.restore(path, errorMsg, warningMsg), "Expected no errors, but found " << errorMsg);
    ECF_REQUIRE_MESSAGE(warningMsg.empty(), "Expected no warnings but found:\n" << warningMsg);

    // Check number of extrens read in: Duplicate should be ignore
    ECF_REQUIRE_MESSAGE(defs.externs().size() == 11,
                        "Expected 11 externs as starting point but found " << defs.externs().size() << "\n"
                                                                           << ecf::as_string(defs, PrintStyle::MIGRATE)
                                                                           << "\n");

    // Test auto extern generation. Do not remove existing extern's
    defs.auto_add_externs(false /* remove_existing_externs_first*/);
    ECF_REQUIRE_MESSAGE(defs.externs().size() == 11,
                        "Expected 11, auto_add_extern(false) gave: " << defs.externs().size() << "\n"
                                                                     << ecf::as_string(defs, PrintStyle::MIGRATE)
                                                                     << "\n");

    // By removing the externs read, in we can determine the real number of extern;s from
    // parsing all the trigger expressions, and inlimit references
    defs.auto_add_externs(true /* remove_existing_externs_first*/);
    ECF_REQUIRE_MESSAGE(defs.externs().size() == 10,
                        "Expected 10 externs, since redundant externs removed, auto_add_extern(true) gave: "
                            << defs.externs().size() << "\n"
                            << ecf::as_string(defs, PrintStyle::MIGRATE) << "\n");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
