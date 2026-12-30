// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

void populate(Defs& defs) {

    // Create a Suite Definition corresponding to
    //
    // suite s
    //   family f
    //     task t1
    //       trigger 0 != 0
    //       complete 0 == 0
    //     task t2
    //       trigger 1 == 1
    //       alias a
    //   endfamily
    // endsuite

    auto s  = defs.add_suite("s");
    auto f  = s->add_family("f");
    auto t1 = f->add_task("t1");
    t1->add_trigger("/s/f/t2 == complete");
    t1->add_complete("0 == 0");
    auto t2 = f->add_task("t2");
    t2->add_trigger("1 == 1");
    auto a = t2->add_alias("a");
}

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_NodeAlgorithms)

///
/// @brief Verifies that get_all_nodes finds the suite, family, tasks and alias of a definition, given as constant or
///        not.
///
ECF_TEST_CASE(can_get_all_nodes_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_nodes(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{5});
    }

    {
        const Defs& cdefs = defs;
        auto found        = ecf::get_all_nodes(cdefs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{5});
    }
}

///
/// @brief Verifies that get_all_nodes called on a node counts the node itself and all its descendants, aliases
///        included.
///
ECF_TEST_CASE(can_get_all_nodes_from_a_node) {
    Defs defs;
    populate(defs);

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{5});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{4});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_families finds the single family of a definition, given as constant or not.
///
ECF_TEST_CASE(can_get_all_families_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_families(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        const Defs& cdefs = defs;
        auto found        = ecf::get_all_families(cdefs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_families finds the family from its suite and from the family itself, and none from a
///        task or an alias.
///
ECF_TEST_CASE(can_get_all_families_from_a_node) {
    Defs defs;
    populate(defs);

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_families(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_families(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_families(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_families(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_families(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }
}

///
/// @brief Verifies that get_all_tasks finds the two tasks of a definition, given as constant or not, without counting
///        the alias.
///
ECF_TEST_CASE(can_get_all_tasks_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_tasks(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        const Defs& cdefs = defs;
        auto found        = ecf::get_all_tasks(cdefs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }
}

///
/// @brief Verifies that get_all_tasks finds the tasks at or below a suite, family or task, and none from an alias.
///
ECF_TEST_CASE(can_get_all_tasks_from_a_node) {
    Defs defs;
    populate(defs);

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_tasks(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node         = defs.findAbsNode("/s");
        const Node& cnode = *node;

        auto found = ecf::get_all_tasks(cnode);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_tasks(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_tasks(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_tasks(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_tasks(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }
}

///
/// @brief Verifies that get_all_aliases finds the single alias of a definition.
///
ECF_TEST_CASE(can_get_all_aliases_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_aliases(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_aliases finds the alias from itself and from each of its ancestors, and none from a
///        task without aliases.
///
ECF_TEST_CASE(can_get_all_aliases_from_a_node) {
    Defs defs;
    populate(defs);

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_aliases(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node         = defs.findAbsNode("/s");
        const Node& cnode = *node;

        auto found = ecf::get_all_aliases(cnode);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_aliases(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_aliases(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_aliases(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_aliases(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_ast_nodes finds the single node referenced by the trigger and complete expressions of a
///        definition, given as constant or not.
///
ECF_TEST_CASE(can_get_all_nodes_referenced_in_ast_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_ast_nodes(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        const Defs& cdefs = defs;
        auto found        = ecf::get_all_ast_nodes(cdefs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_ast_nodes finds the node referenced by the expressions at or below a node, and none
///        when these expressions reference no node.
///
ECF_TEST_CASE(can_get_all_nodes_referenced_in_ast_from_a_node) {
    Defs defs;
    populate(defs);

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_ast_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node         = defs.findAbsNode("/s");
        const Node& cnode = *node;

        auto found = ecf::get_all_ast_nodes(cnode);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_ast_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_ast_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_ast_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_ast_nodes(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{0});
    }
}

///
/// @brief Verifies that get_all_active_submittables finds both an active task and a submitted alias in a definition.
///
ECF_TEST_CASE(can_get_all_active_submittable_nodes_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        // Set task t1 to active
        auto t1 = defs.findAbsNode("/s/f/t1");
        t1->set_state(NState::ACTIVE);

        // Set alias a to submitted
        auto a = defs.findAbsNode("/s/f/t2/a");
        a->set_state(NState::SUBMITTED);
    }

    {
        auto found = ecf::get_all_active_submittables(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }
}

///
/// @brief Verifies that get_all_active_submittables finds the active task and the submitted alias at or below each
///        given node.
///
ECF_TEST_CASE(can_get_all_active_submittable_nodes_from_a_node) {
    Defs defs;
    populate(defs);

    {
        // Set task t1 to active
        auto t1 = defs.findAbsNode("/s/f/t1");
        t1->set_state(NState::ACTIVE);

        // Set alias a to submitted
        auto a = defs.findAbsNode("/s/f/t2/a");
        a->set_state(NState::SUBMITTED);
    }

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_active_submittables(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_active_submittables(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_active_submittables(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_active_submittables(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_active_submittables(*node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_nodes_ptr finds the suite, family, tasks and alias of a definition.
///
ECF_TEST_CASE(can_get_all_nodes_ptr_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_nodes_ptr(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{5});
    }
}

///
/// @brief Verifies that get_all_nodes_ptr called on a node counts the node itself and all its descendants, aliases
///        included.
///
ECF_TEST_CASE(can_get_all_nodes_ptr_from_a_node) {
    Defs defs;
    populate(defs);

    {
        auto node = defs.findAbsNode("/s");

        auto found = ecf::get_all_nodes_ptr(node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{5});
    }

    {
        auto node = defs.findAbsNode("/s/f");

        auto found = ecf::get_all_nodes_ptr(node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{4});
    }

    {
        auto node = defs.findAbsNode("/s/f/t1");

        auto found = ecf::get_all_nodes_ptr(node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2");

        auto found = ecf::get_all_nodes_ptr(node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }

    {
        auto node = defs.findAbsNode("/s/f/t2/a");

        auto found = ecf::get_all_nodes_ptr(node);
        ECF_CHECK_EQUAL(found.size(), std::size_t{1});
    }
}

///
/// @brief Verifies that get_all_tasks_ptr finds the two tasks of a definition, without counting the alias.
///
ECF_TEST_CASE(can_get_all_tasks_ptr_from_a_defs) {
    Defs defs;
    populate(defs);

    {
        auto found = ecf::get_all_tasks_ptr(defs);
        ECF_CHECK_EQUAL(found.size(), std::size_t{2});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
