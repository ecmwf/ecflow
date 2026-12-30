// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <sstream>
#include <string>
#include <vector>

#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/base/cts/user/LoadDefsCmd.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Pins how Repeats are written to, and read from, definitions and checkpoints
///        (DEFS, STATE, MIGRATE and NET styles).
///

namespace {

///
/// @brief The outcome of loading a definition from text.
///
struct Loaded
{
    bool ok{false};
    std::string error;
    defs_ptr defs = Defs::create();

    const Repeat& repeat(const std::string& path = "/s") const { return defs->findAbsNode(path)->repeat(); }
};

Loaded load(const std::string& text) {
    Loaded loaded;
    std::string warning;
    loaded.ok = loaded.defs->restore_from_string(text, loaded.error, warning);
    return loaded;
}

///
/// @brief Builds the text of a definition holding a single suite `s` with the given Repeat line.
///
std::string suite_with(const std::string& repeat_line, const std::string& style = "") {
    std::string text;
    if (!style.empty()) {
        text += "defs_state " + style + "\n";
    }
    text += "suite s\n  " + repeat_line + "\nendsuite\n";
    return text;
}

///
/// @brief Retrieves the line holding the Repeat of the given node, as written in the given style.
///
std::string repeat_line_of(const Defs& defs, PrintStyle::Type_t style, const std::string& node) {
    std::istringstream text(ecf::as_string(defs, style));
    std::string line;
    bool in_node = false;
    while (std::getline(text, line)) {
        auto first = line.find_first_not_of(' ');
        if (first == std::string::npos) {
            continue;
        }
        line = line.substr(first);
        if (line.rfind("family ", 0) == 0) {
            in_node = (line.substr(7, node.size()) == node &&
                       (line.size() == 7 + node.size() || line[7 + node.size()] == ' '));
        }
        if (in_node && line.rfind("repeat ", 0) == 0) {
            return line;
        }
    }
    return std::string{};
}

} // namespace

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_RepeatPersistence)

///
/// @brief Verifies that MIGRATE includes a changed repeat value or index as a comment, DEFS omits it, and neither style
///        adds one to day or unchanged repeats.
///
ECF_TEST_CASE(written_lines_carry_the_value_after_the_attributes) {
    using ecf::Instant;
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->add_family("integer")->addRepeat(RepeatInteger("N", 0, 10, 1));
    s->add_family("date")->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
    s->add_family("datetime")->addRepeat(RepeatDateTime("T", "20260101T000000", "20260102T000000", "06:00:00"));
    s->add_family("datelist")->addRepeat(RepeatDateList("D", {20260101, 20260201}));
    s->add_family("enumerated")->addRepeat(RepeatEnumerated("E", {"a", "b"}));
    s->add_family("string")->addRepeat(RepeatString("S", {"a", "b"}));
    s->add_family("day")->addRepeat(RepeatDay(2));
    s->add_family("unchanged")->addRepeat(RepeatInteger("N", 0, 10, 2));

    s->find_by_name("integer")->changeRepeat("4");
    s->find_by_name("date")->changeRepeat("20260315");
    s->find_by_name("datetime")->changeRepeat("20260101T120000");
    s->find_by_name("datelist")->changeRepeat("20260201");
    s->find_by_name("enumerated")->changeRepeat("b");
    s->find_by_name("string")->changeRepeat("b");

    struct Expected
    {
        std::string node;
        std::string migrate;
        std::string defs;
    };
    const std::vector<Expected> expected{
        {"integer", "repeat integer N 0 10 # 4", "repeat integer N 0 10"},
        {"date", "repeat date YMD 20260101 20261231 1 # 20260315", "repeat date YMD 20260101 20261231 1"},
        {"datetime",
         "repeat datetime T 20260101T000000 20260102T000000 06:00:00 # 20260101T120000",
         "repeat datetime T 20260101T000000 20260102T000000 06:00:00"},
        {"datelist", R"(repeat datelist D "20260101" "20260201" # 1)", R"(repeat datelist D "20260101" "20260201")"},
        {"enumerated", R"(repeat enumerated E "a" "b" # 1)", R"(repeat enumerated E "a" "b")"},
        {"string", R"(repeat string S "a" "b" # 1)", R"(repeat string S "a" "b")"},
        {"day", "repeat day 2", "repeat day 2"},
        {"unchanged", "repeat integer N 0 10 2", "repeat integer N 0 10 2"},
    };
    for (const auto& e : expected) {
        ECF_CHECK_EQUAL(repeat_line_of(defs, PrintStyle::MIGRATE, e.node), e.migrate);
        ECF_CHECK_EQUAL(repeat_line_of(defs, PrintStyle::DEFS, e.node), e.defs);
    }
}

