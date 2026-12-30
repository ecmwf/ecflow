// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <vector>

#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/PTree.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

std::string test_data_file(const std::string& name) {
    std::string path = ecf::File::test_data("libs/core/test/data/PTree", "libs/core");
    return path + "/" + name;
}

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_PTree)

///
/// @brief Verifies that a default property tree is empty, and is not a leaf, an object or an array.
///
ECF_TEST_CASE(ctor_default_constructor_produces_null_empty_node) {
    using ecf::PTree;

    PTree t;
    ECF_CHECK(t.empty());
    ECF_CHECK(!t.is_leaf());
    ECF_CHECK(!t.is_object());
    ECF_CHECK(!t.is_array());
}

///
/// @brief Verifies that a property tree created from a text is a leaf without children, and gives back the text.
///
ECF_TEST_CASE(ctor_string_constructor_produces_leaf_node) {
    using ecf::PTree;

    PTree t("hello");
    ECF_CHECK(t.is_leaf());
    ECF_CHECK(t.empty());
    ECF_CHECK(!t.is_object());
    ECF_CHECK(!t.is_array());
    ECF_CHECK(t.get_value<std::string>() == "hello");
}

///
/// @brief Verifies that a property tree created from an integer is a leaf, and gives its value as an integer or as
///        text.
///
ECF_TEST_CASE(ctor_int_constructor_produces_leaf_node) {
    using ecf::PTree;

    PTree t(42);
    ECF_CHECK(t.is_leaf());
    ECF_CHECK(t.empty());
    ECF_CHECK(t.get_value<int>() == 42);
    // Also accessible as string
    ECF_CHECK(t.get_value<std::string>() == "42");
}

///
/// @brief Verifies that a property tree created from a string literal gives back the text.
///
ECF_TEST_CASE(ctor_cstring_constructor_produces_leaf_node) {
    using ecf::PTree;

    PTree t("literal");
    ECF_CHECK(t.get_value<std::string>() == "literal");
}

///
/// @brief Verifies that changing a copy of a property tree leaves the original unchanged.
///
ECF_TEST_CASE(ctor_copy_constructor_does_not_share_content) {
    using ecf::PTree;

    PTree a;
    a.put("x", std::string("10"));
    PTree b = a; // copy
    ECF_CHECK(b.get<std::string>("x") == "10");

    // Mutating b does not affect a
    b.put("x", std::string("99"));
    ECF_CHECK(a.get<std::string>("x") == "10");
    ECF_CHECK(b.get<std::string>("x") == "99");
}

///
/// @brief Verifies that a property tree created by a move has the content of the original.
///
ECF_TEST_CASE(ctor_move_constructor_transfers_content) {
    using ecf::PTree;

    PTree a;
    a.put("k", std::string("v"));
    PTree b = std::move(a);
    ECF_CHECK(b.get<std::string>("k") == "v");
}

///
/// @brief Verifies that clearing a property tree with one key leaves it empty and without that key.
///
ECF_TEST_CASE(clear_resets_to_null) {
    using ecf::PTree;

    PTree t;
    t.put("key", std::string("value"));
    ECF_CHECK(!t.empty());
    t.clear();
    ECF_CHECK(t.empty());
    ECF_CHECK(!t.contains("key"));
}

///
/// @brief Verifies that a property tree with a child is an object, is not empty and is not a leaf.
///
ECF_TEST_CASE(object_node_is_not_a_leaf_and_not_empty_when_it_has_children) {
    using ecf::PTree;

    PTree t;
    t.put("a", std::string("1"));
    ECF_CHECK(!t.empty());
    ECF_CHECK(t.is_object());
    ECF_CHECK(!t.is_leaf());
}

///
/// @brief Verifies that a string stored in a property tree is returned unchanged.
///
ECF_TEST_CASE(put_and_get_string_round_trip) {
    using ecf::PTree;

    PTree t;
    t.put("name", std::string("Alice"));
    ECF_CHECK(t.get<std::string>("name") == "Alice");
}

///
/// @brief Verifies that an integer stored in a property tree is returned as the same integer.
///
ECF_TEST_CASE(put_and_get_int_round_trip) {
    using ecf::PTree;

    PTree t;
    t.put("count", 7);
    ECF_CHECK(t.get<int>("count") == 7);
}

///
/// @brief Verifies that a string literal stored in a property tree is returned as a string.
///
ECF_TEST_CASE(put_cstring_and_get_string) {
    using ecf::PTree;

    PTree t;
    t.put("key", "value");
    ECF_CHECK(t.get<std::string>("key") == "value");
}

///
/// @brief Verifies that storing a second value at the same key of a property tree replaces the first.
///
ECF_TEST_CASE(put_overwrites_existing_value) {
    using ecf::PTree;

    PTree t;
    t.put("x", std::string("first"));
    t.put("x", std::string("second"));
    ECF_CHECK(t.get<std::string>("x") == "second");
}

///
/// @brief Verifies that values stored at a dotted path of two levels are returned from the same path.
///
ECF_TEST_CASE(put_and_get_with_2_level_dotted_path) {
    using ecf::PTree;

    PTree t;
    t.put("server.host", std::string("localhost"));
    t.put("server.port", 3141);
    ECF_CHECK(t.get<std::string>("server.host") == "localhost");
    ECF_CHECK(t.get<int>("server.port") == 3141);
}

///
/// @brief Verifies that a value stored at a dotted path of four levels is returned from the same path.
///
ECF_TEST_CASE(put_and_get_with_4_level_dotted_path) {
    using ecf::PTree;

    PTree t;
    t.put("server.notification.aborted.enabled", std::string("true"));
    ECF_CHECK(t.get<std::string>("server.notification.aborted.enabled") == "true");
}

///
/// @brief Verifies that storing a value at a dotted path creates every node on the way to it.
///
ECF_TEST_CASE(intermediate_nodes_are_created_automatically) {
    using ecf::PTree;

    PTree t;
    t.put("a.b.c.d", std::string("deep"));
    ECF_CHECK(t.contains("a"));
    ECF_CHECK(t.contains("a.b"));
    ECF_CHECK(t.contains("a.b.c"));
    ECF_CHECK(t.contains("a.b.c.d"));
}

///
/// @brief Verifies that reading a missing key gives the default, for strings, integers and string literals.
///
ECF_TEST_CASE(get_with_default_returns_default_when_path_is_absent) {
    using ecf::PTree;

    PTree t;
    ECF_CHECK(t.get<std::string>("missing", "default") == "default");
    ECF_CHECK(t.get<int>("missing", -1) == -1);
    ECF_CHECK(t.get("missing", "fallback") == "fallback");
    ECF_CHECK(t.get("missing", std::string("fallback")) == "fallback");
}

///
/// @brief Verifies that reading a missing key inside an existing node gives the default.
///
ECF_TEST_CASE(get_with_default_returns_default_when_intermediate_path_is_absent) {
    using ecf::PTree;

    PTree t;
    t.put("a.b", std::string("x"));
    // "a.c" never set
    ECF_CHECK(t.get<std::string>("a.c", "nope") == "nope");
}

///
/// @brief Verifies that reading a missing path without a default throws PTreePathError.
///
ECF_TEST_CASE(get_without_default_throws_when_path_is_absent) {
    using ecf::PTree;

    PTree t;
    ECF_CHECK_THROW(t.get<std::string>("no.such.path"), ecf::PTreePathError);
}

///
/// @brief Verifies that the error for a missing path can be caught as std::runtime_error.
///
ECF_TEST_CASE(get_without_default_throws_via_JsonPathError_catchable_as_runtime_error) {
    using ecf::PTree;

    PTree t;
    bool caught = false;
    try {
        t.get<std::string>("missing");
    }
    catch (const std::runtime_error&) {
        caught = true;
    }
    ECF_CHECK(caught);
}

///
/// @brief Verifies that reading an existing key gives its value, not the default, for a path without a dot.
///
ECF_TEST_CASE(get_works_with_single_segment_path_without_dot) {
    using ecf::PTree;

    PTree t;
    t.put("key", std::string("val"));
    ECF_CHECK(t.get<std::string>("key", "") == "val");
}

