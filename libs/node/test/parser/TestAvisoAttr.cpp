// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace legacy {

struct AvisoAttrV1
{
    // This is AvisoAttr as serialised by ecFlow 5.19.x, carrying the Aviso v1 fields `schema` and `polling`.

    std::string parent_path;
    std::string name;
    std::string listener;
    std::string url;
    std::string schema;
    std::string polling;
    std::string auth;
    std::string reason;
    std::uint64_t revision = 0;
    std::string active;

    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/) {
        ar & parent_path;
        ar & name;
        ar & listener;
        ar & url;
        ar & schema;
        ar & polling;
        ar & auth;
        ar & reason;
        ar & revision;
        ar & active;
    }
};

} // namespace legacy

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_AvisoAttr)

///
/// @brief Verifies that an Aviso attribute with only a name and a listener is parsed, with the default URL,
///        authentication, revision and reason.
///
ECF_TEST_CASE(can_parse_aviso_attribute_on_task_with_default_parameters) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          family f1
            task t1
              aviso --name A --listener '{ "event": "mars", "request": { "class": "od"} }'
          endfamily
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_CHECKM(parsedOK, {"Failed to parse definition: ", errorMsg});

    const auto& suites = defs.suites();
    ECF_CHECK_EQUAL(suites.size(), static_cast<size_t>(1));

    const auto& families = suites[0]->familyVec();
    ECF_CHECK_EQUAL(families.size(), static_cast<size_t>(1));

    const auto& tasks = families[0]->taskVec();
    ECF_CHECK_EQUAL(tasks.size(), static_cast<size_t>(1));

    const auto& avisos = tasks[0]->avisos();
    ECF_CHECK_EQUAL(avisos.size(), static_cast<size_t>(1));

    const auto& aviso = avisos[0];
    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.listener(), R"('{ "event": "mars", "request": { "class": "od"} }')");
    ECF_CHECK_EQUAL(aviso.url(), "%ECF_AVISO_URL%");
    ECF_CHECK_EQUAL(aviso.auth(), "%ECF_AVISO_AUTH%");
    ECF_CHECK_EQUAL(aviso.revision(), 0u);
    ECF_CHECK_EQUAL(aviso.reason(), "''");
}

///
/// @brief Verifies that the URL, authentication, revision and reason given to an Aviso attribute are parsed.
///
ECF_TEST_CASE(can_parse_aviso_attribute_on_task_with_all_parameters) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          family f1
            task t1
              aviso --name A --listener '{ "event": "mars", "request": { "class": "od"} }' --url http://host:port --auth /path/to/auth --revision 42 --reason 'this is a reason'
          endfamily
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_CHECKM(parsedOK, {"Failed to parse definition: ", errorMsg});

    const auto& suites = defs.suites();
    ECF_CHECK_EQUAL(suites.size(), static_cast<size_t>(1));

    const auto& families = suites[0]->familyVec();
    ECF_CHECK_EQUAL(families.size(), static_cast<size_t>(1));

    const auto& tasks = families[0]->taskVec();
    ECF_CHECK_EQUAL(tasks.size(), static_cast<size_t>(1));

    const auto& avisos = tasks[0]->avisos();
    ECF_CHECK_EQUAL(avisos.size(), static_cast<size_t>(1));

    const auto& aviso = avisos[0];
    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.listener(), R"('{ "event": "mars", "request": { "class": "od"} }')");
    ECF_CHECK_EQUAL(aviso.url(), "http://host:port");
    ECF_CHECK_EQUAL(aviso.auth(), "/path/to/auth");
    ECF_CHECK_EQUAL(aviso.revision(), 42u);
    ECF_CHECK_EQUAL(aviso.reason(), "'this is a reason'");
}

