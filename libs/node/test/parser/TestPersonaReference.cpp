// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <fstream>
#include <sstream>
#include <string>

#include <boost/test/unit_test.hpp>

#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/ServerState.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/CerealReference.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf;

namespace {

///
/// @brief The definitions without any Persona whose text output is compared with that of the base commit.
///
const std::array<const char*, 5> fixtures = {"good_defs/JIRA/ecflow_1550.def",
                                             "good_defs/autoarchive/autoarchive.def",
                                             "good_defs/trigger/all_trigger_examples.def",
                                             "good_defs/late/late.def",
                                             "good_defs/variable/alias.def"};

///
/// @brief Returns the part of a text that depends on the nodes only.
///
/// @details Removes the version comment written first, and the lines of the server variables (ending with
///          `# server`), whose values depend on the host and on the version (e.g. the name of the log file, built from
///          the host name, and ECF_VERSION); the server variables are not part of any node.
///
/// @param[in] text The text written for some definitions.
/// @return The text without the version comment and the server variables.
///
std::string normalised(const std::string& text) {
    std::string out;
    std::istringstream in(text);
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
        bool version_comment            = first && !line.empty() && line.front() == '#';
        first                           = false;
        const std::string server_suffix = "# server";
        bool server_variable =
            line.size() >= server_suffix.size() &&
            line.compare(line.size() - server_suffix.size(), server_suffix.size(), server_suffix) == 0;
        if (!version_comment && !server_variable) {
            out += line;
            out += '\n';
        }
    }
    return out;
}

///
/// @brief Returns the name of the reference file for a fixture written in a print style.
///
/// @param[in] fixture The path of the fixture, relative to the parser test data.
/// @param[in] style The print style.
/// @return The path of the reference file.
///
std::string reference_path(const std::string& fixture, PrintStyle::Type_t style) {
    std::string name = fixture;
    for (auto& c : name) {
        if (c == '/') {
            c = '_';
        }
    }
    return File::test_data("libs/node/test/parser/data/persona/reference", "parser") + "/" + name + "." +
           PrintStyle::to_string(style) + ".txt";
}

///
/// @brief Returns the text checkpoint of a fixture with an edit history, without the version and the server variables.
///
/// @details The checkpoint is written by Defs::write_to_checkpt_file, as the server writes it: the MIGRATE output with
///          the edit history enabled, written in the header of the definitions. The history holds two fixed entries,
///          both on the root: the entries of one path keep their order, while the paths are written in the order of a
///          hash map, which is not fixed.
///
/// @param[in] fixture The path of the fixture, relative to the parser test data.
/// @return The normalised text of the checkpoint.
///
std::string checkpoint_text(const std::string& fixture) {
    Defs defs;
    DefsStructureParser parser(&defs, File::test_data("libs/node/test/parser/data/" + fixture, "parser"));
    std::string error, warning;
    BOOST_REQUIRE_MESSAGE(parser.doParse(error, warning), fixture << ": " << error);
    defs.add_edit_history("/", "MSG:[00:00:00 23.11.2026] --begin=/ :user@host");
    defs.add_edit_history("/", "MSG:[00:00:01 23.11.2026] --alter change variable V x / :user@host");

    // A private directory of the test, removed with its content when the test ends, even on a failure
    const auto directory = ecf::test::scaffold::MakeDirectory{}.create();
    const fs::path file  = directory.path() / "checkpoint.txt";
    defs.write_to_checkpt_file(file.string());
    std::ifstream in(file);
    BOOST_REQUIRE_MESSAGE(in, "Unable to read the checkpoint " << file);
    std::stringstream text;
    text << in.rdbuf();
    return normalised(text.str());
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Parser)

BOOST_AUTO_TEST_SUITE(T_PersonaReference)

