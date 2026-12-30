// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "MyDefsFixture.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE_WITH(U_Node, MyDefsFixture)

ECF_TEST_SUITE(T_Persistence)

// Allow for multiple archives
static void testPersistence(const Defs& fixtureDefs) {
    std::string check_pt_file = "fixture_defs.check";
    fixtureDefs.cereal_save_as_checkpt(check_pt_file);
    std::string error_msg;
    ECF_CHECKM(fixtureDefs.checkInvariants(error_msg), error_msg);

    Defs restoredDefs;
    restoredDefs.cereal_restore_from_checkpt(check_pt_file);
    error_msg.clear();
    ECF_CHECKM(restoredDefs.checkInvariants(error_msg), error_msg);

    bool theyCompare = (restoredDefs == fixtureDefs);
    if (!theyCompare) {

        std::cout << "Dump restored defs\n" << ecf::as_string(restoredDefs, PrintStyle::DEFS) << "\n";
        std::cout << "Dump fixture defs\n" << ecf::as_string(fixtureDefs, PrintStyle::DEFS) << "\n";

        ECF_CHECKM(theyCompare, "restored defs file is not same as fixtureDefs defs file");
    }

    std::cout << " check pt file_size: " << fs::file_size(check_pt_file) << "\n";

    // Uncomment if you want see what this file looks like
    fs::remove(check_pt_file);
}

///
/// @brief Verifies that the fixture definition is restored unchanged from a cereal checkpoint file, and satisfies its
///        invariants before and after.
///
ECF_TEST_CASE(test_node_tree_persistence_text) {
    ECF_CHECKM(true, ""); // stop boost complaining about no assertions
    testPersistence(fixtureDefsFile());
}

///
/// @brief Verifies that every node of the fixture definition is recreated unchanged from its own text, written in the
///        MIGRATE and NET styles.
///
ECF_TEST_CASE(test_node_defs_persistence) {
    const Defs& defs = fixtureDefsFile();
    auto nodes       = ecf::get_all_nodes(defs);
    ECF_REQUIREM(nodes.size() > 0, "Expected nodes");
    for (auto& node : nodes) {
        std::string node_as_defs_string = ecf::as_string(node, PrintStyle::MIGRATE);
        node_ptr the_copy               = Node::create(node_as_defs_string);
        ECF_REQUIREM(the_copy, {"Failed to create node ", node->absNodePath(), " from string:\n", node_as_defs_string});
        ECF_REQUIREM(*the_copy == *node, "Nodes not the same");
    }
    for (auto& node : nodes) {
        std::string node_as_defs_string = ecf::as_string(node, PrintStyle::NET);
        node_ptr the_copy               = Node::create(node_as_defs_string);
        ECF_REQUIREM(the_copy, {"Failed to create node ", node->absNodePath(), " from string:\n", node_as_defs_string});
        ECF_REQUIREM(*the_copy == *node, "Nodes not the same");
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