///
/// @brief Verifies that an integer stored as text can be read as an integer.
///
ECF_TEST_CASE(get_int_coerces_string_encoded_integers) {
    using ecf::PTree;

    PTree t;
    t.put("x", std::string("100")); // stored as JSON string
    ECF_CHECK(t.get<int>("x", 0) == 100);
}

///
/// @brief Verifies that a value stored as an integer can be read as a string.
///
ECF_TEST_CASE(get_string_coerces_int_typed_json_values) {
    using ecf::PTree;

    PTree t;
    t.put("n", 42);
    ECF_CHECK(t.get<std::string>("n", "") == "42");
}

///
/// @brief Verifies that a leaf created from an integer gives its value as a string.
///
ECF_TEST_CASE(value_string_on_int_node_returns_string_representation) {
    using ecf::PTree;

    PTree leaf(99);
    ECF_CHECK(leaf.get_value<std::string>() == "99");
}

///
/// @brief Verifies that a leaf created from a string of digits gives its value as an integer.
///
ECF_TEST_CASE(value_int_on_string_with_int_node_works) {
    using ecf::PTree;

    PTree leaf(std::string("42"));
    ECF_CHECK(leaf.get_value<int>() == 42);
}

///
/// @brief Verifies that reading a text that is not a number as an integer gives the default instead of throwing.
///
ECF_TEST_CASE(get_with_default_does_not_throw_on_type_mismatch_returns_default) {
    using ecf::PTree;

    PTree t;
    t.put("x", std::string("not_a_number"));
    // Conversion string→int fails; should return default, not throw
    ECF_CHECK(t.get<int>("x", -99) == -99);
}

///
/// @brief Verifies that a property tree contains a stored path and each of the nodes leading to it.
///
ECF_TEST_CASE(contains_returns_true_for_existing_paths) {
    using ecf::PTree;

    PTree t;
    t.put("a.b.c", std::string("v"));
    ECF_CHECK(t.contains("a"));
    ECF_CHECK(t.contains("a.b"));
    ECF_CHECK(t.contains("a.b.c"));
}

///
/// @brief Verifies that a property tree does not contain unknown keys, unknown siblings, or paths that continue below a
///        leaf.
///
ECF_TEST_CASE(contains_returns_false_for_absent_paths) {
    using ecf::PTree;

    PTree t;
    t.put("a.b", std::string("v"));
    ECF_CHECK(!t.contains("a.c"));
    ECF_CHECK(!t.contains("x"));
    ECF_CHECK(!t.contains("a.b.c.d"));
}

///
/// @brief Verifies that an existing subtree is returned as a tree whose keys are relative to it.
///
ECF_TEST_CASE(get_child_optional_returns_value_for_existing_subtree) {
    using ecf::PTree;

    PTree t;
    t.put("server.host", std::string("h1"));
    t.put("server.port", 1234);

    auto opt = t.get_child_optional("server");
    ECF_REQUIRE(opt.has_value());
    ECF_CHECK(opt->get<std::string>("host") == "h1");
    ECF_CHECK(opt->get<int>("port") == 1234);
}

///
/// @brief Verifies that asking an empty property tree for a subtree returns nothing instead of throwing.
///
ECF_TEST_CASE(get_child_optional_returns_nullopt_for_absent_path) {
    using ecf::PTree;

    PTree t;
    auto opt = t.get_child_optional("nonexistent");
    ECF_CHECK(!opt.has_value());
}

///
/// @brief Verifies that iterating over a returned subtree visits its keys in the order in which they were stored.
///
ECF_TEST_CASE(get_child_optional_can_iterate_the_returned_subtree) {
    using ecf::PTree;

    PTree t;
    t.put("section.a", std::string("1"));
    t.put("section.b", std::string("2"));

    auto opt = t.get_child_optional("section");
    ECF_REQUIRE(opt.has_value());

    std::vector<std::string> keys;
    for (const auto& [k, v] : *opt) {
        keys.push_back(k);
    }

    ECF_CHECK(keys.size() == 2);
    ECF_CHECK(keys[0] == "a");
    ECF_CHECK(keys[1] == "b");
}

///
/// @brief Verifies that a property tree with an array element is an array, is not empty and is not a leaf.
///
ECF_TEST_CASE(array_node_is_not_empty_after_push_back) {
    using ecf::PTree;

    PTree arr;
    arr.push_back_array_element(PTree("x"));
    ECF_CHECK(!arr.empty());
    ECF_CHECK(arr.is_array());
    ECF_CHECK(!arr.is_leaf());
}

///
/// @brief Verifies that adding an array element to a default property tree turns the tree into an array.
///
ECF_TEST_CASE(push_back_array_element_converts_null_node_to_array) {
    using ecf::PTree;

    PTree arr;
    arr.push_back_array_element(PTree("a"));
    ECF_CHECK(arr.is_array());
}

///
/// @brief Verifies that array elements are visited in the order in which they were added, each with an empty key.
///
ECF_TEST_CASE(push_back_array_element_appends_elements_in_order) {
    using ecf::PTree;

    PTree arr;
    arr.push_back_array_element(PTree("first"));
    arr.push_back_array_element(PTree("second"));
    arr.push_back_array_element(PTree("third"));

    std::vector<std::string> result;
    for (const auto& [k, v] : arr) {
        ECF_CHECK(k.empty()); // anonymous key
        result.push_back(v.get_value<std::string>());
    }
    ECF_REQUIRE(result.size() == 3);
    ECF_CHECK(result[0] == "first");
    ECF_CHECK(result[1] == "second");
    ECF_CHECK(result[2] == "third");
}

///
/// @brief Verifies that integers added as array elements are read back as integers, in order.
///
ECF_TEST_CASE(push_back_array_element_with_int_leaves) {
    using ecf::PTree;

    PTree arr;
    for (int i : {10, 20, 30}) {
        arr.push_back_array_element(PTree(i));
    }

    std::vector<int> result;
    for (const auto& [k, v] : arr) {
        result.push_back(v.get_value<int>());
    }

    ECF_REQUIRE(result.size() == 3);
    ECF_CHECK(result[0] == 10);
    ECF_CHECK(result[1] == 20);
    ECF_CHECK(result[2] == 30);
}

///
/// @brief Verifies that a list of strings stored as an array under a key is read back unchanged, as done by the
///        settings of the viewer.
///
ECF_TEST_CASE(vsettings_style_build_vector_string_as_array_and_retrieve_it) {
    using ecf::PTree;

    std::vector<std::string> original = {"host1:3141", "host2:3141", "host3:3141"};

    // Build
    PTree root;
    PTree arr;
    for (const auto& s : original) {
        arr.push_back_array_element(PTree(s));
    }
    root.put_child("favourites", arr);

    // Retrieve
    auto opt = root.get_child_optional("favourites");
    ECF_REQUIRE(opt.has_value());
    std::vector<std::string> retrieved;
    for (const auto& [k, v] : *opt) {
        retrieved.push_back(v.get_value<std::string>());
    }

    ECF_CHECK(retrieved == original);
}

///
/// @brief Verifies that a list of integers stored as an array under a key is read back unchanged, as done by the
///        settings of the viewer.
///
ECF_TEST_CASE(vsettings_style_build_vector_int_as_array_and_retrieve_it) {
    using ecf::PTree;

    std::vector<int> original = {1, 2, 3, 5, 8, 13};

    PTree root;
    PTree arr;
    for (int n : original) {
        arr.push_back_array_element(PTree(n));
    }
    root.put_child("counts", arr);

    auto opt = root.get_child_optional("counts");
    ECF_REQUIRE(opt.has_value());
    std::vector<int> retrieved;
    for (const auto& [k, v] : *opt) {
        retrieved.push_back(v.get_value<int>());
    }

    ECF_CHECK(retrieved == original);
}