///
/// Definitions without any Persona are written exactly as by the base commit of the Persona branch, in every print
/// style that carries the structure of a node (R-CMP-1030), apart from the server variables, which depend on the host
/// and the version. The reference files hold the output of the base commit; they are not to be regenerated.
///
BOOST_AUTO_TEST_CASE(test_text_without_persona_is_unchanged) {
    ECF_NAME_THIS_TEST();

    for (const std::string fixture : fixtures) {
        Defs defs;
        DefsStructureParser parser(&defs, File::test_data("libs/node/test/parser/data/" + fixture, "parser"));
        std::string error, warning;
        BOOST_REQUIRE_MESSAGE(parser.doParse(error, warning), fixture << ": " << error);

        for (auto style : {PrintStyle::DEFS, PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
            std::string text = normalised(ecf::as_string(defs, style));
            std::string path = reference_path(fixture, style);
            std::ifstream in(path);
            BOOST_REQUIRE_MESSAGE(in, "Missing reference " << path);
            std::stringstream expected;
            expected << in.rdbuf();
            BOOST_CHECK_MESSAGE(text == expected.str(),
                                fixture << " in " << PrintStyle::to_string(style) << " differs from " << path << ":\n"
                                        << text);
        }
    }
}

///
/// The text checkpoint of definitions without any Persona, with an edit history, is the same as that of the base
/// commit (R-CMP-1030). The reference files were produced on the base commit by the same function; they are not to be
/// regenerated.
///
BOOST_AUTO_TEST_CASE(test_checkpoint_without_persona_is_unchanged) {
    ECF_NAME_THIS_TEST();

    for (const std::string fixture : fixtures) {
        const std::string text = checkpoint_text(fixture);
        BOOST_REQUIRE_MESSAGE(text.find("history /") != std::string::npos,
                              fixture << ": no edit history in:\n"
                                      << text);
        std::string path = reference_path(fixture, PrintStyle::NOTHING);
        path.replace(path.size() - std::string(".NOTHING.txt").size(), std::string::npos, ".checkpt.txt");
        std::ifstream in(path);
        BOOST_REQUIRE_MESSAGE(in, "Missing reference " << path);
        std::stringstream expected;
        expected << in.rdbuf();
        BOOST_CHECK_MESSAGE(text == expected.str(), fixture << " checkpoint differs from " << path << ":\n" << text);
    }
}

///
/// The cereal output of definitions without any Persona is the same as that of the base commit, and that output is
/// restored into the same definitions (R-CMP-1030). The server variables, which depend on the host and the version,
/// are replaced by fixed ones before serialising. Both sides are compared in their canonical form, which leaves out
/// what depends on the build (the name of the root member, the layout) and pins the times of the calendars, which
/// depend on the time of the parsing (see ecf::test::scaffold::canonical_cereal). The reference files hold the
/// serialisation of the parent of the commit adding the Persona to it; they are not to be regenerated.
///
BOOST_AUTO_TEST_CASE(test_cereal_without_persona_is_unchanged) {
    ECF_NAME_THIS_TEST();

    for (const std::string fixture : fixtures) {
        Defs defs;
        DefsStructureParser parser(&defs, File::test_data("libs/node/test/parser/data/" + fixture, "parser"));
        std::string error, warning;
        BOOST_REQUIRE_MESSAGE(parser.doParse(error, warning), fixture << ": " << error);
        defs.server_state().set_server_variables({Variable("ECF_HOME", "/ecf_home"), Variable("ECF_PORT", "3141")});

        std::string json;
        ecf::save_as_string(json, defs);
        std::string path = reference_path(fixture, PrintStyle::NOTHING);
        path.replace(path.size() - std::string(".NOTHING.txt").size(), std::string::npos, ".cereal.json");
        std::ifstream in(path);
        BOOST_REQUIRE_MESSAGE(in, "Missing reference " << path);
        std::stringstream expected;
        expected << in.rdbuf();
        BOOST_CHECK_MESSAGE(ecf::test::scaffold::canonical_cereal(json) ==
                                ecf::test::scaffold::canonical_cereal(expected.str()),
                            fixture << " in cereal differs from " << path << ":\n"
                                    << json);

        Defs restored;
        ecf::restore_from_string(expected.str(), restored);
        BOOST_CHECK_MESSAGE(restored == defs, fixture << ": the reference does not restore into the same definitions");
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
