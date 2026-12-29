// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <set>
#include <string>

#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Visibility.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::Permissions;
using ecf::Visibility;

namespace {

///
/// @brief Builds definitions from the given text, with the given server attribute (command-line form), if any.
///
defs_ptr make(const std::string& server, const std::string& text) {
    auto defs = Defs::create();
    std::string error;
    std::string warning;
    ECF_REQUIRE_MESSAGE(defs->restore_from_string(text, error, warning), error);
    if (!server.empty()) {
        defs->server_state().set_permissions(Permissions::parse_cli(server));
    }
    return defs;
}

std::string attribute(const std::string& cli) {
    return "permissions " + Permissions::parse_cli(cli).to_json() + "\n";
}

///
/// @brief Returns the paths of the nodes a user can read, according to the visibility.
///
std::set<std::string> readable(const Defs& defs, const Visibility& visibility) {
    std::set<std::string> result;
    for (const auto* node : ecf::get_all_nodes(defs)) {
        if (visibility.readable(*node)) {
            result.insert(node->absNodePath());
        }
    }
    return result;
}

///
/// @brief The definitions of the tests: suite open without attribute, suite own readable by alice only, and suite m
///        whose family hidden is readable by alice only.
///
defs_ptr reference() {
    return make("admin:rwxlop,alice:r,bob:r,carol:r",
                "suite open\n  task t\nendsuite\n"
                "suite own\n" +
                    attribute("admin:rwxlop,alice:r") +
                    "  task t\nendsuite\n"
                    "suite m\n  family seen\n    task t\n  endfamily\n  family hidden\n" +
                    attribute("admin:rwxlop,alice:r") + "    task t\n  endfamily\nendsuite\n");
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Visibility)

///
/// @brief Verifies that a node is readable when the user holds r there, and that its subtree is not otherwise.
///
ECF_TEST_CASE(test_readable_nodes) {
    const auto defs = reference();

    const Visibility alice(*defs, "alice");
    ECF_CHECK(alice.applies());
    ECF_CHECK_EQUAL(readable(*defs, alice).size(), ecf::get_all_nodes(*defs).size());

    const Visibility bob(*defs, "bob");
    const std::set<std::string> expected{"/open", "/open/t", "/m", "/m/seen", "/m/seen/t"};
    const auto actual = readable(*defs, bob);
    ECF_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
    ECF_CHECK(!bob.readable(*defs->findAbsNode("/m/hidden/t")));
}

///
/// @brief Verifies that users with the same readable nodes share a key, and users with different ones do not.
///
ECF_TEST_CASE(test_key_identifies_the_readable_nodes) {
    const auto defs = reference();
    const Visibility alice(*defs, "alice");
    const Visibility bob(*defs, "bob");
    const Visibility carol(*defs, "carol");

    ECF_CHECK_EQUAL(bob.key(), carol.key());
    ECF_CHECK_NE(alice.key(), bob.key());
}

///
/// @brief Verifies that a user not admitted by the server attribute reads nothing.
///
ECF_TEST_CASE(test_user_not_admitted_reads_nothing) {
    const auto defs = reference();
    const Visibility stranger(*defs, "stranger");
    ECF_CHECK(readable(*defs, stranger).empty());
}

///
/// @brief Verifies that, without a server attribute, every node is readable and every user shares one key.
///
ECF_TEST_CASE(test_without_server_attribute_everything_is_readable) {
    const auto defs = make("", "suite s\n" + attribute("admin:rwxlop") + "  task t\nendsuite\n");
    const Visibility anyone(*defs, "anyone");
    ECF_CHECK(!anyone.applies());
    ECF_CHECK_EQUAL(readable(*defs, anyone).size(), ecf::get_all_nodes(*defs).size());
    ECF_CHECK_EQUAL(anyone.key(), Visibility(*defs, "someone").key());
}

///
/// @brief Verifies that a sticky entry keeps a subtree readable below an attribute that omits the user.
///
ECF_TEST_CASE(test_sticky_entry_keeps_subtree_readable) {
    const auto defs = make("admin:rwxlop,bob:r",
                           "suite s\n" + attribute("admin:rwxlop,bob:rs") + "  family f\n" + attribute("admin:rwxlop") +
                               "    task t\n  endfamily\nendsuite\n");
    const Visibility bob(*defs, "bob");
    ECF_CHECK(bob.readable(*defs->findAbsNode("/s/f/t")));
}

///
/// @brief Verifies that the projection of children leaves out the hidden ones, copies the readable ones with hidden
///        nodes below them without those nodes, and changes no node of the definitions.
///
ECF_TEST_CASE(test_projection_of_children) {
    const auto defs =
        make("admin:rwxlop,bob:r",
             "suite s\n  family open\n    task t\n  endfamily\n  family mixed\n    task seen\n"
             "    family covert\n" +
                 attribute("admin:rwxlop") + "      task t\n    endfamily\n  endfamily\n  family covert\n" +
                 attribute("admin:rwxlop") + "  endfamily\nendsuite\n");
    const Visibility bob(*defs, "bob");
    const auto& children = defs->findSuite("s")->children();

    const auto projected = bob.project(children);
    ECF_REQUIRE_EQUAL(projected.size(), 2U);
    ECF_CHECK(projected[0] == children[0]); // nothing hidden below: the node itself
    ECF_CHECK(projected[1] != children[1]); // hidden nodes below: a copy
    ECF_CHECK_EQUAL(projected[1]->name(), "mixed");
    std::set<std::string> copied;
    for (const auto* n : ecf::get_all_nodes(*projected[1])) {
        copied.insert(n->name());
    }
    ECF_CHECK(copied.count("seen") == 1 && copied.count("covert") == 0);
    ECF_CHECK(defs->findAbsNode("/s/mixed/covert/t")); // the definitions keep their nodes
    ECF_CHECK_EQUAL(bob.names(children).size(), 2U);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