///
/// @brief Verifies that an array of objects with two text fields is read back in order, each object with its own
///        values.
///
ECF_TEST_CASE(vsettings_style_build_array_of_object_subtrees) {
    using ecf::PTree;

    // Simulate: for each tab, build a sub-JsonTree and push it into an array.
    struct TabInfo
    {
        std::string id, name;
    };
    std::vector<TabInfo> tabs = {{"0", "Ops"}, {"1", "Research"}, {"2", "Backup"}};

    PTree root;
    PTree arr;
    for (const auto& tab : tabs) {
        PTree sub;
        sub.put("id", tab.id);
        sub.put("name", tab.name);
        arr.push_back_array_element(sub);
    }
    root.put_child("tabs", arr);

    // Retrieve
    auto opt = root.get_child_optional("tabs");
    ECF_REQUIRE(opt.has_value());

    std::vector<TabInfo> retrieved;
    for (const auto& [k, v] : *opt) {
        ECF_CHECK(k.empty());
        retrieved.push_back({v.get<std::string>("id"), v.get<std::string>("name")});
    }

    ECF_REQUIRE(retrieved.size() == 3);
    ECF_CHECK(retrieved[0].id == "0");
    ECF_CHECK(retrieved[0].name == "Ops");
    ECF_CHECK(retrieved[1].id == "1");
    ECF_CHECK(retrieved[1].name == "Research");
    ECF_CHECK(retrieved[2].id == "2");
    ECF_CHECK(retrieved[2].name == "Backup");
}

///
/// @brief Verifies that a default property tree is empty, while an array with two elements is not.
///
ECF_TEST_CASE(empty_array_node_reports_empty_eq_true) {
    using ecf::PTree;

    PTree arr;
    arr.push_back_array_element(PTree("x"));
    arr.push_back_array_element(PTree("y"));
    ECF_CHECK(!arr.empty());

    PTree empty_arr;
    ECF_CHECK(empty_arr.empty());
}

///
/// @brief Verifies that an array with two elements stored under a key is read back with both elements.
///
ECF_TEST_CASE(put_child_with_empty_array_node_round_trips_correctly) {
    using ecf::PTree;

    PTree root;
    PTree arr; // null, empty
    arr.push_back_array_element(PTree("a"));
    arr.push_back_array_element(PTree("b"));
    root.put_child("list", arr);

    auto list_opt = root.get_child_optional("list");
    ECF_REQUIRE(list_opt.has_value());
    int count = 0;
    for ([[maybe_unused]] const auto& item : *list_opt) {
        ++count;
    }
    ECF_CHECK(count == 2);
}

///
/// @brief Verifies that the elements of an array of numbers stored as text can be read as integers.
///
ECF_TEST_CASE(iterate_array_of_string_encoded_ints_array_coercion) {
    using ecf::PTree;

    PTree arr;
    arr.push_back_array_element(PTree(std::string("1")));
    arr.push_back_array_element(PTree(std::string("2")));
    arr.push_back_array_element(PTree(std::string("3")));

    PTree root;
    root.put_child("ids", arr);

    std::vector<int> result;
    auto ids_opt = root.get_child_optional("ids");
    ECF_REQUIRE(ids_opt.has_value());
    for (const auto& [k, v] : *ids_opt) {
        result.push_back(v.get_value<int>());
    }

    ECF_CHECK(result == std::vector({1, 2, 3}));
}

///
/// @brief Verifies that adding an array element to a property tree with named children throws PTreeInvalidStateError.
///
ECF_TEST_CASE(push_back_array_element_throws_if_node_already_has_named_children) {
    using ecf::PTree;

    PTree t;
    t.put("key", std::string("val")); // now t is an object
    ECF_CHECK_THROW(t.push_back_array_element(PTree("oops")), ecf::PTreeInvalidStateError);
}

///
/// @brief Verifies that iterating over a property tree gives each key with its own value, in order.
///
ECF_TEST_CASE(object_iteration_yields_key_value_pairs) {
    ecf::PTree t;
    t.put("alpha", std::string("a"));
    t.put("beta", std::string("b"));
    t.put("gamma", std::string("c"));

    std::vector<std::string> keys, values;
    for (const auto& [k, v] : t) {
        keys.push_back(k);
        values.push_back(v.get_value<std::string>());
    }

    ECF_REQUIRE(keys.size() == 3);
    ECF_CHECK(keys[0] == "alpha");
    ECF_CHECK(values[0] == "a");
    ECF_CHECK(keys[1] == "beta");
    ECF_CHECK(values[1] == "b");
    ECF_CHECK(keys[2] == "gamma");
    ECF_CHECK(values[2] == "c");
}

///
/// @brief Verifies that the keys of a property tree keep the order in which they were stored, and are not sorted.
///
ECF_TEST_CASE(insertion_order_is_preserved_for_object_nodes) {
    ecf::PTree t;
    std::vector<std::string> inserted = {"zebra", "apple", "mango", "kiwi", "banana"};
    for (const auto& k : inserted) {
        t.put(k, std::string("v"));
    }

    std::vector<std::string> observed;
    for (const auto& [k, v] : t) {
        observed.push_back(k);
    }

    ECF_CHECK(observed == inserted);
}

///
/// @brief Verifies that nested loops over a property tree visit every leaf with its outer and inner keys, in order.
///
ECF_TEST_CASE(nested_object_iteration_VConfig_MenuHandler_pattern) {
    ecf::PTree root;
    root.put("a.x", std::string("1"));
    root.put("a.y", std::string("2"));
    root.put("b.x", std::string("3"));

    std::vector<std::pair<std::string, std::string>> leaves;
    for (const auto& [outer_key, outer_val] : root) {
        for (const auto& [inner_key, inner_val] : outer_val) {
            leaves.emplace_back(outer_key + "." + inner_key, inner_val.get_value<std::string>());
        }
    }

    ECF_REQUIRE(leaves.size() == 3);
    ECF_CHECK(leaves[0].first == "a.x");
    ECF_CHECK(leaves[0].second == "1");
    ECF_CHECK(leaves[1].first == "a.y");
    ECF_CHECK(leaves[1].second == "2");
    ECF_CHECK(leaves[2].first == "b.x");
    ECF_CHECK(leaves[2].second == "3");
}

///
/// @brief Verifies that nested iteration yields four palette entries, with Window first in the active and inactive
///        groups and the expected active Window colour.
///
ECF_TEST_CASE(two_level_iteration_Palette_pattern_outer_key_inner_key_leaf_value) {
    ecf::PTree palette;
    palette.put("active.Window", std::string("#f0f0f0"));
    palette.put("active.Highlight", std::string("#0078d4"));
    palette.put("inactive.Window", std::string("#d8d8d8"));
    palette.put("inactive.Highlight", std::string("#4a9fcf"));

    std::vector<std::tuple<std::string, std::string, std::string>> entries;
    for (const auto& [group, group_node] : palette) {
        for (const auto& [role, role_node] : group_node) {
            entries.emplace_back(group, role, role_node.get_value<std::string>());
        }
    }

    ECF_REQUIRE(entries.size() == 4);
    ECF_CHECK(std::get<0>(entries[0]) == "active");
    ECF_CHECK(std::get<1>(entries[0]) == "Window");
    ECF_CHECK(std::get<2>(entries[0]) == "#f0f0f0");
    ECF_CHECK(std::get<0>(entries[2]) == "inactive");
    ECF_CHECK(std::get<1>(entries[2]) == "Window");
}

///
/// @brief Verifies that iterating over a default property tree visits nothing, since its begin and end are equal.
///
ECF_TEST_CASE(iterating_a_null_node_yields_nothing) {
    ecf::PTree t;
    int count = 0;
    for ([[maybe_unused]] const auto& item : t) {
        ++count;
    }
    ECF_CHECK(count == 0);
    ECF_CHECK(t.begin() == t.end());
}

///
/// @brief Verifies that iterating over an empty subtree stored under a key visits nothing.
///
ECF_TEST_CASE(iterating_an_empty_object_yields_nothing) {
    using ecf::PTree;

    PTree t;
    t.put_child("sub", PTree());
    auto opt = t.get_child_optional("sub");
    ECF_REQUIRE(opt.has_value());
    int count = 0;
    for ([[maybe_unused]] const auto& item : *opt) {
        ++count;
    }
    ECF_CHECK(count == 0);
}