///
/// @brief Verifies that the Aviso v1 options --schema and --polling are refused in a definition, with an error naming
///        the last release that supports them.
///
ECF_TEST_CASE(cannot_parse_aviso_attribute_with_aviso_v1_options) {
    using namespace ecf;

    for (const std::string option : {"--schema /path/to/schema", "--polling 60"}) {
        std::string definition = R"(
            suite s1
              task t1
                aviso --name A --listener '{ "event": "mars", "request": { "class": "od"} }' )" +
                                 option + R"(
            endsuite
        )";

        Defs defs;
        DefsStructureParser parser(&defs, definition, true);

        std::string errorMsg, warningMsg;
        bool parsedOK = parser.doParse(errorMsg, warningMsg);
        ECF_CHECKM(!parsedOK, {"Expected failure to parse Aviso v1 option: ", option});
        // The literal text (not the constant) guards the user-facing pointer to the last release supporting Aviso v1
        ECF_CHECKM(errorMsg.find("ecFlow 5.19.x is the last release that supports Aviso v1") != std::string::npos,
                   {"Expected the error to name the last release supporting Aviso v1, but got: ", errorMsg});
    }
}

///
/// @brief Verifies that a checkpoint holding the Aviso v1 options --schema and --polling is still parsed, and that its
///        other options are restored.
///
ECF_TEST_CASE(can_parse_checkpoint_with_aviso_v1_options) {
    using namespace ecf;

    // A definition with state (e.g. a checkpoint written by ecFlow 5.19.x) may carry the Aviso v1 options
    std::string definition = R"(defs_state MIGRATE
suite s1
  task t1
    aviso --name A --listener '{ "event": "mars", "request": { "class": "od"} }' --url http://host:port --schema /path/to/schema --polling 60 --revision 7 --auth /path/to/auth
endsuite
)";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_REQUIREM(parsedOK, {"Failed to parse checkpoint: ", errorMsg});

    const auto& avisos = defs.suites()[0]->taskVec()[0]->avisos();
    ECF_REQUIRE_EQUAL(avisos.size(), static_cast<size_t>(1));

    const auto& aviso = avisos[0];
    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.url(), "http://host:port");
    ECF_CHECK_EQUAL(aviso.auth(), "/path/to/auth");
    ECF_CHECK_EQUAL(aviso.revision(), 7u);
}

///
/// @brief Verifies that an Aviso attribute serialised by ecFlow 5.19 is restored with all its fields, apart from those
///        of Aviso v1.
///
ECF_TEST_CASE(can_deserialise_aviso_written_by_ecflow_5_19) {
    using namespace ecf;

    legacy::AvisoAttrV1 legacy;
    legacy.parent_path = "/s/f/t";
    legacy.name        = "A";
    legacy.listener    = R"('{ "event": "mars" }')";
    legacy.url         = "http://host:port";
    legacy.schema      = "/path/to/schema";
    legacy.polling     = "60";
    legacy.auth        = "/path/to/auth";
    legacy.reason      = "''";
    legacy.revision    = 42;

    std::string data;
    ecf::save_as_string(data, legacy);

    AvisoAttr restored;
    ecf::restore_from_string(data, restored);

    // All fields, except the Aviso v1 fields, are restored
    ECF_CHECK_EQUAL(restored.name(), "A");
    ECF_CHECK_EQUAL(restored.listener(), R"('{ "event": "mars" }')");
    ECF_CHECK_EQUAL(restored.url(), "http://host:port");
    ECF_CHECK_EQUAL(restored.auth(), "/path/to/auth");
    ECF_CHECK_EQUAL(restored.reason(), "''");
    ECF_CHECK_EQUAL(restored.revision(), 42u);
}

