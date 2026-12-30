// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "ecflow/base/HelpCatalog.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Flag.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Tests ecf::HelpCatalog's lazy access to the embedded CLI help manifest
///

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_HelpCatalog)

///
/// @brief Verifies that the help manifest is an object with schema version 2 and arrays of topics, commands, options,
///        environment variables and definitions.
///
ECF_TEST_CASE(test_manifest_parses_and_has_expected_top_level_shape) {
    const nlohmann::json& manifest = ecf::HelpCatalog::manifest();

    ECF_REQUIRE(manifest.is_object());
    ECF_CHECK_EQUAL(manifest.at("schema_version").get<int>(), 2);
    ECF_CHECK(manifest.at("topics").is_array());
    ECF_CHECK(manifest.at("commands").is_array());
    ECF_CHECK(manifest.at("options").is_array());
    ECF_CHECK(manifest.at("environment_variables").is_array());
    ECF_CHECK(manifest.at("definitions").is_array());
}

///
/// @brief Verifies that the help manifest lists a known sample of commands, options, environment variables, topics and
///        definitions, such as abort and ECF_HOST.
///
ECF_TEST_CASE(test_manifest_contains_known_entries) {
    const nlohmann::json& manifest = ecf::HelpCatalog::manifest();

    auto has_name = [](const nlohmann::json& array, const std::string& name) {
        for (const auto& entry : array) {
            if (entry.at("name") == name) {
                return true;
            }
        }
        return false;
    };

    ECF_CHECK(has_name(manifest.at("commands"), "abort"));
    ECF_CHECK(has_name(manifest.at("options"), "host"));
    ECF_CHECK(has_name(manifest.at("environment_variables"), "ECF_HOST"));
    ECF_CHECK(has_name(manifest.at("topics"), "summary"));
    ECF_CHECK(has_name(manifest.at("topics"), "definition"));
    ECF_CHECK(has_name(manifest.at("definitions"), "trigger"));
    ECF_CHECK(has_name(manifest.at("definitions"), "task"));
}

///
/// @brief Verifies that repeated calls to the help manifest return the same object.
///
ECF_TEST_CASE(test_manifest_is_parsed_once_and_cached) {
    // Same reference on every call confirms the manifest is parsed lazily,
    // once, and cached -- not re-parsed on every invocation.
    const nlohmann::json& first  = ecf::HelpCatalog::manifest();
    const nlohmann::json& second = ecf::HelpCatalog::manifest();
    ECF_CHECK_EQUAL(&first, &second);
}

///
/// @brief Verifies that the command abort is found with its implementation, AbortCmd, and that an unknown command is
///        not found.
///
ECF_TEST_CASE(test_find_command_by_exact_name) {
    const nlohmann::json* found = ecf::HelpCatalog::find_command("abort");
    ECF_REQUIRE(found != nullptr);
    ECF_CHECK_EQUAL(found->at("implementation").get<std::string>(), "AbortCmd");

    ECF_CHECK(ecf::HelpCatalog::find_command("no-such-command") == nullptr);
}

///
/// @brief Verifies that the option host is found as a global option, and that an unknown option is not found.
///
ECF_TEST_CASE(test_find_option_by_exact_name) {
    const nlohmann::json* found = ecf::HelpCatalog::find_option("host");
    ECF_REQUIRE(found != nullptr);
    ECF_CHECK_EQUAL(found->at("kind").get<std::string>(), "global-option");

    ECF_CHECK(ecf::HelpCatalog::find_option("no-such-option") == nullptr);
}

///
/// @brief Verifies that the topic summary is found with its summary text, and that an unknown topic is not found.
///
ECF_TEST_CASE(test_find_topic_by_exact_name) {
    const nlohmann::json* found = ecf::HelpCatalog::find_topic("summary");
    ECF_REQUIRE(found != nullptr);
    ECF_CHECK(found->contains("summary"));

    ECF_CHECK(ecf::HelpCatalog::find_topic("no-such-topic") == nullptr);
}

///
/// @brief Verifies that summary_for returns the summary stored in the manifest for a command or an option, and nothing
///        for an unknown name.
///
ECF_TEST_CASE(test_summary_for_command_and_option) {
    std::optional<std::string> command_summary = ecf::HelpCatalog::summary_for("abort");
    ECF_REQUIRE(command_summary.has_value());
    ECF_CHECK_EQUAL(*command_summary, ecf::HelpCatalog::find_command("abort")->at("summary").get<std::string>());

    std::optional<std::string> option_summary = ecf::HelpCatalog::summary_for("host");
    ECF_REQUIRE(option_summary.has_value());
    ECF_CHECK_EQUAL(*option_summary, ecf::HelpCatalog::find_option("host")->at("summary").get<std::string>());

    ECF_CHECK(!ecf::HelpCatalog::summary_for("no-such-name").has_value());
}

