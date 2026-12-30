// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "PersistHelper.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

namespace {

///
/// @brief Returns the path of a Persona fixture.
///
/// @details The definitions that parse live among the good definitions, walked by the other parser tests and by the
///          Python traversal test; the others live apart, as each one is refused or migrated for its own reason.
///
/// @param[in] relative The path of the fixture, relative to the directory of the parser test data.
/// @return The path of the fixture.
///
std::string fixture(const std::string& relative) {
    return File::test_data("libs/node/test/parser/data/" + relative, "parser");
}

///
/// @brief Parses a definition file.
///
/// @param[in] path The file to parse.
/// @param[out] defs The definitions parsed.
/// @param[out] error The error reported by the parser, if any.
/// @return true if the file was parsed; false otherwise.
///
bool parse(const std::string& path, Defs& defs, std::string& error) {
    DefsStructureParser parser(&defs, path);
    std::string warning;
    return parser.doParse(error, warning);
}

} // namespace

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_PersonaParsing)

///
/// @brief Verifies that a persona is parsed on a suite, a family and a task, and that the nodes without one do not take
///        that of their parent.
///
ECF_TEST_CASE(test_persona_is_parsed_on_suites_families_and_tasks) {
    Defs defs;
    std::string error;
    ECF_REQUIREM(parse(fixture("good_defs/persona/persona.def"), defs, error), error);

    auto persona_of = [&defs](const std::string& path) -> std::string {
        node_ptr node = defs.findAbsNode(path);
        ECF_REQUIREM(node, {"Node ", path, " not found"});
        return node->get_persona() ? node->get_persona()->user() : std::string{"<none>"};
    };
    ECF_CHECK_EQUAL(persona_of("/s"), "alice");
    ECF_CHECK_EQUAL(persona_of("/s/f"), "charlie");
    ECF_CHECK_EQUAL(persona_of("/s/f/t1"), "bob");
    ECF_CHECK_EQUAL(persona_of("/s/f/t2"), "<none>");
    ECF_CHECK_EQUAL(persona_of("/s/t3"), "<none>");
    ECF_CHECK_EQUAL(persona_of("/unowned"), "<none>");
    ECF_CHECK_EQUAL(persona_of("/unowned/t"), "<none>");
}

///
/// @brief Verifies that definitions with personas are unchanged when written and parsed again in the DEFS, STATE,
///        MIGRATE and NET styles.
///
ECF_TEST_CASE(test_persona_survives_every_print_style) {
    Defs defs;
    std::string error;
    ECF_REQUIREM(parse(fixture("good_defs/persona/persona.def"), defs, error), error);

    for (auto style : {PrintStyle::DEFS, PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
        PersistHelper helper;
        ECF_CHECKM(helper.test_persist_and_reload(defs, style),
                   {PrintStyle::to_string(style), ": ", helper.errorMsg()});
    }
}

///
/// @brief Verifies that definitions with personas are unchanged when saved to a text checkpoint and restored from it.
///
ECF_TEST_CASE(test_persona_survives_the_text_checkpoint) {
    Defs defs;
    std::string error;
    ECF_REQUIREM(parse(fixture("good_defs/persona/persona.def"), defs, error), error);

    PersistHelper helper;
    ECF_CHECKM(helper.test_defs_checkpt_and_reload(defs), helper.errorMsg());
}

///
/// @brief Verifies that a persona is refused with a reason when it is repeated, invalid, missing a value, followed by
///        an extra value, given with a group, or set on an alias.
///
ECF_TEST_CASE(test_invalid_personas_are_rejected_by_the_parser) {
    for (const std::string file : {"persona/bad/persona_twice.def",
                                   "persona/bad/persona_invalid_value.def",
                                   "persona/bad/persona_with_group.def",
                                   "persona/bad/persona_missing_value.def",
                                   "persona/bad/persona_extra_value.def",
                                   "persona/bad/persona_on_alias.def"}) {
        Defs defs;
        std::string error;
        ECF_CHECKM(!parse(fixture(file), defs, error), {"Expected ", file, " to be rejected"});
        ECF_CHECKM(!error.empty(), {"Expected a reason for rejecting ", file});
    }
}

///
/// @brief Verifies that a persona on an alias in a MIGRATE file does not fail the parsing, and is set on neither the
///        alias nor its task.
///
ECF_TEST_CASE(test_persona_on_alias_is_ignored_in_a_persisted_style) {
    // In the persisted styles (MIGRATE, NET), the parser tolerates an unexpected keyword and records a fault
    // instead of failing, as for any other keyword an alias does not accept; the alias still holds no Persona.
    Defs defs;
    std::string error;
    ECF_REQUIREM(parse(fixture("persona/migrate/persona_on_alias.def"), defs, error), error);
    node_ptr alias = defs.findAbsNode("/s/t/alias0");
    ECF_REQUIRE(alias);
    ECF_CHECK(alias->get_persona() == nullptr);
    ECF_CHECK(defs.findAbsNode("/s/t")->get_persona() == nullptr);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