///
/// @brief Verifies that a new range, step and current value given to a repeat are written to the MIGRATE style and
///        restored from it.
///
ECF_TEST_CASE(checkpoint_keeps_a_changed_range) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->add_family("date")->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
    s->add_family("datetime")->addRepeat(RepeatDateTime("T", "20260101T000000", "20260102T000000", "06:00:00"));
    s->add_family("integer")->addRepeat(RepeatInteger("N", 0, 10, 1));
    s->add_family("day")->addRepeat(RepeatDay(1));

    s->find_by_name("date")->changeRepeat("--begin 20260201 --end 20260630 --step 7 --current 20260215");
    s->find_by_name("datetime")->changeRepeat("--step 12:00:00 --current 20260101T120000");
    s->find_by_name("integer")->changeRepeat("--begin 2 --end 20 --step 3 --current 8");
    s->find_by_name("day")->changeRepeat("--step 3");

    ECF_CHECK_EQUAL(repeat_line_of(defs, PrintStyle::MIGRATE, "date"),
                    "repeat date YMD 20260201 20260630 7 # 20260215");
    ECF_CHECK_EQUAL(repeat_line_of(defs, PrintStyle::MIGRATE, "datetime"),
                    "repeat datetime T 20260101T000000 20260102T000000 12:00:00 # 20260101T120000");
    ECF_CHECK_EQUAL(repeat_line_of(defs, PrintStyle::MIGRATE, "integer"), "repeat integer N 2 20 3 # 8");
    ECF_CHECK_EQUAL(repeat_line_of(defs, PrintStyle::MIGRATE, "day"), "repeat day 3");

    auto loaded = load(ecf::as_string(defs, PrintStyle::MIGRATE));
    ECF_REQUIREM(loaded.ok, loaded.error);
    for (const std::string node : {"date", "datetime", "integer", "day"}) {
        ECF_CHECKM(loaded.repeat("/s/" + node) == s->find_by_name(node)->repeat(),
                   {node,
                    ": expected ",
                    s->find_by_name(node)->repeat().dump(),
                    " but found ",
                    loaded.repeat("/s/" + node).dump()});
    }
}

///
/// @brief Verifies that descending, datetime and completed repeats are reloaded unchanged from the STATE, MIGRATE and
///        NET styles.
///
ECF_TEST_CASE(every_checkpoint_style_reloads_the_same_repeat) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->add_family("descending")->addRepeat(RepeatInteger("N", 10, 0, -2));
    s->add_family("datetime")->addRepeat(RepeatDateTime("T", "20260102T000000", "20260101T000000", "00:-30:00"));
    s->add_family("completed")->addRepeat(RepeatDate("YMD", 20260101, 20260103, 1));
    s->add_family("list")->addRepeat(RepeatEnumerated("E", {"a", "b"}));

    s->find_by_name("descending")->changeRepeat("4");
    s->find_by_name("datetime")->changeRepeat("20260101T120000");
    for (int i = 0; i < 3; ++i) {
        s->find_by_name("completed")->increment_repeat(); // past the end
    }
    s->find_by_name("list")->increment_repeat();
    s->find_by_name("list")->increment_repeat(); // past the last member
    ECF_REQUIRE(!s->find_by_name("completed")->repeat().valid());
    ECF_REQUIRE(!s->find_by_name("list")->repeat().valid());

    for (auto style : {PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
        auto loaded = load(ecf::as_string(defs, style));
        ECF_REQUIREM(loaded.ok, {"style ", PrintStyle::to_string(style), ": ", loaded.error});
        for (const std::string node : {"descending", "datetime", "completed", "list"}) {
            const auto& original = s->find_by_name(node)->repeat();
            const auto& restored = loaded.repeat("/s/" + node);
            ECF_CHECKM(restored == original,
                       {"style ",
                        PrintStyle::to_string(style),
                        ": expected ",
                        original.dump(),
                        " but found ",
                        restored.dump()});
        }
    }
}