///
/// @brief Verifies that description_for returns some text for a command and for an option, and nothing for an unknown
///        name.
///
ECF_TEST_CASE(test_description_for_command_and_option) {
    std::optional<std::string> command_description = ecf::HelpCatalog::description_for("abort");
    ECF_REQUIRE(command_description.has_value());
    ECF_CHECK(!command_description->empty());

    std::optional<std::string> option_description = ecf::HelpCatalog::description_for("host");
    ECF_REQUIRE(option_description.has_value());
    ECF_CHECK(!option_description->empty());

    ECF_CHECK(!ecf::HelpCatalog::description_for("no-such-name").has_value());
}

///
/// @brief Verifies that the help of --alter lists exactly the valid flags for set_flag and clear_flag.
///
ECF_TEST_CASE(test_alter_help_lists_the_valid_flags) {
    const auto description = ecf::HelpCatalog::description_for("alter");
    ECF_REQUIRE(description.has_value());
    const std::regex flag_section{R"(For set_flag or clear_flag:\s*\[([^\]]+)\])"};
    std::smatch match;
    ECF_REQUIRE(std::regex_search(*description, match, flag_section));

    std::vector<std::string> documented;
    std::istringstream flags(match[1].str());
    for (std::string flag; std::getline(flags, flag, '|');) {
        ecf::algorithm::trim(flag);
        documented.push_back(flag);
    }

    std::vector<std::string> valid;
    ecf::Flag::valid_flag_type(valid);
    std::sort(documented.begin(), documented.end());
    std::sort(valid.begin(), valid.end());
    ECF_CHECK_EQUAL_COLLECTIONS(documented.begin(), documented.end(), valid.begin(), valid.end());
}

///
/// @brief Verifies that trigger is found as an attribute and task as a node among the definition items, and that an
///        unknown item is not found.
///
ECF_TEST_CASE(test_find_definition_item_by_exact_name) {
    const nlohmann::json* found = ecf::HelpCatalog::find_definition_item("trigger");
    ECF_REQUIRE(found != nullptr);
    ECF_CHECK_EQUAL(found->at("kind").get<std::string>(), "attribute");

    const nlohmann::json* node = ecf::HelpCatalog::find_definition_item("task");
    ECF_REQUIRE(node != nullptr);
    ECF_CHECK_EQUAL(node->at("kind").get<std::string>(), "node");

    ECF_CHECK(ecf::HelpCatalog::find_definition_item("no-such-definition-item") == nullptr);
}

///
/// @brief Verifies that definition items have the summary of the manifest, that trigger has a description, and that an
///        unknown item has neither.
///
ECF_TEST_CASE(test_summary_and_description_for_definition_item) {
    std::optional<std::string> attribute_summary = ecf::HelpCatalog::summary_for_definition_item("trigger");
    ECF_REQUIRE(attribute_summary.has_value());
    ECF_CHECK_EQUAL(*attribute_summary,
                    ecf::HelpCatalog::find_definition_item("trigger")->at("summary").get<std::string>());

    std::optional<std::string> node_summary = ecf::HelpCatalog::summary_for_definition_item("task");
    ECF_REQUIRE(node_summary.has_value());
    ECF_CHECK_EQUAL(*node_summary, ecf::HelpCatalog::find_definition_item("task")->at("summary").get<std::string>());

    std::optional<std::string> attribute_description = ecf::HelpCatalog::description_for_definition_item("trigger");
    ECF_REQUIRE(attribute_description.has_value());
    ECF_CHECK(!attribute_description->empty());

    ECF_CHECK(!ecf::HelpCatalog::summary_for_definition_item("no-such-definition-item").has_value());
    ECF_CHECK(!ecf::HelpCatalog::description_for_definition_item("no-such-definition-item").has_value());
}

///
/// @brief Verifies that names shared by a command and an attribute, such as event and label, are resolved separately by
///        the lookup of commands and of definition items.
///
ECF_TEST_CASE(test_definition_item_lookup_never_resolves_a_colliding_command) {
    // "event"/"label"/"meter"/"queue"/"complete" are both task commands and definition-item
    // attribute names; the two lookup families must stay independent so that a name collision
    // never lets one resolve the other's entry.
    for (const std::string name : {"event", "label", "meter", "queue", "complete"}) {
        const nlohmann::json* command = ecf::HelpCatalog::find_command(name);
        ECF_REQUIREM(command != nullptr, {"expected '", name, "' to still be a command"});
        ECF_CHECK_EQUAL(command->at("kind").get<std::string>(), "task");

        const nlohmann::json* definition_item = ecf::HelpCatalog::find_definition_item(name);
        ECF_REQUIREM(definition_item != nullptr, {"expected '", name, "' to also be a definition item"});
        ECF_CHECK_EQUAL(definition_item->at("kind").get<std::string>(), "attribute");

        // summary_for()/description_for() (command/option lookup) must not see the definition item,
        // and must return the same text as before this collision-safe lookup family existed.
        ECF_CHECK_EQUAL(*ecf::HelpCatalog::summary_for(name), command->at("summary").get<std::string>());
    }

    // "task" is both a topic ("list task commands") and a definition-item node type.
    ECF_REQUIRE(ecf::HelpCatalog::find_topic("task") != nullptr);
    ECF_REQUIRE(ecf::HelpCatalog::find_definition_item("task") != nullptr);
}

