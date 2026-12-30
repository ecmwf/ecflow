// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Persona.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_PersonaResolution)

namespace {

struct Tree
{
    Defs defs;
    suite_ptr s;
    family_ptr f;
    task_ptr t;
    alias_ptr a;

    Tree() {
        s = defs.add_suite("s");
        f = s->add_family("f");
        t = f->add_task("t");
        a = t->add_alias_only();
    }
};

void check_resolved(const Node& node, const std::string& expected_user, const Node& expected_origin) {
    auto resolved = persona::resolve(node);
    ECF_REQUIREM(resolved.has_value(), {"Expected an effective Persona for ", node.absNodePath()});
    if (!resolved) {
        return;
    }
    ECF_CHECK_EQUAL(resolved->persona.user(), expected_user);
    ECF_CHECK(resolved->origin == &expected_origin);
    ECF_CHECK_EQUAL(resolved->origin_path(), expected_origin.absNodePath());
}

} // namespace

///
/// @brief Verifies that no persona is resolved for a suite, family, task or alias when none is defined.
///
ECF_TEST_CASE(test_resolve_without_any_persona) {
    Tree tree;
    for (const Node* node : {static_cast<const Node*>(tree.s.get()),
                             static_cast<const Node*>(tree.f.get()),
                             static_cast<const Node*>(tree.t.get()),
                             static_cast<const Node*>(tree.a.get())}) {
        ECF_CHECKM(!persona::resolve(*node).has_value(), {"No Persona expected for ", node->absNodePath()});
    }
}

///
/// @brief Verifies that a node resolves to its own persona or to that of its closest ancestor, and inherits again once
///        its own is deleted.
///
ECF_TEST_CASE(test_resolve_own_and_inherited_persona) {
    Tree tree;
    tree.s->addPersona(PersonaAttr::create("alice"));
    check_resolved(*tree.s, "alice", *tree.s);
    check_resolved(*tree.f, "alice", *tree.s);
    check_resolved(*tree.t, "alice", *tree.s);

    // The closest Persona wins
    tree.f->addPersona(PersonaAttr::create("charlie"));
    check_resolved(*tree.s, "alice", *tree.s);
    check_resolved(*tree.f, "charlie", *tree.f);
    check_resolved(*tree.t, "charlie", *tree.f);

    tree.t->addPersona(PersonaAttr::create("bob"));
    check_resolved(*tree.t, "bob", *tree.t);

    // Removing a Persona makes the node inherit again
    tree.t->deletePersona();
    check_resolved(*tree.t, "charlie", *tree.f);
    tree.f->deletePersona();
    check_resolved(*tree.t, "alice", *tree.s);
}

///
/// @brief Verifies that the persona of a family does not apply to a sibling family or to the task below it.
///
ECF_TEST_CASE(test_resolve_on_a_sibling_branch) {
    // A Persona applies to its own subtree only
    Tree tree;
    family_ptr g = tree.s->add_family("g");
    task_ptr u   = g->add_task("u");
    tree.f->addPersona(PersonaAttr::create("charlie"));
    ECF_CHECK(!persona::resolve(*u).has_value());
    ECF_CHECK(!persona::resolve(*g).has_value());
}

///
/// @brief Verifies that an alias resolves to the persona of its task, or otherwise to that inherited from the family.
///
ECF_TEST_CASE(test_resolve_alias_through_its_task) {
    Tree tree;
    tree.f->addPersona(PersonaAttr::create("charlie"));
    check_resolved(*tree.a, "charlie", *tree.f);

    tree.t->addPersona(PersonaAttr::create("bob"));
    check_resolved(*tree.a, "bob", *tree.t);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