///
/// @brief Verifies that finding an existing key gives an iterator to that key and its subtree.
///
ECF_TEST_CASE(find_returns_iterator_to_child_when_key_exists) {
    ecf::PTree t;
    t.put("rules.color", std::string("red"));
    t.put("rules.bold", std::string("true"));

    auto it = t.find("rules");
    ECF_CHECK(it != t.end());
    ECF_CHECK(it->first == "rules");
    // The second is a subtree — iterate it
    std::vector<std::string> child_keys;
    for (const auto& [k, v] : it->second) {
        child_keys.push_back(k);
    }
    ECF_CHECK(child_keys == std::vector<std::string>({"color", "bold"}));
}

///
/// @brief Verifies that finding an unknown key gives the end iterator.
///
ECF_TEST_CASE(find_returns_end_when_key_is_absent) {
    ecf::PTree t;
    t.put("a", std::string("1"));
    auto it = t.find("nonexistent");
    ECF_CHECK(it == t.end());
}

///
/// @brief Verifies that the patterns of a set of highlighting rules can be collected by finding a key inside each rule.
///
ECF_TEST_CASE(highlighter_style_pattern_find_nested_find_get_value) {
    ecf::PTree root;
    root.put("ecfscript.0.pattern", std::string("^%[A-Z]+%"));
    root.put("ecfscript.0.color", std::string("#0000cc"));
    root.put("ecfscript.1.pattern", std::string("#.*$"));
    root.put("ecfscript.1.color", std::string("#808080"));

    auto itTop = root.find("ecfscript");
    ECF_REQUIRE(itTop != root.end());

    std::vector<std::string> patterns;
    for (const auto& [rule_key, rule_node] : itTop->second) {
        auto itPar = rule_node.find("pattern");
        if (itPar != rule_node.end()) {
            patterns.push_back(itPar->second.get_value<std::string>());
        }
    }
    ECF_REQUIRE(patterns.size() == 2);
    ECF_CHECK(patterns[0] == "^%[A-Z]+%");
    ECF_CHECK(patterns[1] == "#.*$");
}

///
/// @brief Verifies that storing a subtree at an existing key replaces the old subtree completely.
///
ECF_TEST_CASE(put_child_replaces_existing_subtree) {
    using ecf::PTree;

    PTree root;
    root.put("sub.a", std::string("old"));

    PTree replacement;
    replacement.put("b", std::string("new"));
    root.put_child("sub", replacement);

    ECF_CHECK(!root.contains("sub.a"));
    ECF_CHECK(root.get<std::string>("sub.b") == "new");
}

///
/// @brief Verifies that a subtree added under a new key can be read, and that the existing keys are kept.
///
ECF_TEST_CASE(add_child_appends_overwrites_a_direct_child) {
    using ecf::PTree;

    PTree root;
    root.put("x", std::string("1"));

    PTree extra;
    extra.put("y", std::string("2"));
    root.add_child("extra", extra);

    ECF_CHECK(root.get<std::string>("x") == "1");
    ECF_CHECK(root.get<std::string>("extra.y") == "2");
}

///
/// @brief Verifies that the children of one property tree can be added one by one to another, which keeps its own keys.
///
ECF_TEST_CASE(vconfig_savesettings_pattern_splice_subtree_children_into_parent) {
    using ecf::PTree;

    PTree server_settings;
    server_settings.put("host", std::string("prod.ecflow.int"));
    server_settings.put("port", 3141);
    server_settings.put("timeout", 30);

    PTree global;
    global.put("version", std::string("7.0"));
    for (const auto& [k, v] : server_settings) {
        global.add_child(k, v);
    }

    ECF_CHECK(global.get<std::string>("version") == "7.0");
    ECF_CHECK(global.get<std::string>("host") == "prod.ecflow.int");
    ECF_CHECK(global.get<int>("port") == 3141);
    ECF_CHECK(global.get<int>("timeout") == 30);
}

///
/// @brief Verifies that the post-increment of an iterator returns the old position and advances to the next key.
///
ECF_TEST_CASE(post_increment_iterator_works_correctly) {
    ecf::PTree t;
    t.put("a", std::string("1"));
    t.put("b", std::string("2"));

    auto it    = t.begin();
    auto first = it++; // post-increment: returns copy of old position
    ECF_CHECK(first->first == "a");
    ECF_CHECK(it->first == "b");
}

///
/// @brief Verifies that an iterator advanced step by step gives each key and value, and then reaches the end.
///
ECF_TEST_CASE(iterator_with_view_has_correct_first_and_second) {
    using ecf::PTree;

    PTree root;
    root.put("alpha", std::string("A"));
    root.put("beta", std::string("B"));
    root.put("gamma", std::string("C"));

    auto it = root.begin();
    ECF_CHECK(it->first == "alpha");
    ECF_CHECK(it->second.get_value<std::string>() == "A");
    ++it;
    ECF_CHECK(it->first == "beta");
    ECF_CHECK(it->second.get_value<std::string>() == "B");
    ++it;
    ECF_CHECK(it->first == "gamma");
    ECF_CHECK(it->second.get_value<std::string>() == "C");
    ++it;
    ECF_CHECK(it == root.end());
}

///
/// @brief Verifies that dereferencing an iterator repeatedly gives the same child object, and not a copy.
///
ECF_TEST_CASE(iterator_dereference_returns_stable_reference_not_copy) {
    // Verification:
    //   (a) Correct key and value are accessible on a large subtree.
    //   (b) operator* on the same position returns the same address on every call
    //       (stable reference into children_, not a new allocation each time).
    //   (c) operator-> and operator* give consistent addresses.

    using ecf::PTree;

    // Build a child with many items so any copy would be clearly non-trivial.
    PTree large_child;
    for (int i = 0; i < 50; ++i) {
        large_child.put("key" + std::to_string(i), std::to_string(i));
    }

    PTree root;
    root.add_child("child", large_child);

    auto it = root.begin();

    // (a) Values are correct
    ECF_CHECK(it->first == "child");
    ECF_CHECK(it->second.contains("key0"));
    ECF_CHECK(it->second.get<std::string>("key0") == "0");
    ECF_CHECK(it->second.get<std::string>("key49") == "49");

    // (b) Same address on repeated dereference at the same position:
    //     a new deep copy would produce a different heap address each time.
    const PTree* addr1 = &(*it).second;
    const PTree* addr2 = &(*it).second;
    ECF_CHECK_EQUAL(addr1, addr2);

    // (c) operator-> and operator* are consistent
    ECF_CHECK_EQUAL(&it->second, &(*it).second);
}

///
/// @brief Verifies that an iterator gives another child object, with its own key and value, after being advanced.
///
ECF_TEST_CASE(iterator_cache_is_reset_and_reflects_new_position_after_increment) {
    using ecf::PTree;

    PTree root;
    root.put("x", std::string("1"));
    root.put("y", std::string("2"));

    auto it          = root.begin();
    const PTree* p_x = &it->second; // address of first child
    ++it;
    const PTree* p_y = &it->second; // address of second child

    // Different positions must give different addresses (different children).
    ECF_CHECK_NE(p_x, p_y);
    ECF_CHECK(it->first == "y");
    ECF_CHECK(it->second.get_value<std::string>() == "2");
}

///
/// @brief Verifies that nested loops with structured bindings visit all 100 items of a tree with five groups.
///
ECF_TEST_CASE(iterator_structured_bindings_work_over_large_nested_tree) {
    using ecf::PTree;

    PTree root;
    for (int group = 0; group < 5; ++group) {
        PTree sub;
        for (int item = 0; item < 20; ++item) {
            sub.put("item" + std::to_string(item), std::string("val") + std::to_string(group * 20 + item));
        }
        root.add_child("group" + std::to_string(group), sub);
    }

    int groups_seen = 0;
    int total_items = 0;
    for (const auto& [gk, gv] : root) {
        ++groups_seen;
        ECF_CHECK(gk.substr(0, 5) == "group");
        for (const auto& [ik, iv] : gv) {
            ++total_items;
            ECF_CHECK(!iv.get_value<std::string>().empty());
        }
    }

    ECF_CHECK_EQUAL(groups_seen, 5);
    ECF_CHECK_EQUAL(total_items, 100);
}