///
/// @brief Verifies that a serialised Aviso attribute can be read by ecFlow 5.19, which finds the Aviso v1 fields empty.
///
ECF_TEST_CASE(can_serialise_aviso_readable_by_ecflow_5_19) {
    using namespace ecf;

    AvisoAttr original{nullptr, "A", R"({ "event": "mars" })", "http://host:port", 42, "/path/to/auth", ""};

    std::string data;
    ecf::save_as_string(data, original);

    legacy::AvisoAttrV1 restored;
    ecf::restore_from_string(data, restored);

    // The Aviso v1 fields are kept as empty placeholders, so that all other fields are found in place
    ECF_CHECK_EQUAL(restored.name, "A");
    ECF_CHECK_EQUAL(restored.listener, R"('{ "event": "mars" }')");
    ECF_CHECK_EQUAL(restored.url, "http://host:port");
    ECF_CHECK_EQUAL(restored.schema, "");
    ECF_CHECK_EQUAL(restored.polling, "");
    ECF_CHECK_EQUAL(restored.auth, "/path/to/auth");
    ECF_CHECK_EQUAL(restored.reason, "''");
    ECF_CHECK_EQUAL(restored.revision, 42u);
}

///
/// @brief Verifies that the --collapse option of an Aviso attribute is parsed, printed only when set, and kept when
///        parsed again.
///
ECF_TEST_CASE(can_parse_and_print_collapse_option) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          task t1
            aviso --name A --listener '{ "event": "mars" }' --collapse
          task t2
            aviso --name B --listener '{ "event": "mars" }'
        endsuite
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});

    ECF_CHECK(defs.suites()[0]->taskVec()[0]->avisos()[0].collapse());
    ECF_CHECK(!defs.suites()[0]->taskVec()[1]->avisos()[0].collapse());

    // The option is printed only when set, and survives a print/parse round trip
    std::string printed = ecf::as_string(defs, PrintStyle::DEFS);
    auto first          = printed.find("--collapse");
    ECF_REQUIRE(first != std::string::npos);
    ECF_CHECK(printed.find("--collapse", first + 1) == std::string::npos);

    Defs reparsed;
    DefsStructureParser reparser(&reparsed, printed, true);
    ECF_REQUIREM(reparser.doParse(errorMsg, warningMsg), {"Failed to re-parse: ", errorMsg});
    ECF_CHECK(reparsed.suites()[0]->taskVec()[0]->avisos()[0].collapse());
    ECF_CHECK(!reparsed.suites()[0]->taskVec()[1]->avisos()[0].collapse());
}

///
/// @brief Verifies that an Aviso attribute with the collapse option survives serialisation.
///
ECF_TEST_CASE(can_serialise_collapse_option) {
    using namespace ecf;

    AvisoAttr original{nullptr, "A", R"({ "event": "mars" })", "http://host:port", 42, "/path/to/auth", "", true};

    std::string data;
    ecf::save_as_string(data, original);

    AvisoAttr restored;
    ecf::restore_from_string(data, restored);

    ECF_CHECK(restored.collapse());
    ECF_CHECK(restored == original);
}

///
/// @brief Verifies that the --repeat option of an Aviso attribute is parsed, printed only when set, and kept when
///        parsed again.
///
ECF_TEST_CASE(can_parse_and_print_repeat_option) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          task t1
            aviso --name A --listener '{ "event": "mars" }' --repeat
          task t2
            aviso --name B --listener '{ "event": "mars" }'
        endsuite
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});

    ECF_CHECK(defs.suites()[0]->taskVec()[0]->avisos()[0].repeat());
    ECF_CHECK(!defs.suites()[0]->taskVec()[1]->avisos()[0].repeat());

    // The option is printed only when set, and survives a print/parse round trip
    std::string printed = ecf::as_string(defs, PrintStyle::DEFS);
    auto first          = printed.find("--repeat");
    ECF_REQUIRE(first != std::string::npos);
    ECF_CHECK(printed.find("--repeat", first + 1) == std::string::npos);

    Defs reparsed;
    DefsStructureParser reparser(&reparsed, printed, true);
    ECF_REQUIREM(reparser.doParse(errorMsg, warningMsg), {"Failed to re-parse: ", errorMsg});
    ECF_CHECK(reparsed.suites()[0]->taskVec()[0]->avisos()[0].repeat());
    ECF_CHECK(!reparsed.suites()[0]->taskVec()[1]->avisos()[0].repeat());
}

