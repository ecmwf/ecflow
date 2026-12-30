// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Persona)

namespace {

struct PersonaDefs
{
    Defs defs;
    suite_ptr s;
    family_ptr f;
    task_ptr t;

    PersonaDefs() {
        s = defs.add_suite("s");
        f = s->add_family("f");
        t = f->add_task("t");
    }
};

} // namespace

///
/// @brief Verifies that a persona can be added to, changed on and deleted from a suite, a family and a task.
///
ECF_TEST_CASE(test_persona_add_change_delete) {
    PersonaDefs d;
    for (Node* node : {static_cast<Node*>(d.s.get()), static_cast<Node*>(d.f.get()), static_cast<Node*>(d.t.get())}) {
        ECF_CHECK(node->get_persona() == nullptr);

        node->addPersona(PersonaAttr::create("alice"));
        ECF_REQUIRE(node->get_persona() != nullptr);
        ECF_CHECK_EQUAL(node->get_persona()->user(), "alice");

        node->changePersona(PersonaAttr::create("bob"));
        ECF_REQUIRE(node->get_persona() != nullptr);
        ECF_CHECK_EQUAL(node->get_persona()->user(), "bob");

        node->deletePersona();
        ECF_CHECK(node->get_persona() == nullptr);
    }
}

///
/// @brief Verifies that adding a second persona to a family throws and keeps the first.
///
ECF_TEST_CASE(test_persona_add_twice_is_rejected) {
    PersonaDefs d;
    d.f->addPersona(PersonaAttr::create("alice"));
    ECF_CHECK_THROW(d.f->addPersona(PersonaAttr::create("bob")), std::runtime_error);
    ECF_CHECK_EQUAL(d.f->get_persona()->user(), "alice");
}

///
/// @brief Verifies that changing or deleting the persona of a task without one throws and adds none.
///
ECF_TEST_CASE(test_persona_change_and_delete_without_persona) {
    PersonaDefs d;
    ECF_CHECK_THROW(d.t->changePersona(PersonaAttr::create("bob")), std::runtime_error);
    ECF_CHECK(d.t->get_persona() == nullptr);
    ECF_CHECK_THROW(d.t->deletePersona(), std::runtime_error);
}

///
/// @brief Verifies that an empty persona is refused, both when added to a task and when replacing an existing persona,
///        which is kept.
///
ECF_TEST_CASE(test_empty_persona_is_rejected) {
    PersonaDefs d;
    ECF_CHECK_THROW(d.t->addPersona(PersonaAttr{}), std::runtime_error);
    ECF_CHECK(d.t->get_persona() == nullptr);

    d.t->addPersona(PersonaAttr::create("alice"));
    ECF_CHECK_THROW(d.t->changePersona(PersonaAttr{}), std::runtime_error);
    ECF_CHECK_EQUAL(d.t->get_persona()->user(), "alice");
}

///
/// @brief Verifies that a persona cannot be added to an alias.
///
ECF_TEST_CASE(test_persona_on_alias_is_rejected) {
    PersonaDefs d;
    alias_ptr alias = d.t->add_alias_only();
    ECF_CHECK_THROW(alias->addPersona(PersonaAttr::create("alice")), std::runtime_error);
    ECF_CHECK(alias->get_persona() == nullptr);
}

///
/// @brief Verifies that adding, changing and deleting a persona each increase the state change number of the task.
///
ECF_TEST_CASE(test_persona_state_change_is_recorded) {
    // State change numbers are only incremented in the server
    struct ServerScope
    {
        ServerScope() { Ecf::set_server(true); }
        ~ServerScope() { Ecf::set_server(false); }
    } server_scope;

    PersonaDefs d;
    auto before = d.t->state_change_no();
    d.t->addPersona(PersonaAttr::create("alice"));
    auto after_add = d.t->state_change_no();
    ECF_CHECK_GT(after_add, before);
    d.t->changePersona(PersonaAttr::create("bob"));
    auto after_change = d.t->state_change_no();
    ECF_CHECK_GT(after_change, after_add);
    d.t->deletePersona();
    ECF_CHECK_GT(d.t->state_change_no(), after_change);
}