///
/// @brief Verifies that the copy returned by a post-increment still gives the key and value of the old position, for
///        children that are leaves.
///
ECF_TEST_CASE(iterator_post_increment_copy_holds_correct_view_of_old_position) {
    using ecf::PTree;

    PTree root;
    root.add_child("first_key", PTree(std::string("first_val")));
    root.add_child("second_key", PTree(std::string("second_val")));

    auto it   = root.begin();
    auto prev = it++; // prev = copy before advance, it = second child

    ECF_CHECK(prev->first == "first_key");
    ECF_CHECK(prev->second.get_value<std::string>() == "first_val");
    ECF_CHECK(it->first == "second_key");
    ECF_CHECK(it->second.get_value<std::string>() == "second_val");
}

///
/// @brief Verifies that integers stored under a common parent are read back as integers when a default is also given.
///
ECF_TEST_CASE(vsettings_put_int_get_int_round_trip_at_nested_path) {
    ecf::PTree pt;
    pt.put("geom.x", 100);
    pt.put("geom.y", 200);
    ECF_CHECK(pt.get<int>("geom.x", 0) == 100);
    ECF_CHECK(pt.get<int>("geom.y", 0) == 200);
}

///
/// @brief Verifies that the texts true and false are read back as stored, and not replaced by the opposite default.
///
ECF_TEST_CASE(vsettings_booleans_stored_as_true_or_false_strings) {
    ecf::PTree pt;
    pt.put("notification.aborted.enabled", std::string("true"));
    pt.put("notification.submitted.enabled", std::string("false"));

    ECF_CHECK(pt.get<std::string>("notification.aborted.enabled", "false") == "true");
    ECF_CHECK(pt.get<std::string>("notification.submitted.enabled", "true") == "false");
}

///
/// @brief Verifies that a string literal given as the default is used only when the key is missing.
///
ECF_TEST_CASE(vsettings_string_get_with_cstring_default) {
    ecf::PTree pt;
    pt.put("theme", std::string("dark"));
    ECF_CHECK(pt.get("theme", "light") == "dark");
    ECF_CHECK(pt.get("missing", "light") == "light");
}

///
/// @brief Verifies that a list of recent files stored as an array is read back in the same order.
///
ECF_TEST_CASE(vsettings_get_child_optional_iterate_array) {
    using ecf::PTree;

    std::vector<std::string> expected = {"a.def", "b.def", "c.def"};
    PTree pt;
    PTree arr;
    for (const auto& s : expected) {
        arr.push_back_array_element(PTree(s));
    }
    pt.put_child("recentFiles", arr);

    auto opt = pt.get_child_optional("recentFiles");
    ECF_REQUIRE(opt.has_value());

    std::vector<std::string> result;
    for (const auto& [k, v] : *opt) {
        result.push_back(v.get_value<std::string>());
    }
    ECF_CHECK(result == expected);
}

///
/// @brief Verifies that asking for the subtree of a setting that was never stored returns nothing.
///
ECF_TEST_CASE(vsettings_get_child_optional_is_nullopt_for_absent_key) {
    ecf::PTree pt;
    auto opt = pt.get_child_optional("nonexistent");
    ECF_CHECK(!opt.has_value());
}

///
/// @brief Verifies that an array of sessions, each with text and integer fields, is read back in order with all its
///        values.
///
ECF_TEST_CASE(vsettings_array_of_subtrees_with_vector_vsettings_pattern) {
    using ecf::PTree;

    struct Session
    {
        std::string id, server;
        int width;
    };
    std::vector<Session> sessions = {{"0", "oper", 1280}, {"1", "rd", 800}, {"2", "backup", 640}};

    PTree pt;
    PTree arr;
    for (const auto& s : sessions) {
        PTree sub;
        sub.put("id", s.id);
        sub.put("server", s.server);
        sub.put("width", s.width);
        arr.push_back_array_element(sub);
    }
    pt.put_child("sessions", arr);

    // Retrieve and verify
    auto opt = pt.get_child_optional("sessions");
    ECF_REQUIRE(opt.has_value());

    std::vector<Session> retrieved;
    for (const auto& [k, v] : *opt) {
        retrieved.push_back({v.get<std::string>("id"), v.get<std::string>("server"), v.get<int>("width")});
    }

    ECF_REQUIRE(retrieved.size() == 3);
    ECF_CHECK(retrieved[0].id == "0");
    ECF_CHECK(retrieved[0].server == "oper");
    ECF_CHECK(retrieved[0].width == 1280);
    ECF_CHECK(retrieved[1].id == "1");
    ECF_CHECK(retrieved[1].server == "rd");
    ECF_CHECK(retrieved[1].width == 800);
    ECF_CHECK(retrieved[2].id == "2");
    ECF_CHECK(retrieved[2].server == "backup");
    ECF_CHECK(retrieved[2].width == 640);
}

///
/// @brief Verifies that clearing a property tree removes nested and top-level keys alike.
///
ECF_TEST_CASE(vsettings_clear_empties_the_whole_tree) {
    ecf::PTree pt;
    pt.put("a.b.c", std::string("deep"));
    pt.put("x", 99);
    ECF_CHECK(!pt.empty());

    pt.clear();
    ECF_CHECK(pt.empty());
    ECF_CHECK(!pt.contains("a"));
    ECF_CHECK(!pt.contains("x"));
}

///
/// @brief Verifies that a leaf is reported as empty, since it has no children, while a node with children is neither
///        empty nor a leaf.
///
ECF_TEST_CASE(vconfig_leaf_vs_subtree_empty_distinguishes_them) {
    ecf::PTree root;
    root.put("gui.default", std::string("10"));  // leaf
    root.put("gui.section.x", std::string("y")); // section has children

    // Leaf node (string)
    auto opt_leaf = root.get_child_optional("gui.default");
    ECF_REQUIRE(opt_leaf.has_value());
    ECF_CHECK(opt_leaf->empty()); // leaf → empty = true (no children)
    ECF_CHECK(opt_leaf->is_leaf());

    // Sub-section (object with children)
    auto opt_sec = root.get_child_optional("gui.section");
    ECF_REQUIRE(opt_sec.has_value());
    ECF_CHECK(!opt_sec->empty()); // has children → empty = false
    ECF_CHECK(!opt_sec->is_leaf());
}

///
/// @brief Verifies that settings read from a returned subtree give the stored values, and the default for a missing
///        setting.
///
ECF_TEST_CASE(vconfig_loadimportedsettings_pattern) {
    ecf::PTree imported;
    imported.put("server.host", std::string("prod.ecflow.int"));
    imported.put("server.timeout", std::string("60"));

    if (auto opt = imported.get_child_optional("server")) {
        ECF_CHECK(opt->get<std::string>("host", "localhost") == "prod.ecflow.int");
        ECF_CHECK(opt->get<std::string>("timeout", "30") == "60");
        ECF_CHECK(opt->get<std::string>("missing", "none") == "none");
    }
    else {
        ECF_FAIL("expected server subtree to exist");
    }
}

///
/// @brief Verifies that server settings added key by key to a global configuration are found at its top level, beside
///        the version.
///
ECF_TEST_CASE(vconfig_savesettings_splice_top_level_children_via_add_child) {
    using ecf::PTree;

    PTree server_settings;
    server_settings.put("host", std::string("oper"));
    server_settings.put("port", 3141);
    server_settings.put("timeout", 30);

    // "global" config tree starts with some data
    PTree global;
    global.put("version", std::string("7.0.0"));

    // Splice
    for (const auto& [k, v] : server_settings) {
        global.add_child(k, v);
    }

    ECF_CHECK(global.get<std::string>("version") == "7.0.0");
    ECF_CHECK(global.get<std::string>("host") == "oper");
    ECF_CHECK(global.get<int>("port") == 3141);
    ECF_CHECK(global.get<int>("timeout") == 30);
}

