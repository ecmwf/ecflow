// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include <boost/test/unit_test.hpp>

#include "PersistHelper.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(U_Parser)

BOOST_AUTO_TEST_SUITE(T_PersonaPersistence)

namespace {

Defs make_defs(bool with_personas) {
    Defs defs;
    suite_ptr s  = defs.add_suite("s");
    family_ptr f = s->add_family("f");
    task_ptr t1  = f->add_task("t1");
    f->add_task("t2");
    s->add_task("t3");
    if (with_personas) {
        s->addPersona(PersonaAttr::create("alice"));
        f->addPersona(PersonaAttr::create("charlie"));
        t1->addPersona(PersonaAttr::create("bob"));
    }
    return defs;
}

} // namespace

BOOST_AUTO_TEST_CASE(test_persona_survives_the_cereal_checkpoint) {
    ECF_NAME_THIS_TEST();

    Defs defs = make_defs(true);
    PersistHelper helper;
    BOOST_CHECK_MESSAGE(helper.test_cereal_checkpt_and_reload(defs), helper.errorMsg());
}

BOOST_AUTO_TEST_CASE(test_persona_survives_the_cereal_transfer) {
    ECF_NAME_THIS_TEST();

    Defs defs = make_defs(true);
    std::string json;
    ecf::save_as_string(json, defs);

    Defs restored;
    ecf::restore_from_string(json, restored);
    BOOST_CHECK_MESSAGE(restored == defs, "The Personas must survive the cereal serialisation:\n" << json);
    BOOST_REQUIRE(restored.findAbsNode("/s/f/t1"));
    BOOST_REQUIRE(restored.findAbsNode("/s/f/t1")->get_persona());
    BOOST_CHECK_EQUAL(restored.findAbsNode("/s/f/t1")->get_persona()->user(), "bob");
}

BOOST_AUTO_TEST_CASE(test_no_persona_in_the_cereal_output_without_persona) {
    ECF_NAME_THIS_TEST();

    // A node without a Persona is serialised as before: the member is saved only when present
    std::string json;
    ecf::save_as_string(json, make_defs(false));
    BOOST_CHECK_MESSAGE(json.find("persona") == std::string::npos, "No Persona expected in:\n" << json);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