///
/// @brief Verifies that the repeat option and the revision of Aviso attributes survive a checkpoint in text form and
///        its restore.
///
ECF_TEST_CASE(writes_repeat_option_in_checkpoints) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          task t1
            aviso --name A --listener '{ "event": "mars" }' --revision 42 --repeat
          task t2
            aviso --name B --listener '{ "event": "mars" }' --revision 7
        endsuite
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);
    std::string errorMsg, warningMsg;
    ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});

    // The option and the revision survive a checkpoint and its restore
    std::string checkpoint = ecf::as_string(defs, PrintStyle::MIGRATE);
    Defs restored;
    DefsStructureParser reparser(&restored, checkpoint, true);
    ECF_REQUIREM(reparser.doParse(errorMsg, warningMsg), {"Failed to parse checkpoint: ", errorMsg});

    const auto& with = restored.suites()[0]->taskVec()[0]->avisos()[0];
    ECF_CHECK(with.repeat());
    ECF_CHECK_EQUAL(with.revision(), 42u);
    const auto& without = restored.suites()[0]->taskVec()[1]->avisos()[0];
    ECF_CHECK(!without.repeat());
    ECF_CHECK_EQUAL(without.revision(), 7u);
}

///
/// @brief Verifies that an Aviso attribute with the repeat option survives serialisation.
///
ECF_TEST_CASE(can_serialise_repeat_option) {
    using namespace ecf;

    AvisoAttr original{
        nullptr, "A", R"({ "event": "mars" })", "http://host:port", 42, "/path/to/auth", "", false, true};

    std::string data;
    ecf::save_as_string(data, original);

    AvisoAttr restored;
    ecf::restore_from_string(data, restored);

    ECF_CHECK(restored.repeat());
    ECF_CHECK(restored == original);
}

///
/// @brief Verifies that two Aviso attributes that differ only in the repeat option are not equal.
///
ECF_TEST_CASE(attributes_differing_in_repeat_are_not_equal) {
    using namespace ecf;

    AvisoAttr with{nullptr, "A", R"({ "event": "mars" })", "http://host:port", 0, "/path/to/auth", "", false, true};
    AvisoAttr without{nullptr, "A", R"({ "event": "mars" })", "http://host:port", 0, "/path/to/auth", "", false};

    ECF_CHECK(!(with == without));
}

///
/// @brief Verifies that an Aviso attribute serialised by ecFlow 5.19 is restored without the collapse and repeat
///        options and without an event.
///
ECF_TEST_CASE(deserialises_aviso_written_by_ecflow_5_19_without_collapse) {
    using namespace ecf;

    legacy::AvisoAttrV1 legacy;
    legacy.name     = "A";
    legacy.listener = R"('{ "event": "mars" }')";
    legacy.reason   = "''";

    std::string data;
    ecf::save_as_string(data, legacy);

    AvisoAttr restored;
    ecf::restore_from_string(data, restored);

    // The archive of ecFlow 5.19.x has no class version (i.e. version 0), no collapse or repeat option and no event
    ECF_CHECK(!restored.collapse());
    ECF_CHECK(!restored.repeat());
    ECF_CHECK(restored.event().empty());
}