///
/// @brief Verifies that the description of a command joins the lines of the manifest with single newlines, so that an
///        empty line separates paragraphs.
///
ECF_TEST_CASE(test_description_for_joins_lines_with_newline) {
    // The description holds one line per array element; description_for() joins them with a single
    // newline, so the reconstruction equals the elements joined by '\n', verbatim.
    const nlohmann::json* entry = ecf::HelpCatalog::find_command("abort");
    ECF_REQUIRE(entry != nullptr);

    std::string expected;
    bool first = true;
    for (const auto& line : entry->at("description")) {
        if (!first) {
            expected += "\n";
        }
        first = false;
        expected += line.get<std::string>();
    }

    std::optional<std::string> actual = ecf::HelpCatalog::description_for("abort");
    ECF_REQUIRE(actual.has_value());
    ECF_CHECK_EQUAL(*actual, expected);

    // A blank line between paragraphs is stored as an empty element and reappears as "\n\n".
    ECF_CHECK(actual->find("\n\n") != std::string::npos);
}

///
/// @brief Verifies that every command of the manifest states valid roles and where they apply, and that task commands
///        require none.
///
ECF_TEST_CASE(test_every_command_documents_its_roles) {
    // every command, and every variant listed, states the roles it requires
    const std::regex roles{"none|[rwxlop]+"};
    for (const auto& command : ecf::HelpCatalog::manifest().at("commands")) {
        const auto name = command.at("name").get<std::string>();
        ECF_TEST_CONTEXT("command " << name) {
            ECF_REQUIRE(command.contains("permissions"));
            const auto& entries = command.at("permissions");
            ECF_REQUIRE(entries.is_array());
            ECF_CHECK(!entries.empty());
            for (const auto& entry : entries) {
                const auto value = entry.at("roles").get<std::string>();
                ECF_CHECK(std::regex_match(value, roles));
                const auto at = entry.at("at").get<std::string>();
                ECF_CHECK(at == "server" || at == "node" || at == "none");
                ECF_CHECK_EQUAL(value == "none", at == "none");
            }
            if (command.at("kind") == "task") {
                ECF_CHECK_EQUAL(entries.size(), 1U);
                ECF_CHECK_EQUAL(entries.front().at("roles").get<std::string>(), "none");
            }
        }
    }
}

///
/// @brief Verifies the text of the roles required by suspend, log, restore and abort, and that options and unknown
///        commands have no roles.
///
ECF_TEST_CASE(test_roles_for_renders_the_roles_of_a_command) {
    std::optional<std::string> suspend = ecf::HelpCatalog::roles_for("suspend");
    ECF_REQUIRE(suspend.has_value());
    ECF_CHECK_EQUAL(*suspend,
                    "Roles required, when the server uses Permissions attributes:\n"
                    "\n"
                    "    x at each node addressed\n"
                    "\n"
                    "In whitelist mode, r requires read access, and the other roles write access.");

    std::optional<std::string> log = ecf::HelpCatalog::roles_for("log");
    ECF_REQUIRE(log.has_value());
    ECF_CHECK(log->find("    get, path: r at the server\n") != std::string::npos);
    ECF_CHECK(log->find("    clear, flush, new: l at the server\n") != std::string::npos);

    std::optional<std::string> restore = ecf::HelpCatalog::roles_for("restore");
    ECF_REQUIRE(restore.has_value());
    ECF_CHECK(restore->find("    w and p at each node addressed") != std::string::npos);

    std::optional<std::string> abort = ecf::HelpCatalog::roles_for("abort");
    ECF_REQUIRE(abort.has_value());
    ECF_CHECK_EQUAL(*abort,
                    "Roles required, when the server uses Permissions attributes:\n"
                    "\n"
                    "    none (task requests are never subject to the authorisation of users)");

    // Options are not commands: they have no roles
    ECF_CHECK(!ecf::HelpCatalog::roles_for("host").has_value());
    ECF_CHECK(!ecf::HelpCatalog::roles_for("no-such-command").has_value());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