///
/// @brief Verifies that a tree built from server fields and a list of suites gives them back, with the port stored as
///        text read as an integer.
///
ECF_TEST_CASE(vconfig_readrcfile_pattern_build_tree_from_key_value_pairs_suite_list_array) {
    using ecf::PTree;

    PTree pt;
    pt.put("server.name", std::string("oper_server"));
    pt.put("server.host", std::string("ecflow-oper.ecmwf.int"));
    pt.put("server.port", std::string("3141")); // rc files use strings

    std::vector<std::string> suite_names = {"oper", "rd", "wave"};
    PTree suites;
    for (const auto& s : suite_names) {
        suites.push_back_array_element(PTree(s));
    }
    pt.put_child("suites", suites);

    ECF_CHECK(pt.get<std::string>("server.name") == "oper_server");
    ECF_CHECK(pt.get<std::string>("server.host") == "ecflow-oper.ecmwf.int");
    ECF_CHECK(pt.get<int>("server.port", 0) == 3141);

    auto opt = pt.get_child_optional("suites");
    ECF_REQUIRE(opt.has_value());
    std::vector<std::string> result;
    for (const auto& [k, v] : *opt) {
        result.push_back(v.get_value<std::string>());
    }
    ECF_CHECK(result == suite_names);
}

///
/// @brief Verifies that each field of a menu item is read as stored, and that a missing field gives the string literal
///        used as default.
///
ECF_TEST_CASE(menuhandler_get_with_string_literal_default_on_each_field) {
    ecf::PTree item;
    item.put("command", std::string("execute"));
    item.put("handler", std::string("NodeHandler"));
    item.put("icon", std::string("run.png"));

    ECF_CHECK(item.get("command", "NoCommand") == "execute");
    ECF_CHECK(item.get("handler", "") == "NodeHandler");
    ECF_CHECK(item.get("icon", "") == "run.png");
    ECF_CHECK(item.get("tooltip", "") == "");           // uses default
    ECF_CHECK(item.get("enabled", "false") == "false"); // uses default
}

///
/// @brief Verifies that two arrays of objects stored in one tree, for menus and menu items, each keep their own order.
///
ECF_TEST_CASE(menuhandler_top_level_plus_nested_iteration_order_preserved) {
    using ecf::PTree;

    PTree root;

    // menus array
    PTree menus;
    for (const auto& name : {"Node", "Server", "NodeContext"}) {
        PTree m;
        m.put("name", std::string(name));
        menus.push_back_array_element(m);
    }
    root.put_child("menus", menus);

    // menu_items array
    PTree items;
    for (const auto& cmd : {"execute", "suspend", "requeue"}) {
        PTree item;
        item.put("command", std::string(cmd));
        item.put("handler", std::string("NodeHandler"));
        items.push_back_array_element(item);
    }
    root.put_child("menu_items", items);

    // Verify order
    std::vector<std::string> menu_names, item_cmds;
    auto menus_opt = root.get_child_optional("menus");
    auto items_opt = root.get_child_optional("menu_items");
    ECF_REQUIRE(menus_opt.has_value());
    ECF_REQUIRE(items_opt.has_value());
    for (const auto& [k, v] : *menus_opt) {
        menu_names.push_back(v.get("name", ""));
    }
    for (const auto& [k, v] : *items_opt) {
        item_cmds.push_back(v.get("command", ""));
    }

    ECF_CHECK(menu_names == std::vector<std::string>({"Node", "Server", "NodeContext"}));
    ECF_CHECK(item_cmds == std::vector<std::string>({"execute", "suspend", "requeue"}));
}

///
/// @brief Verifies that a JSON file yields the expected string, integer and nested address values and retains the key
///        of an empty object.
///
ECF_TEST_CASE(read_json_parses_simple_json) {
    ecf::PTree t;
    ECF_REQUIRE_NO_THROW(read_json(test_data_file("simple.json"), t));

    ECF_CHECK(t.get<std::string>("name") == "Alice");
    ECF_CHECK(t.get<int>("age") == 30);
    ECF_CHECK(t.get<std::string>("address.city") == "London");
    ECF_CHECK(t.get<std::string>("address.zip") == "EC1A 1BB");
    ECF_CHECK(t.contains("empty_obj"));
}

///
/// @brief Verifies that numbers and booleans written as strings in a JSON file are read as strings, and that a number
///        can also be read as an integer.
///
ECF_TEST_CASE(read_json_parses_settings_json_with_string_encoded_scalars) {
    ecf::PTree t;
    ECF_REQUIRE_NO_THROW(read_json(test_data_file("settings.json"), t));

    // Top-level scalars stored as strings (boost convention)
    ECF_CHECK(t.get<std::string>("tabCount") == "3");
    ECF_CHECK(t.get<std::string>("currentTabId") == "0");
    ECF_CHECK(t.get<std::string>("theme") == "dark");

    // Coerce string-encoded int
    ECF_CHECK(t.get<int>("tabCount", 0) == 3);

    // Nested path
    ECF_CHECK(t.get<std::string>("server.notification.aborted.enabled") == "true");
    ECF_CHECK(t.get<std::string>("server.notification.aborted.maxItems") == "100");
    ECF_CHECK(t.get<std::string>("geom.x") == "100");
}

///
/// @brief Verifies that an array of strings in a JSON file is read in the order of the file, with empty keys.
///
ECF_TEST_CASE(read_json_parses_settings_json_with_favourites_array_in_order) {
    ecf::PTree t;
    read_json(test_data_file("settings.json"), t);

    auto opt = t.get_child_optional("favourites");
    ECF_REQUIRE(opt.has_value());

    std::vector<std::string> hosts;
    for (const auto& [k, v] : *opt) {
        ECF_CHECK(k.empty()); // anonymous key == array element
        hosts.push_back(v.get_value<std::string>());
    }
    ECF_REQUIRE(hosts.size() == 3);
    ECF_CHECK(hosts[0] == "host1:3141");
    ECF_CHECK(hosts[1] == "host2:3141");
    ECF_CHECK(hosts[2] == "host3:3141");
}

///
/// @brief Verifies that a JSON array of tabs retains its order and that each element has an empty key and the expected
///        identifier and name.
///
ECF_TEST_CASE(read_json_parses_settings_json_tabs_array_of_objects) {
    ecf::PTree t;
    read_json(test_data_file("settings.json"), t);

    auto opt = t.get_child_optional("tabs");
    ECF_REQUIRE(opt.has_value());

    std::vector<std::string> ids, names;
    for (const auto& [k, v] : *opt) {
        ECF_CHECK(k.empty());
        ids.push_back(v.get<std::string>("id"));
        names.push_back(v.get<std::string>("name"));
    }
    ECF_REQUIRE(ids.size() == 3);
    ECF_CHECK(ids[0] == "0");
    ECF_CHECK(names[0] == "Operations");
    ECF_CHECK(ids[1] == "1");
    ECF_CHECK(names[1] == "Research");
    ECF_CHECK(ids[2] == "2");
    ECF_CHECK(names[2] == "Backup");
}

///
/// @brief Verifies that a JSON file of menus is read with its three menus, and that the first menu item has the
///        expected fields.
///
ECF_TEST_CASE(read_json_parses_menu_json_following_menuhandler_infopanelhandler_pattern) {
    ecf::PTree t;
    ECF_REQUIRE_NO_THROW(read_json(test_data_file("menu.json"), t));

    // Top-level keys: menus and menu_items
    auto menus_opt = t.get_child_optional("menus");
    ECF_REQUIRE(menus_opt.has_value());
    int menu_count = 0;
    for ([[maybe_unused]] const auto& m : *menus_opt) {
        ++menu_count;
    }
    ECF_CHECK(menu_count == 3);

    auto items_opt = t.get_child_optional("menu_items");
    ECF_REQUIRE(items_opt.has_value());

    // First item
    auto it = items_opt->begin();
    ECF_REQUIRE(it != items_opt->end());
    ECF_CHECK(it->second.get("command", std::string("NoCommand")) == "execute");
    ECF_CHECK(it->second.get("handler", std::string("")) == "NodeHandler");
    ECF_CHECK(it->second.get("enabled", std::string("false")) == "true");
    ECF_CHECK(it->second.get("missing_key", std::string("def")) == "def"); // default fallback
}