///
/// @brief Verifies that a repeat value in a MIGRATE text is restored as it is, even when it is off the steps or out of
///        the range.
///
ECF_TEST_CASE(reload_keeps_any_value_without_validation) {
    {
        auto loaded = load(suite_with("repeat date D 20240101 20240131 7 # 20240102", "MIGRATE")); // off the grid
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().value(), 20240102);
    }
    {
        auto loaded = load(suite_with("repeat date D 20240101 20240131 1 # 20250101", "MIGRATE")); // out of range
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().value(), 20250101);
        ECF_CHECK_EQUAL(loaded.repeat().last_valid_value(), 20240131);
    }
    {
        auto loaded = load(suite_with("repeat integer N 0 10 3 # 4", "MIGRATE")); // off the grid
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().value(), 4);
    }
    {
        auto loaded = load(suite_with("repeat enumerated E a b # 7", "MIGRATE")); // past the last member
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().index_or_value(), 7);
        ECF_CHECK(!loaded.repeat().valid());
    }
    {
        auto loaded = load(suite_with("repeat datelist D 20240101 20240102 # -1", "MIGRATE")); // before the first
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().index_or_value(), -1);
    }
}

///
/// @brief Verifies that a MIGRATE text with an invalid date or datetime repeat is refused, while one with an
///        inconsistent integer repeat is loaded.
///
ECF_TEST_CASE(reload_refuses_what_construction_refuses) {
    // A checkpoint holding a Repeat that its constructor refuses cannot be loaded at all
    ECF_CHECK(!load(suite_with("repeat date YMD 20261231 20260101 1 # 20261231", "MIGRATE")).ok);
    ECF_CHECK(!load(suite_with("repeat date YMD 20260101 20261231 0", "MIGRATE")).ok);
    ECF_CHECK(!load(suite_with("repeat datetime T 20260101T000000 20260102T000000 00:00:00", "MIGRATE")).ok);

    // An integer Repeat is not validated, so inconsistent ones load
    for (const std::string line :
         {"repeat integer N 10 0 1 # 10", "repeat integer N 0 10 0 # 0", "repeat integer N 10 0"}) {
        auto loaded = load(suite_with(line, "MIGRATE"));
        ECF_CHECKM(loaded.ok, {line, ": ", loaded.error});
    }
}

///
/// @brief Verifies that MIGRATE rejects a non-numeric integer repeat value and ignores a number attached to the hash,
///        while DEFS ignores the value comment.
///
ECF_TEST_CASE(malformed_value_tokens) {
    ECF_CHECK(!load(suite_with("repeat integer N 0 10 # abc", "MIGRATE")).ok);
    ECF_CHECK(!load(suite_with("repeat integer N 0 10 # 4 # x", "MIGRATE")).ok);
    {
        auto loaded = load(suite_with("repeat integer N 0 10 # 4 extra", "MIGRATE"));
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().value(), 4);
    }
    {
        // without a space after '#', the value is not recognised and the Repeat stays at its start
        auto loaded = load(suite_with("repeat integer N 0 10 #4", "MIGRATE"));
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().value(), 0);
    }
    {
        // a definition file ignores the value
        auto loaded = load(suite_with("repeat integer N 0 10 # abc"));
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().value(), 0);
    }
}

///
/// @brief Verifies that the value of a completed integer repeat that exceeds the int range is written to the MIGRATE
///        style, but refused when read back.
///
ECF_TEST_CASE(completed_integer_beyond_int_cannot_be_reloaded) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->addRepeat(RepeatInteger("N", 1, 10, 2147483647));
    s->increment_repeat();
    ECF_REQUIRE_EQUAL(s->repeat().value(), 2147483648L);

    auto text = ecf::as_string(defs, PrintStyle::MIGRATE);
    ECF_CHECKM(text.find("repeat integer N 1 10 2147483647 # 2147483648") != std::string::npos, text);

    // the value is written as a long, but read back as an int
    auto loaded = load(text);
    ECF_CHECK(!loaded.ok);
    ECF_CHECKM(loaded.error.find("could not extract repeat value") != std::string::npos, loaded.error);
}

///
/// @brief Verifies that a comment after a datetime repeat is accepted only when the step is given, since it is
///        otherwise taken as the step.
///
ECF_TEST_CASE(datetime_without_step_does_not_accept_a_comment) {
    ECF_CHECK(load(suite_with("repeat datetime T 20240101T000000 20240102T000000")).ok);
    ECF_CHECK(load(suite_with("repeat datetime T 20240101T000000 20240102T000000 06:00:00 # c")).ok);

    // the token after the end is taken as the step, even when it starts a comment
    auto loaded = load(suite_with("repeat datetime T 20240101T000000 20240102T000000 # c"));
    ECF_CHECK(!loaded.ok);
}