///
/// @brief Verifies that the event of an Aviso attribute is written in checkpoints but not in definitions, and is
///        restored with its quotes and percent signs.
///
ECF_TEST_CASE(writes_event_in_checkpoints_only) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          task t1
            aviso --name A --listener '{ "event": "mars" }'
        endsuite
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);
    std::string errorMsg, warningMsg;
    ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});

    // A payload holding single quotes and percent signs, which must survive the quoting of the option
    const std::string payload = R"({"location":"file:///it's/100%/x"})";
    auto& aviso               = defs.suites()[0]->taskVec()[0]->avisos()[0];
    const AvisoEvent event{"mars", 7, R"({"class":"od"})", payload};
    aviso.set_event(event);

    ECF_CHECK(ecf::as_string(defs, PrintStyle::DEFS).find("--event") == std::string::npos);

    std::string checkpoint = ecf::as_string(defs, PrintStyle::MIGRATE);
    ECF_REQUIRE(checkpoint.find("--event") != std::string::npos);

    Defs restored;
    DefsStructureParser reparser(&restored, checkpoint, true);
    ECF_REQUIREM(reparser.doParse(errorMsg, warningMsg), {"Failed to parse checkpoint: ", errorMsg});

    const auto& restored_aviso = restored.suites()[0]->taskVec()[0]->avisos()[0];
    ECF_CHECK(restored_aviso.event() == event);
}

///
/// @brief Verifies that the free state of an Aviso attribute is written in checkpoints but not in definitions, and is
///        restored.
///
ECF_TEST_CASE(writes_free_in_checkpoints_only) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          task t1
            aviso --name A --listener '{ "event": "mars" }'
        endsuite
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);
    std::string errorMsg, warningMsg;
    ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});

    auto& aviso = defs.suites()[0]->taskVec()[0]->avisos()[0];
    ECF_REQUIRE(!aviso.isSetFree());
    aviso.setFree();

    ECF_CHECK(ecf::as_string(defs, PrintStyle::DEFS).find("--free") == std::string::npos);

    std::string checkpoint = ecf::as_string(defs, PrintStyle::MIGRATE);
    ECF_REQUIRE(checkpoint.find("--free") != std::string::npos);

    Defs restored;
    DefsStructureParser reparser(&restored, checkpoint, true);
    ECF_REQUIREM(reparser.doParse(errorMsg, warningMsg), {"Failed to parse checkpoint: ", errorMsg});
    ECF_CHECK(restored.suites()[0]->taskVec()[0]->avisos()[0].isSetFree());
}

///
/// @brief Verifies that the free state of an Aviso attribute survives serialisation.
///
ECF_TEST_CASE(can_serialise_free) {
    using namespace ecf;

    AvisoAttr original{nullptr, "A", R"({ "event": "mars" })", "http://host:port", 7, "/path/to/auth", ""};
    original.setFree();

    std::string data;
    ecf::save_as_string(data, original);

    AvisoAttr restored;
    ecf::restore_from_string(data, restored);

    ECF_CHECK(restored == original);
    ECF_CHECK(restored.isSetFree());
}

