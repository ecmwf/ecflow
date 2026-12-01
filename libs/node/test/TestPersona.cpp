// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>

#include <boost/test/unit_test.hpp>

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
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(U_Node)

BOOST_AUTO_TEST_SUITE(T_Persona)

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

BOOST_AUTO_TEST_CASE(test_persona_add_change_delete) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    for (Node* node : {static_cast<Node*>(d.s.get()), static_cast<Node*>(d.f.get()), static_cast<Node*>(d.t.get())}) {
        BOOST_CHECK(node->get_persona() == nullptr);

        node->addPersona(PersonaAttr::create("alice"));
        BOOST_REQUIRE(node->get_persona() != nullptr);
        BOOST_CHECK_EQUAL(node->get_persona()->user(), "alice");

        node->changePersona(PersonaAttr::create("bob"));
        BOOST_REQUIRE(node->get_persona() != nullptr);
        BOOST_CHECK_EQUAL(node->get_persona()->user(), "bob");

        node->deletePersona();
        BOOST_CHECK(node->get_persona() == nullptr);
    }
}

BOOST_AUTO_TEST_CASE(test_persona_add_twice_is_rejected) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    d.f->addPersona(PersonaAttr::create("alice"));
    BOOST_CHECK_THROW(d.f->addPersona(PersonaAttr::create("bob")), std::runtime_error);
    BOOST_CHECK_EQUAL(d.f->get_persona()->user(), "alice");
}

BOOST_AUTO_TEST_CASE(test_persona_change_and_delete_without_persona) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    BOOST_CHECK_THROW(d.t->changePersona(PersonaAttr::create("bob")), std::runtime_error);
    BOOST_CHECK(d.t->get_persona() == nullptr);
    BOOST_CHECK_THROW(d.t->deletePersona(), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(test_empty_persona_is_rejected) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    BOOST_CHECK_THROW(d.t->addPersona(PersonaAttr{}), std::runtime_error);
    BOOST_CHECK(d.t->get_persona() == nullptr);

    d.t->addPersona(PersonaAttr::create("alice"));
    BOOST_CHECK_THROW(d.t->changePersona(PersonaAttr{}), std::runtime_error);
    BOOST_CHECK_EQUAL(d.t->get_persona()->user(), "alice");
}

BOOST_AUTO_TEST_CASE(test_persona_on_alias_is_rejected) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    alias_ptr alias = d.t->add_alias_only();
    BOOST_CHECK_THROW(alias->addPersona(PersonaAttr::create("alice")), std::runtime_error);
    BOOST_CHECK(alias->get_persona() == nullptr);
}

BOOST_AUTO_TEST_CASE(test_persona_state_change_is_recorded) {
    ECF_NAME_THIS_TEST();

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
    BOOST_CHECK_GT(after_add, before);
    d.t->changePersona(PersonaAttr::create("bob"));
    auto after_change = d.t->state_change_no();
    BOOST_CHECK_GT(after_change, after_add);
    d.t->deletePersona();
    BOOST_CHECK_GT(d.t->state_change_no(), after_change);
}

BOOST_AUTO_TEST_CASE(test_persona_copy_assignment_and_equality) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    d.s->addPersona(PersonaAttr::create("alice"));
    d.t->addPersona(PersonaAttr::create("bob"));

    Defs copy(d.defs);
    BOOST_CHECK_MESSAGE(copy == d.defs, "Copy constructor must preserve the Personas");
    BOOST_REQUIRE(copy.findAbsNode("/s/f/t"));
    BOOST_CHECK_EQUAL(copy.findAbsNode("/s/f/t")->get_persona()->user(), "bob");

    Defs assigned;
    assigned = d.defs;
    BOOST_CHECK_MESSAGE(assigned == d.defs, "Assignment must preserve the Personas");

    // Equality detects a different, a missing and an extra Persona
    copy.findAbsNode("/s/f/t")->changePersona(PersonaAttr::create("charlie"));
    BOOST_CHECK_MESSAGE(!(copy == d.defs), "A different Persona must make the definitions differ");
    copy.findAbsNode("/s/f/t")->deletePersona();
    BOOST_CHECK_MESSAGE(!(copy == d.defs), "A missing Persona must make the definitions differ");
    assigned.findAbsNode("/s/f")->addPersona(PersonaAttr::create("charlie"));
    BOOST_CHECK_MESSAGE(!(assigned == d.defs), "An extra Persona must make the definitions differ");
}

BOOST_AUTO_TEST_CASE(test_persona_node_assignment) {
    ECF_NAME_THIS_TEST();

    Task with("with");
    with.addPersona(PersonaAttr::create("alice"));
    Task without("without");

    // without <- with: the Persona is copied
    Task target("target");
    target = with;
    BOOST_REQUIRE(target.get_persona() != nullptr);
    BOOST_CHECK_EQUAL(target.get_persona()->user(), "alice");

    // with <- without: the Persona is removed
    target = without;
    BOOST_CHECK(target.get_persona() == nullptr);
}

BOOST_AUTO_TEST_CASE(test_persona_written_in_every_style) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    d.f->addDefStatus(DState::COMPLETE);
    d.f->addPersona(PersonaAttr::create("charlie"));

    for (auto style : {PrintStyle::DEFS, PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
        std::string text = ecf::as_string(d.defs, style);
        auto persona_pos = text.find("persona charlie");
        BOOST_CHECK_MESSAGE(persona_pos != std::string::npos,
                            "Persona missing in style " << PrintStyle::to_string(style) << ":\n"
                                                        << text);
        auto defstatus_pos = text.find("defstatus complete");
        BOOST_CHECK_MESSAGE(defstatus_pos != std::string::npos && defstatus_pos < persona_pos,
                            "Persona expected right after defstatus in style " << PrintStyle::to_string(style));
        BOOST_CHECK_EQUAL(text.find("persona", persona_pos + 1), std::string::npos);
    }
}

BOOST_AUTO_TEST_CASE(test_no_persona_written_without_persona) {
    ECF_NAME_THIS_TEST();

    PersonaDefs d;
    BOOST_CHECK_EQUAL(ecf::as_string(d.defs, PrintStyle::DEFS),
                      "#" + ecf::Version::full() +
                          "\nsuite s\n  family f\n    task t\n  endfamily\nendsuite\n# enddef\n");

    for (auto style : {PrintStyle::DEFS, PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
        std::string text = ecf::as_string(d.defs, style);
        BOOST_CHECK_MESSAGE(text.find("persona") == std::string::npos,
                            "No Persona expected in style " << PrintStyle::to_string(style) << ":\n"
                                                            << text);
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