///
/// @brief Verifies that a leading minus sign applies to the whole step of a datetime repeat, and that steps with
///        invalid or misplaced fields are refused.
///
ECF_TEST_CASE(datetime_steps_in_a_definition) {
    // A leading sign applies to the whole step, which is written back with the sign on its first non-zero field
    {
        auto loaded = load(suite_with("repeat datetime T 20240102T000000 20240101T000000 -00:30:00"));
        ECF_REQUIREM(loaded.ok, loaded.error);
        ECF_CHECK_EQUAL(loaded.repeat().as<RepeatDateTime>().step_duration().as_seconds().count(), -1800);
        auto written = ecf::as_string(*loaded.defs, PrintStyle::DEFS);
        ECF_CHECKM(written.find("repeat datetime T 20240102T000000 20240101T000000 00:-30:00\n") != std::string::npos,
                   written);
        ECF_CHECK(load(written).ok);
    }

    for (const std::string step : {"00:90:00", "01:02:03:04", "01:-30:00"}) {
        auto loaded = load(suite_with("repeat datetime T 20240101T000000 20240102T000000 " + step));
        ECF_CHECKM(!loaded.ok, {step, " should be refused"});
    }
}

///
/// @brief Verifies that an integer repeat accepts signs, leading zeros and an extra token, but refuses hexadecimal,
///        exponent and out of range numbers.
///
ECF_TEST_CASE(integer_tokens_in_a_definition) {
    struct Case
    {
        std::string line;
        bool ok;
        std::string written;
    };
    const std::vector<Case> cases{
        {"repeat integer N +0 +10 +2", true, "repeat integer N 0 10 2"},
        {"repeat integer N 007 10", true, "repeat integer N 7 10"},
        {"repeat integer N -2147483648 0", true, "repeat integer N -2147483648 0"},
        {"repeat integer N 0 10 2 99", true, "repeat integer N 0 10 2"}, // the extra token is ignored
        {"repeat integer N 0x0 10", false, ""},
        {"repeat integer N 0 1e1", false, ""},
        {"repeat integer N 0 2147483648", false, ""},
    };
    for (const auto& c : cases) {
        auto loaded = load(suite_with(c.line));
        ECF_CHECKM(loaded.ok == c.ok, {c.line, ": ", loaded.error});
        if (loaded.ok) {
            auto text = ecf::as_string(*loaded.defs, PrintStyle::DEFS);
            ECF_CHECKM(text.find(c.written + "\n") != std::string::npos, {c.line, " written as\n", text});
        }
    }
}

