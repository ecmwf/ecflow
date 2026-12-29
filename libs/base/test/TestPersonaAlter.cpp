// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>
#include <vector>

#include "TestHelper.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/base/cts/user/AlterCmd.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientOptions.hpp"
#include "ecflow/core/CommandLine.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

namespace {

///
/// @brief Definitions holding one attribute of every kind that --alter can delete, on two tasks with a Persona (a cron
///        and a repeat cannot share a node).
///
const char* const defs_text = R"(suite s
  family f
    task t
      persona alice
      edit VAR x
      limit L 10
      inlimit L
      time 10:00
      today 11:00
      date 1.1.2030
      day monday
      event ev
      meter m 0 10 5
      label lab "x"
      trigger 1 == 1
      complete 1 == 1
      repeat integer R 1 3
      zombie user:fob::
      late -s +00:15
      queue q a b c
      generic g x
      mirror --name mir --remote_path /a/b
    task t2
      persona bob
      cron 12:00
      aviso --name av --listener '{ "event": "mars", "request": { "class": "od" } }'
  endfamily
endsuite
)";

///
/// @brief A deletion made by --alter: the node, the kind and the name and value it takes, and a fragment of the
///        definition text that the deletion removes.
///
struct Deletion
{
    std::string path;
    AlterCmd::Delete_attr_type kind;
    std::string name;
    std::string value;
    std::string removed;
};

///
/// @brief Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct PersonaAlterLogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_persona_alter.log"};
};

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE_WITH(T_PersonaAlter, PersonaAlterLogFixture)

///
/// --alter does not change a Persona (R-MOD-0140). Characterisation tests: no alter type names a Persona, and the
/// deletion of an attribute of every kind leaves the Persona in place.
///
ECF_TEST_CASE(test_no_alter_type_names_a_persona) {
    for (const auto& cl :
         {CommandLine::make_command_line("ecflow_client", "--alter", "add", "persona", "alice", "/s"),
          CommandLine::make_command_line("ecflow_client", "--alter", "change", "persona", "alice", "/s"),
          CommandLine::make_command_line("ecflow_client", "--alter", "delete", "persona", "/s")}) {
        ClientOptions options;
        ClientEnvironment environment(false);
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
}

///
/// @brief Verifies that no deletion requested through the alter command removes the Persona of a node.
///
ECF_TEST_CASE(test_alter_deletions_leave_the_persona_in_place) {
    Defs defs;
    std::string error, warning;
    ECF_REQUIRE_MESSAGE(defs.restore_from_string(defs_text, error, warning), error);
    node_ptr t  = defs.findAbsNode("/s/f/t");
    node_ptr t2 = defs.findAbsNode("/s/f/t2");
    ECF_REQUIRE(t && t2);
    ECF_REQUIRE(t->find_limit("L"));
    t->find_limit("L")->increment(1, "/s/f/t");

    // A deletion refused by the command (a limit that does not exist) is an error, and changes nothing
    ECF_CHECK_THROW(
        TestHelper::invokeRequest(&defs, Cmd_ptr(new AlterCmd("/s/f/t", AlterCmd::DEL_LIMIT, "nosuchlimit")), false),
        std::runtime_error);
    ECF_REQUIRE(t->get_persona());

    const std::vector<Deletion> deletions = {
        {"/s/f/t", AlterCmd::DEL_VARIABLE, "VAR", "", "edit VAR"},
        {"/s/f/t", AlterCmd::DEL_LIMIT_PATH, "L", "/s/f/t", "limit L 10 # 1 /s/f/t"},
        {"/s/f/t", AlterCmd::DEL_INLIMIT, "L", "", "inlimit L"},
        {"/s/f/t", AlterCmd::DEL_LIMIT, "L", "", "limit L"},
        {"/s/f/t", AlterCmd::DEL_TIME, "", "", "time 10:00"},
        {"/s/f/t", AlterCmd::DEL_TODAY, "", "", "today 11:00"},
        {"/s/f/t", AlterCmd::DEL_DATE, "", "", "date 1.1.2030"},
        {"/s/f/t", AlterCmd::DEL_DAY, "", "", "day monday"},
        {"/s/f/t2", AlterCmd::DEL_CRON, "", "", "cron 12:00"},
        {"/s/f/t", AlterCmd::DEL_EVENT, "", "", "event ev"},
        {"/s/f/t", AlterCmd::DEL_METER, "", "", "meter m"},
        {"/s/f/t", AlterCmd::DEL_LABEL, "", "", "label lab"},
        {"/s/f/t", AlterCmd::DEL_TRIGGER, "", "", "trigger "},
        {"/s/f/t", AlterCmd::DEL_COMPLETE, "", "", "complete "},
        {"/s/f/t", AlterCmd::DEL_REPEAT, "", "", "repeat integer R"},
        {"/s/f/t", AlterCmd::DEL_ZOMBIE, "", "", "zombie "},
        {"/s/f/t", AlterCmd::DEL_LATE, "", "", "late "},
        {"/s/f/t", AlterCmd::DEL_QUEUE, "q", "", "queue q"},
        {"/s/f/t", AlterCmd::DEL_GENERIC, "g", "", "generic g"},
        {"/s/f/t", AlterCmd::DEL_MIRROR, "mir", "", "mirror --name mir"},
        {"/s/f/t2", AlterCmd::DEL_AVISO, "av", "", "aviso --name av"}};

    for (const auto& deletion : deletions) {
        ECF_TEST_CONTEXT("deletion of '" << deletion.removed << "'") {
            ECF_REQUIRE_MESSAGE(ecf::as_string(defs, PrintStyle::MIGRATE).find(deletion.removed) != std::string::npos,
                                "Expected '" << deletion.removed << "' before its deletion:\n"
                                             << ecf::as_string(defs, PrintStyle::MIGRATE));

            TestHelper::invokeRequest(
                &defs, Cmd_ptr(new AlterCmd(deletion.path, deletion.kind, deletion.name, deletion.value)), false);

            std::string text = ecf::as_string(defs, PrintStyle::MIGRATE);
            ECF_CHECK_MESSAGE(text.find(deletion.removed) == std::string::npos,
                              "Expected '" << deletion.removed << "' to be deleted:\n"
                                           << text);
            ECF_REQUIRE_MESSAGE(t->get_persona() && t2->get_persona(),
                                "A Persona was removed by the deletion of '" << deletion.removed << "'");
            ECF_CHECK_EQUAL(t->get_persona()->user(), "alice");
            ECF_CHECK_EQUAL(t2->get_persona()->user(), "bob");
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
