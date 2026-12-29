// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "PersistHelper.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_PersonaPersistence)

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

ECF_TEST_CASE(test_persona_survives_the_cereal_checkpoint) {
    Defs defs = make_defs(true);
    PersistHelper helper;
    ECF_CHECK_MESSAGE(helper.test_cereal_checkpt_and_reload(defs), helper.errorMsg());
}

ECF_TEST_CASE(test_persona_survives_the_cereal_transfer) {
    Defs defs = make_defs(true);
    std::string json;
    ecf::save_as_string(json, defs);

    Defs restored;
    ecf::restore_from_string(json, restored);
    ECF_CHECK_MESSAGE(restored == defs, "The Personas must survive the cereal serialisation:\n" << json);
    ECF_REQUIRE(restored.findAbsNode("/s/f/t1"));
    ECF_REQUIRE(restored.findAbsNode("/s/f/t1")->get_persona());
    ECF_CHECK_EQUAL(restored.findAbsNode("/s/f/t1")->get_persona()->user(), "bob");
}

ECF_TEST_CASE(test_no_persona_in_the_cereal_output_without_persona) {
    // A node without a Persona is serialised as before: the member is saved only when present
    std::string json;
    ecf::save_as_string(json, make_defs(false));
    ECF_CHECK_MESSAGE(json.find("persona") == std::string::npos, "No Persona expected in:\n" << json);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