///
/// @brief Verifies that a string repeat member containing a space is written in quotes, but split at the space when
///        read back.
///
ECF_TEST_CASE(members_with_spaces_do_not_round_trip) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    s->addRepeat(RepeatString("S", {"a b", "c"}));

    auto text = ecf::as_string(defs, PrintStyle::DEFS);
    ECF_REQUIREM(text.find(R"(repeat string S "a b" "c")") != std::string::npos, text);

    // the members are split at the space when read back
    auto loaded = load(text);
    ECF_REQUIREM(loaded.ok, loaded.error);
    const auto& values = loaded.repeat().as<RepeatString>().values();
    const std::vector<std::string> expected{"\"a", "b\"", "c"};
    ECF_CHECK_EQUAL_COLLECTIONS(values.begin(), values.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that a datelist repeat with valid dates is parsed, and that invalid months and an empty list are
///        refused.
///
ECF_TEST_CASE(datelist_data_files) {
    // These files are not collected by the data-file runner, which only considers .def files
    auto parse = [](const std::string& directory, const std::string& file) {
        std::string path =
            ecf::File::test_data("libs/node/test/parser/data/" + directory + "/repeat/" + file, "parser");
        Defs defs;
        DefsStructureParser parser(&defs, path);
        std::string error, warning;
        return parser.doParse(error, warning);
    };

    ECF_CHECK(parse("good_defs", "repeat_date_list.ecf"));
    ECF_CHECK(!parse("bad_defs", "repeat_date_list.ecf"));  // invalid months
    ECF_CHECK(!parse("bad_defs", "repeat_date_list1.ecf")); // empty list
}

///
/// @brief Verifies that an integer repeat in a definition is refused, naming the node and the reason, when its step is
///        zero or contradicts its start and end.
///
ECF_TEST_CASE(inconsistent_integer_in_a_definition_file_is_refused) {
    struct Case
    {
        std::string line;
        std::string fragment;
    };
    const std::vector<Case> refused{
        {"repeat integer N 0 10 0", "the step cannot be zero"},
        {"repeat integer N 0 10 -1", "the start cannot be less than the end, when the step is negative"},
        {"repeat integer N 10 0", "the end cannot be less than the start, when the step is positive"},
    };
    for (const auto& c : refused) {
        auto loaded = load(suite_with(c.line));
        ECF_CHECKM(!loaded.ok, {c.line, ": expected to be refused"});
        ECF_CHECKM(loaded.error.find(c.fragment) != std::string::npos, {c.line, ": ", loaded.error});
        ECF_CHECKM(loaded.error.find("/s") != std::string::npos, {c.line, ": ", loaded.error});
    }

    for (const std::string line : {"repeat integer N 5 5", "repeat integer N 5 5 -1", "repeat integer N 10 0 -2"}) {
        auto loaded = load(suite_with(line));
        ECF_CHECKM(loaded.ok, {line, ": ", loaded.error});
    }
}

///
/// @brief Verifies that an integer repeat with a zero step is loaded with its value from the MIGRATE and NET styles,
///        but refused in the STATE style.
///
ECF_TEST_CASE(inconsistent_integer_in_a_checkpoint_is_loaded) {
    // A checkpoint (MIGRATE) or a synchronisation (NET) is never checked, so that a server always restarts from it
    for (const std::string style : {"MIGRATE", "NET"}) {
        auto loaded = load(suite_with("repeat integer N 0 10 0 # 4", style));
        ECF_CHECKM(loaded.ok, {style, ": ", loaded.error});
        if (loaded.ok) {
            ECF_CHECK_EQUAL(loaded.repeat().value(), 4);
            ECF_CHECK_EQUAL(loaded.repeat().current_index(), 0); // a zero step stays at the first index
        }
    }

    // A STATE file is checked as a definition file
    auto loaded = load(suite_with("repeat integer N 0 10 0 # 4", "STATE"));
    ECF_CHECK(!loaded.ok);
    ECF_CHECKM(loaded.error.find("the step cannot be zero") != std::string::npos, loaded.error);
}

///
/// @brief Verifies that Defs::check identifies the node and explains why an integer repeat with a positive step and an
///        end below its start is invalid.
///
ECF_TEST_CASE(inconsistent_integer_is_refused_by_the_check_of_definitions) {
    // The check run when definitions are loaded, replaced or added (client, Python, REST)
    Defs defs;
    defs.add_suite("s")->add_family("f")->addRepeat(RepeatInteger("N", 10, 0, 1));

    std::string error, warning;
    ECF_CHECK(!defs.check(error, warning));
    ECF_CHECKM(error.find("/s/f") != std::string::npos, error);
    ECF_CHECKM(error.find("the end cannot be less than the start") != std::string::npos, error);
}

///
/// @brief Verifies that LoadDefsCmd refuses a file in the MIGRATE style with a zero step or an incomplete repeat, and
///        accepts one with a consistent repeat.
///
ECF_TEST_CASE(inconsistent_integer_in_a_loaded_file_with_state_is_refused) {
    using namespace ecf::test::scaffold;

    // A file given to --load is checked even when it declares a state, unlike a checkpoint
    auto refused = MakeTestFile()
                       .with(AutomaticFileLocation{std::string{"repeat_load"}})
                       .with(suite_with("repeat integer N 0 10 0", "MIGRATE"))
                       .create();
    std::string error;
    try {
        LoadDefsCmd cmd(refused.path().string(), false, true /* check only */, false, false, {});
    }
    catch (const std::runtime_error& e) {
        error = e.what();
    }
    ECF_CHECKM(error.find("the step cannot be zero") != std::string::npos, error);

    auto accepted = MakeTestFile()
                        .with(AutomaticFileLocation{std::string{"repeat_load"}})
                        .with(suite_with("repeat integer N 0 10 2 # 4", "MIGRATE"))
                        .create();
    ECF_CHECK_NO_THROW(LoadDefsCmd(accepted.path().string(), false, true /* check only */, false, false, {}));

    // A file that does not parse is refused before its Repeats are checked
    auto malformed = MakeTestFile()
                         .with(AutomaticFileLocation{std::string{"repeat_load"}})
                         .with(suite_with("repeat integer N", "MIGRATE"))
                         .create();
    ECF_CHECK_THROW(LoadDefsCmd(malformed.path().string(), false, true /* check only */, false, false, {}),
                    std::runtime_error);
}

ECF_TEST_SUITE_END() // T_RepeatPersistence

ECF_TEST_SUITE_END() // U_Parser