///
/// @brief Verifies that a JSON file of palettes is read with its three groups in order, and with a value for every
///        colour role.
///
ECF_TEST_CASE(read_json_parses_palette_json_with_2_level_iteration) {
    ecf::PTree t;
    ECF_REQUIRE_NO_THROW(read_json(test_data_file("palette.json"), t));

    std::vector<std::string> groups;
    for (const auto& [group, roles] : t) {
        groups.push_back(group);
        for (const auto& [role, colour] : roles) {
            ECF_CHECK(!colour.get_value<std::string>().empty());
        }
    }
    ECF_REQUIRE(groups.size() == 3);
    ECF_CHECK(groups[0] == "active");
    ECF_CHECK(groups[1] == "inactive");
    ECF_CHECK(groups[2] == "disabled");
}

///
/// @brief Verifies that a JSON file of highlighting rules gives the two patterns of a known group, and an empty node
///        for a group without rules.
///
ECF_TEST_CASE(read_json_parses_highlighter_json_with_find_and_iterate_rules) {
    ecf::PTree t;
    ECF_REQUIRE_NO_THROW(read_json(test_data_file("highlighter.json"), t));

    // Highlighter.cpp pattern: pt.find(id) / pt.not_found()
    auto itTop = t.find("ecfscript");
    ECF_REQUIRE(itTop != t.end());

    std::vector<std::string> patterns;
    for (const auto& [rule_key, rule_node] : itTop->second) {
        auto itPat = rule_node.find("pattern");
        if (itPat != rule_node.end()) {
            patterns.push_back(itPat->second.get_value<std::string>());
        }
    }
    ECF_CHECK(patterns.size() == 2);

    // Unknown group exists but is empty
    auto itUnknown = t.find("unknown_group");
    ECF_REQUIRE(itUnknown != t.end());
    int count = 0;
    for ([[maybe_unused]] const auto& item : itUnknown->second) {
        ++count;
    }
    ECF_CHECK(count == 0);
}

///
/// @brief Verifies that strings, an integer and an array are unchanged after being written to a JSON file and read
///        back.
///
ECF_TEST_CASE(write_json_produces_a_readable_file_with_read_json_round_trip) {
    using ecf::PTree;

    // Build a tree in memory
    PTree original;
    original.put("version", std::string("2.0"));
    original.put("server.host", std::string("oper.ecflow"));
    original.put("server.port", 3141);

    PTree favs;
    favs.push_back_array_element(PTree("host1:3141"));
    favs.push_back_array_element(PTree("host2:3141"));
    original.put_child("favourites", favs);

    // Write to a temp file
    auto tmp = fs::temp_directory_path() / "pprop_roundtrip_test.json";
    ECF_REQUIRE_NO_THROW(write_json(tmp.string(), original));
    ECF_CHECK(fs::exists(tmp));

    // Re-read
    PTree restored;
    ECF_REQUIRE_NO_THROW(read_json(tmp.string(), restored));

    ECF_CHECK(restored.get<std::string>("version") == "2.0");
    ECF_CHECK(restored.get<std::string>("server.host") == "oper.ecflow");
    ECF_CHECK(restored.get<int>("server.port") == 3141);

    auto opt = restored.get_child_optional("favourites");
    ECF_REQUIRE(opt.has_value());
    std::vector<std::string> hosts;
    for (const auto& [k, v] : *opt) {
        hosts.push_back(v.get_value<std::string>());
    }
    ECF_CHECK(hosts == std::vector<std::string>({"host1:3141", "host2:3141"}));

    fs::remove(tmp);
}

///
/// @brief Verifies that the JSON output for an object with two fields contains at least one newline.
///
ECF_TEST_CASE(write_json_produces_pretty_printed_output) {
    ecf::PTree t;
    t.put("a", std::string("1"));
    t.put("b", std::string("2"));

    auto tmp = fs::temp_directory_path() / "pprop_pretty_test.json";
    write_json(tmp.string(), t);

    std::ifstream fs_in(tmp);
    ECF_REQUIRE(fs_in.is_open());
    std::string content((std::istreambuf_iterator<char>(fs_in)), std::istreambuf_iterator<char>());

    // Should contain newlines (pretty-printed, not compact)
    ECF_CHECK(content.find('\n') != std::string::npos);

    fs::remove(tmp);
}

///
/// @brief Verifies that reading, writing and rereading a JSON settings file preserves the order of its top-level keys
///        and the elements of its favourites array.
///
ECF_TEST_CASE(full_settings_json_round_trip_preserves_array_order) {
    ecf::PTree t;
    read_json(test_data_file("settings.json"), t);

    auto tmp = fs::temp_directory_path() / "pprop_settings_roundtrip.json";
    write_json(tmp.string(), t);

    ecf::PTree t2;
    read_json(tmp.string(), t2);

    // Array insertion order must be preserved
    auto opt1 = t.get_child_optional("favourites");
    auto opt2 = t2.get_child_optional("favourites");
    ECF_REQUIRE(opt1.has_value());
    ECF_REQUIRE(opt2.has_value());

    std::vector<std::string> h1, h2;
    for (const auto& [k, v] : *opt1) {
        h1.push_back(v.get_value<std::string>());
    }
    for (const auto& [k, v] : *opt2) {
        h2.push_back(v.get_value<std::string>());
    }
    ECF_CHECK(h1 == h2);

    // Object key order must be preserved
    std::vector<std::string> k1, k2;
    for (const auto& [k, v] : t) {
        k1.push_back(k);
    }
    for (const auto& [k, v] : t2) {
        k2.push_back(k);
    }
    ECF_CHECK(k1 == k2);

    fs::remove(tmp);
}

///
/// @brief Verifies that reading a JSON file that does not exist throws PTreeParseError.
///
ECF_TEST_CASE(read_json_throws_JsonParseError_for_nonexistent_file) {
    ecf::PTree t;
    ECF_CHECK_THROW(read_json("/no/such/file.json", t), ecf::PTreeParseError);
}

///
/// @brief Verifies that reading a file with malformed JSON throws PTreeParseError.
///
ECF_TEST_CASE(read_json_throws_JsonParseError_for_malformed_json) {
    auto tmp = fs::temp_directory_path() / "pprop_bad.json";
    {
        std::ofstream out(tmp);
        out << "{ this is not : valid json ,,, }";
    }
    ecf::PTree t;
    ECF_CHECK_THROW(read_json(tmp.string(), t), ecf::PTreeParseError);
    fs::remove(tmp);
}

///
/// @brief Verifies that the error for an unreadable JSON file can be caught as std::runtime_error.
///
ECF_TEST_CASE(JsonParseError_is_a_std_runtime_error) {
    ecf::PTree t;
    bool caught = false;
    try {
        read_json("/no/such/file.json", t);
    }
    catch (const std::runtime_error&) {
        caught = true;
    }
    ECF_CHECK(caught);
}

///
/// @brief Verifies that writing a JSON file to a directory that does not exist throws PTreeParseError.
///
ECF_TEST_CASE(write_json_throws_JsonParseError_for_unwritable_path) {
    ecf::PTree t;
    t.put("x", std::string("1"));
    ECF_CHECK_THROW(write_json("/no/such/directory/file.json", t), ecf::PTreeParseError);
}

///
/// @brief Verifies that storing a string at a key of an array throws PTreeInvalidStateError.
///
ECF_TEST_CASE(get_or_create_child_on_array_via_put_string_throws) {
    ecf::PTree arr;
    arr.push_back_array_element(ecf::PTree(std::string("alpha")));
    arr.push_back_array_element(ecf::PTree(std::string("beta")));

    ECF_CHECK_THROW(arr.put("key", std::string("x")), ecf::PTreeInvalidStateError);
}

