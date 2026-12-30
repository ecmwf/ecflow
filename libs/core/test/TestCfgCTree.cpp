// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <string>
#include <variant>

#include "ecflow/core/cfg/CTree.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::cfg::CTree;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CfgCTree)

///
/// @brief Verifies that a configuration tree keeps the path and the typed value it was created with, including an empty
///        path and a null value.
///
ECF_TEST_CASE(test_tree_holds_path_and_node) {
    const CTree tree("/variables/ECF_PORT", std::int64_t{3141});
    ECF_CHECK_EQUAL(tree.path(), "/variables/ECF_PORT");
    ECF_REQUIRE(std::holds_alternative<std::int64_t>(tree.node()));
    ECF_CHECK_EQUAL(std::get<std::int64_t>(tree.node()), 3141);

    const CTree root("", CTree::Null{});
    ECF_CHECK_EQUAL(root.path(), "");
    ECF_CHECK(std::holds_alternative<CTree::Null>(root.node()));
}

///
/// @brief Verifies that a configuration tree with a mapping finds its children by key, and finds nothing for an unknown
///        or empty key.
///
ECF_TEST_CASE(test_find_in_mapping) {
    const CTree tree("",
                     CTree::Mapping{
                         {"b", CTree("/b", true)},
                         {"a", CTree("/a", std::string{"text"})},
                     });

    const auto* b = tree.find("b");
    ECF_REQUIRE(b);
    ECF_CHECK_EQUAL(b->path(), "/b");
    ECF_CHECK(std::get<bool>(b->node()));

    const auto* a = tree.find("a");
    ECF_REQUIRE(a);
    ECF_CHECK_EQUAL(std::get<std::string>(a->node()), "text");

    ECF_CHECK(tree.find("c") == nullptr);
    ECF_CHECK(tree.find("") == nullptr);
}

///
/// @brief Verifies that a configuration tree holding a sequence or a text finds no child, even for a key that resembles
///        its content.
///
ECF_TEST_CASE(test_find_outside_mapping) {
    // Only a mapping has keys
    const CTree sequence("", CTree::Sequence{CTree("/0", true)});
    ECF_CHECK(sequence.find("0") == nullptr);

    const CTree text("", std::string{"a"});
    ECF_CHECK(text.find("a") == nullptr);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