///
/// @brief Verifies that copying and assigning definitions preserve the personas, and that a different, missing or extra
///        persona makes definitions unequal.
///
ECF_TEST_CASE(test_persona_copy_assignment_and_equality) {
    PersonaDefs d;
    d.s->addPersona(PersonaAttr::create("alice"));
    d.t->addPersona(PersonaAttr::create("bob"));

    Defs copy(d.defs);
    ECF_CHECKM(copy == d.defs, "Copy constructor must preserve the Personas");
    ECF_REQUIRE(copy.findAbsNode("/s/f/t"));
    ECF_CHECK_EQUAL(copy.findAbsNode("/s/f/t")->get_persona()->user(), "bob");

    Defs assigned;
    assigned = d.defs;
    ECF_CHECKM(assigned == d.defs, "Assignment must preserve the Personas");

    // Equality detects a different, a missing and an extra Persona
    copy.findAbsNode("/s/f/t")->changePersona(PersonaAttr::create("charlie"));
    ECF_CHECKM(!(copy == d.defs), "A different Persona must make the definitions differ");
    copy.findAbsNode("/s/f/t")->deletePersona();
    ECF_CHECKM(!(copy == d.defs), "A missing Persona must make the definitions differ");
    assigned.findAbsNode("/s/f")->addPersona(PersonaAttr::create("charlie"));
    ECF_CHECKM(!(assigned == d.defs), "An extra Persona must make the definitions differ");
}

///
/// @brief Verifies that assigning one task to another copies its persona, or removes that of the target when the source
///        has none.
///
ECF_TEST_CASE(test_persona_node_assignment) {
    Task with("with");
    with.addPersona(PersonaAttr::create("alice"));
    Task without("without");

    // without <- with: the Persona is copied
    Task target("target");
    target = with;
    ECF_REQUIRE(target.get_persona() != nullptr);
    ECF_CHECK_EQUAL(target.get_persona()->user(), "alice");

    // with <- without: the Persona is removed
    target = without;
    ECF_CHECK(target.get_persona() == nullptr);
}

///
/// @brief Verifies that a persona is written exactly once, after the default status, in every print style.
///
ECF_TEST_CASE(test_persona_written_in_every_style) {
    PersonaDefs d;
    d.f->addDefStatus(DState::COMPLETE);
    d.f->addPersona(PersonaAttr::create("charlie"));

    for (auto style : {PrintStyle::DEFS, PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
        std::string text = ecf::as_string(d.defs, style);
        auto persona_pos = text.find("persona charlie");
        ECF_CHECKM(persona_pos != std::string::npos,
                   {"Persona missing in style ", PrintStyle::to_string(style), ":\n", text});
        auto defstatus_pos = text.find("defstatus complete");
        ECF_CHECKM(defstatus_pos != std::string::npos && defstatus_pos < persona_pos,
                   {"Persona expected right after defstatus in style ", PrintStyle::to_string(style)});
        ECF_CHECK_EQUAL(text.find("persona", persona_pos + 1), std::string::npos);
    }
}

///
/// @brief Verifies that no persona is written in any print style when no node has one, and that the text of the
///        definition is as expected.
///
ECF_TEST_CASE(test_no_persona_written_without_persona) {
    PersonaDefs d;
    ECF_CHECK_EQUAL(ecf::as_string(d.defs, PrintStyle::DEFS),
                    "#" + ecf::Version::full() +
                        "\nsuite s\n  family f\n    task t\n  endfamily\nendsuite\n# enddef\n");

    for (auto style : {PrintStyle::DEFS, PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
        std::string text = ecf::as_string(d.defs, style);
        ECF_CHECKM(text.find("persona") == std::string::npos,
                   {"No Persona expected in style ", PrintStyle::to_string(style), ":\n", text});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