///
/// @brief Verifies that storing an integer at a key of an array throws PTreeInvalidStateError.
///
ECF_TEST_CASE(get_or_create_child_on_array_via_put_int_throws) {
    ecf::PTree arr;
    arr.push_back_array_element(ecf::PTree(std::string("alpha")));

    ECF_CHECK_THROW(arr.put("count", 42), ecf::PTreeInvalidStateError);
}

///
/// @brief Verifies that storing a subtree at a key of an array throws PTreeInvalidStateError.
///
ECF_TEST_CASE(get_or_create_child_on_array_via_put_child_throws) {
    ecf::PTree arr;
    arr.push_back_array_element(ecf::PTree(std::string("alpha")));

    ecf::PTree child;
    child.put("x", std::string("1"));
    ECF_CHECK_THROW(arr.put_child("sub", std::move(child)), ecf::PTreeInvalidStateError);
}

///
/// @brief Verifies that the error for storing a value at a key of an array names the key.
///
ECF_TEST_CASE(get_or_create_child_error_message_contains_key_name) {
    ecf::PTree arr;
    arr.push_back_array_element(ecf::PTree(std::string("v")));

    try {
        arr.put("offending_key", std::string("x"));
        ECF_FAIL("expected PTreeInvalidStateError");
    }
    catch (const ecf::PTreeInvalidStateError& e) {
        ECF_CHECK(std::string(e.what()).find("offending_key") != std::string::npos);
    }
}

///
/// @brief Verifies that a refused attempt to store a value at a key of an array leaves the array and its elements
///        unchanged.
///
ECF_TEST_CASE(get_or_create_child_array_is_not_corrupted_after_throw) {
    ecf::PTree arr;
    arr.push_back_array_element(ecf::PTree(std::string("first")));
    arr.push_back_array_element(ecf::PTree(std::string("second")));

    try {
        arr.put("key", std::string("x"));
    }
    catch (const ecf::PTreeInvalidStateError&) { /* expected */
    }

    // Must still be an array
    ECF_REQUIRE(arr.is_array());

    // Must still have exactly 2 anonymous elements with the original values
    std::vector<std::string> elems;
    for (const auto& [k, v] : arr) {
        ECF_CHECK(k.empty()); // array elements have empty names
        elems.push_back(v.get_value<std::string>());
    }
    ECF_REQUIRE_EQUAL(elems.size(), 2u);
    ECF_CHECK_EQUAL(elems[0], "first");
    ECF_CHECK_EQUAL(elems[1], "second");
}

///
/// @brief Verifies that storing an integer or string through a dotted path into an array throws PTreeInvalidStateError
///        and leaves an array of two elements.
///
ECF_TEST_CASE(get_or_create_child_intermediate_array_in_dotted_path_throws) {
    // Build: root → tabs (array of two strings)
    ecf::PTree tabs;
    tabs.push_back_array_element(ecf::PTree(std::string("tab1")));
    tabs.push_back_array_element(ecf::PTree(std::string("tab2")));
    ecf::PTree root;
    root.put_child("tabs", std::move(tabs));

    // Navigating INTO the array via a dotted path must throw
    ECF_CHECK_THROW(root.put("tabs.count", 2), ecf::PTreeInvalidStateError);
    ECF_CHECK_THROW(root.put("tabs.name", std::string("list")), ecf::PTreeInvalidStateError);

    // The tabs array must remain intact
    auto t = root.get_child_optional("tabs");
    ECF_REQUIRE(t.has_value());
    ECF_REQUIRE(t->is_array());
    int count = 0;
    for ([[maybe_unused]] const auto& child : *t) {
        ++count;
    }
    ECF_CHECK_EQUAL(count, 2);
}

///
/// @brief Verifies that an array stored under a key can be replaced by an object.
///
ECF_TEST_CASE(put_child_replacing_an_array_node_does_not_throw) {
    ecf::PTree old_arr;
    old_arr.push_back_array_element(ecf::PTree(std::string("old")));
    ecf::PTree root;
    root.put_child("list", std::move(old_arr));
    ECF_REQUIRE(root.get_child_optional("list")->is_array());

    // Replace the array with a plain object subtree
    ecf::PTree replacement;
    replacement.put("name", std::string("replaced"));
    ECF_REQUIRE_NO_THROW(root.put_child("list", std::move(replacement)));

    ECF_CHECK_EQUAL(root.get<std::string>("list.name", ""), "replaced");
    ECF_CHECK(!root.get_child_optional("list")->is_array());
}

///
/// @brief Verifies that the error for storing a value at a key of an array can be caught as std::runtime_error.
///
ECF_TEST_CASE(PTreeInvalidStateError_from_array_guard_is_catchable_as_std_runtime_error) {
    ecf::PTree arr;
    arr.push_back_array_element(ecf::PTree(std::string("v")));

    bool caught = false;
    try {
        arr.put("key", std::string("x"));
    }
    catch (const std::runtime_error&) {
        caught = true;
    }
    ECF_CHECK(caught);
}

///
/// @brief Verifies that the texts true and 1 are read as the boolean true.
///
ECF_TEST_CASE(get_value_bool_recognises_true_and_1_as_true) {
    ECF_CHECK(ecf::PTree(std::string("true")).get_value<bool>() == true);
    ECF_CHECK(ecf::PTree(std::string("1")).get_value<bool>() == true);
}

///
/// @brief Verifies that the texts false and 0 are read as the boolean false.
///
ECF_TEST_CASE(get_value_bool_recognises_false_and_0_as_false) {
    ECF_CHECK(ecf::PTree(std::string("false")).get_value<bool>() == false);
    ECF_CHECK(ecf::PTree(std::string("0")).get_value<bool>() == false);
}

///
/// @brief Verifies that reading the strings "yes", "no", "True" or an empty string as a boolean throws PTreeValueError.
///
ECF_TEST_CASE(get_value_bool_throws_PTreeValueError_for_unrecognised_string) {
    ECF_CHECK_THROW(ecf::PTree(std::string("yes")).get_value<bool>(), ecf::PTreeValueError);
    ECF_CHECK_THROW(ecf::PTree(std::string("no")).get_value<bool>(), ecf::PTreeValueError);
    ECF_CHECK_THROW(ecf::PTree(std::string("True")).get_value<bool>(), ecf::PTreeValueError);
    ECF_CHECK_THROW(ecf::PTree(std::string("")).get_value<bool>(), ecf::PTreeValueError);
}

///
/// @brief Verifies that a leaf created from an integer cannot be read as a boolean, even if it is 0 or 1.
///
ECF_TEST_CASE(get_value_bool_throws_PTreeValueError_for_int_node) {
    ECF_CHECK_THROW(ecf::PTree(1).get_value<bool>(), ecf::PTreeValueError);
    ECF_CHECK_THROW(ecf::PTree(0).get_value<bool>(), ecf::PTreeValueError);
}

///
/// @brief Verifies that reading a default property tree as a boolean throws PTreeValueError.
///
ECF_TEST_CASE(get_value_bool_throws_PTreeValueError_for_null_node) {
    ECF_CHECK_THROW(ecf::PTree{}.get_value<bool>(), ecf::PTreeValueError);
}

///
/// @brief Verifies that reading a JSON file with integers beyond the signed 64-bit range does not throw and keeps their
///        keys, without checking the values.
///
ECF_TEST_CASE(read_json_number_large_unsigned_branch_is_exercised_without_crash) {
    auto tmp = fs::temp_directory_path() / "ptree_n6_unsigned.json";
    {
        std::ofstream out(tmp);
        // UINT64_MAX = 18446744073709551615  (> INT64_MAX, triggers number_unsigned)
        // INT64_MAX+1 = 9223372036854775808  (also triggers number_unsigned)
        out << R"({ "uint64max": 18446744073709551615, "int64_plus1": 9223372036854775808 })";
    }

    ecf::PTree t;
    ECF_REQUIRE_NO_THROW(read_json(tmp.string(), t));

    // Both keys must be present
    // These values are valid JSON numbers, but too big for int64_t, so will return invalid/different values
    ECF_CHECK(t.contains("uint64max"));
    ECF_CHECK(t.contains("int64_plus1"));

    fs::remove(tmp);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