///
/// @brief Verifies that an Aviso event is written as one quoted option without inner single quotes, and is read back
///        with or without the surrounding quotes.
///
ECF_TEST_CASE(event_option_round_trips) {
    using namespace ecf;

    const AvisoEvent event{"mars", 7, R"({"class":"od"})", R"({"location":"file:///it's/x"})"};

    const auto option = event.to_option();
    ECF_CHECK_EQUAL(option.front(), '\'');
    ECF_CHECK_EQUAL(option.back(), '\'');
    ECF_CHECK(option.find('\'', 1) == option.size() - 1);

    // The value is accepted with and without the surrounding single quotes
    ECF_CHECK(AvisoEvent::from_option(option) == event);
    ECF_CHECK(AvisoEvent::from_option(option.substr(1, option.size() - 2)) == event);
}

///
/// @brief Verifies that an Aviso event takes the type, sequence, identifier and payload of a notification, and that a
///        default event is empty.
///
ECF_TEST_CASE(event_describes_notification) {
    using namespace ecf;

    const ecf::service::aviso::AvisoNotification notification{"mars", 7, R"({"class":"od"})", R"({"x":1})"};
    const auto event = AvisoEvent::from(notification);

    ECF_CHECK_EQUAL(event.type, "mars");
    ECF_CHECK_EQUAL(event.sequence, 7u);
    ECF_CHECK_EQUAL(event.identifier, R"({"class":"od"})");
    ECF_CHECK_EQUAL(event.payload, R"({"x":1})");
    ECF_CHECK(!event.empty());
    ECF_CHECK(AvisoEvent{}.empty());
}

///
/// @brief Verifies that an --event option that is not JSON, lacks its sequence or has a type that is not text is
///        refused.
///
ECF_TEST_CASE(cannot_parse_invalid_event) {
    using namespace ecf;

    for (const std::string event : {"'not json'", R"('{ "type": "mars" }')", R"('{ "type": 1, "sequence": 1 }')"}) {
        std::string definition = "defs_state MIGRATE\nsuite s1\n  task t1\n    aviso --name A --listener '{ \"event\": "
                                 "\"mars\" }' --event " +
                                 event + "\nendsuite\n";

        Defs defs;
        DefsStructureParser parser(&defs, definition, true);
        std::string errorMsg, warningMsg;
        ECF_CHECKM(!parser.doParse(errorMsg, warningMsg), {"Expected invalid event to be rejected: ", event});
    }
}

///
/// @brief Verifies that an Aviso attribute with an event survives serialisation, payload included.
///
ECF_TEST_CASE(can_serialise_event) {
    using namespace ecf;

    AvisoAttr original{nullptr, "A", R"({ "event": "mars" })", "http://host:port", 7, "/path/to/auth", ""};
    original.set_event(AvisoEvent{"mars", 7, R"({"class":"od"})", R"({"location":"file:///x"})"});

    std::string data;
    ecf::save_as_string(data, original);

    AvisoAttr restored;
    ecf::restore_from_string(data, restored);

    ECF_CHECK(restored == original);
    ECF_CHECK_EQUAL(restored.event().payload, R"({"location":"file:///x"})");
}

///
/// @brief Verifies that an Aviso attribute on a suite or a family is refused, both in definitions and in checkpoints.
///
ECF_TEST_CASE(cannot_parse_aviso_on_family_or_suite) {
    using namespace ecf;

    const std::string aviso = "aviso --name A --listener '{ \"event\": \"mars\" }'";

    // Rejected in definitions, and in definitions with state (e.g. check points)
    for (const auto& header : {std::string{}, std::string{"defs_state MIGRATE\n"}}) {
        for (const auto& body : {"suite s\n  " + aviso + "\n  task t\nendsuite\n",
                                 "suite s\n  family f\n    " + aviso + "\n    task t\n  endfamily\nendsuite\n"}) {
            Defs defs;
            DefsStructureParser parser(&defs, header + body, true);
            std::string errorMsg, warningMsg;
            ECF_CHECKM(!parser.doParse(errorMsg, warningMsg), {"Expected rejection of:\n", header + body});
            ECF_CHECKM(errorMsg.find("only allowed on a task") != std::string::npos, errorMsg);
        }
    }
}

///
/// @brief Verifies that an Aviso attribute and a mirror on the same task are refused in either order, both in
///        definitions and in checkpoints.
///
ECF_TEST_CASE(cannot_parse_aviso_and_mirror_on_the_same_node) {
    using namespace ecf;

    const std::string aviso  = "aviso --name A --listener '{ \"event\": \"mars\" }'";
    const std::string mirror = "mirror --name M --remote_path /s/t";

    // Rejected in either order, in definitions, and in definitions with state (e.g. check points)
    for (const auto& header : {std::string{}, std::string{"defs_state MIGRATE\n"}}) {
        for (const auto& body : {"suite s\n  task t\n    " + aviso + "\n    " + mirror + "\nendsuite\n",
                                 "suite s\n  task t\n    " + mirror + "\n    " + aviso + "\nendsuite\n"}) {
            Defs defs;
            DefsStructureParser parser(&defs, header + body, true);
            std::string errorMsg, warningMsg;
            ECF_CHECKM(!parser.doParse(errorMsg, warningMsg), {"Expected rejection of:\n", header + body});
            ECF_CHECKM(errorMsg.find("not allowed on a node with a") != std::string::npos, errorMsg);
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
