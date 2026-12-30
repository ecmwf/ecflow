// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <sstream>
#include <string>

#include <boost/program_options.hpp>

#include "ecflow/base/HelpCatalog.hpp"
#include "ecflow/base/cts/CtsCmdRegistry.hpp"
#include "ecflow/client/Help.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// @brief Tests the manifest-driven help rendering exposed by the Help class.
///
/// @details The rendering helpers live in an anonymous namespace inside Help.cpp; they are
/// exercised here through the only public seam, streaming a Help built from the same
/// options_description the client assembles in production.
///

namespace {

///
/// @brief Builds the option description exactly as ClientOptions assembles it in production.
///
/// @details Registers every command option through CtsCmdRegistry and then appends the global
/// command-line options, so that the rendered help matches what ecflow_client produces.
///
/// @return The assembled option description.
///
boost::program_options::options_description make_description() {
    namespace po = boost::program_options;

    po::options_description desc("Client options");

    CtsCmdRegistry registry;
    registry.addAllOptions(desc);

    desc.add_options()("rid", po::value<std::string>()->implicit_value(std::string{}));
    desc.add_options()("port", po::value<std::string>()->implicit_value(std::string{}));
    desc.add_options()("host", po::value<std::string>()->implicit_value(std::string{}));
    desc.add_options()("user", po::value<std::string>()->implicit_value(std::string{}));
    desc.add_options()("password", po::value<std::string>()->implicit_value(std::string{}));
#ifdef ECF_OPENSSL
    desc.add_options()("ssl", "");
#endif
    desc.add_options()("http", "");
    desc.add_options()("https", "");

    return desc;
}

///
/// @brief Renders the help output for the given topic.
///
/// @details Mirrors `ecflow_client --help=<topic>` by streaming a Help built from the
/// production option description.
///
/// @param[in] topic Help topic, such as "summary", "task", a command name, or an option name.
/// @return The rendered help text.
///
std::string render(const std::string& topic) {
    boost::program_options::options_description desc = make_description();
    std::ostringstream ss;
    ss << Help{desc, topic};
    return ss.str();
}

///
/// @brief Reports whether one string occurs within another.
///
/// @param[in] haystack Text to search.
/// @param[in] needle Substring to look for.
/// @return true when @p needle occurs anywhere in @p haystack, false otherwise.
///
bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

// The banner sentences produced by make_client_env_description() and make_task_env_description().
const std::string client_env_banner = "The client considers, for both user and task commands";
const std::string task_env_banner   = "The following environment variables are used specifically by task commands";

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_Help)

///
/// @brief Verifies that the summary topic of the help lists both task and user commands, with their kind.
///
ECF_TEST_CASE(test_summary_lists_task_and_user_commands) {
    std::string out = render("summary");
    ECF_CHECK(contains(out, "Ecflow client commands:"));
    // abort is a task command, alter a user command; both appear in the full summary.
    ECF_CHECK(contains(out, "abort"));
    ECF_CHECK(contains(out, "alter"));
    // get_name_kind() labels the command kinds in the summary column.
    ECF_CHECK(contains(out, "task"));
    ECF_CHECK(contains(out, "user"));
}

///
/// @brief Verifies that the task topic of the help has its own heading and lists a task command.
///
ECF_TEST_CASE(test_task_topic_lists_task_commands) {
    std::string out = render("task");
    ECF_CHECK(contains(out, "Ecflow task client commands:"));
    ECF_CHECK(contains(out, "abort"));
}

///
/// @brief Verifies that the user topic of the help has its own heading and lists a user command.
///
ECF_TEST_CASE(test_user_topic_lists_user_commands) {
    std::string out = render("user");
    ECF_CHECK(contains(out, "Ecflow user client commands:"));
    ECF_CHECK(contains(out, "alter"));
}

///
/// @brief Verifies that the help of a task command includes both the common environment variables and those specific to
///        task commands.
///
ECF_TEST_CASE(test_command_help_for_task_command_appends_both_env_banners) {
    std::string out = render("abort");
    // Heading plus the manifest description.
    ECF_CHECK(contains(out, "abort"));
    // A task command gets both the common banner and the task-specific banner.
    ECF_CHECK(contains(out, client_env_banner));
    ECF_CHECK(contains(out, "ECF_HOST"));
    ECF_CHECK(contains(out, task_env_banner));
    ECF_CHECK(contains(out, "ECF_NAME"));
}

///
/// @brief Verifies that, in the help of a task command, each description line of the environment variables that need no
///        build feature is printed on its own indented line.
///
ECF_TEST_CASE(test_command_help_renders_each_env_var_description_line_indented) {
    // A task command lists every environment variable; each description line is rendered on a
    // line of its own, indented below the variable name.
    std::string out = render("abort");
    for (const auto& var : ecf::HelpCatalog::manifest().at("environment_variables")) {
        if (var.contains("requires")) {
            continue; // Gated by a build feature; see test_env_banner_ssl_visibility_follows_openssl_build
        }
        for (const auto& line : var.at("description")) {
            const auto expected = "\n    " + line.get<std::string>() + "\n";
            ECF_CHECKM(contains(out, expected), {"expected the line '", expected, "' in:\n", out});
        }
    }
}

///
/// @brief Verifies that the help of a user command has the common environment variables, but not those specific to task
///        commands.
///
ECF_TEST_CASE(test_command_help_for_user_command_omits_task_env_banner) {
    std::string out = render("alter");
    // A user command gets the common banner but not the task-specific one.
    ECF_CHECK(contains(out, client_env_banner));
    ECF_CHECK(!contains(out, task_env_banner));
}

///
/// @brief Verifies that the help of --alter explains why a repeat is changed without a name, and shows the options and
///        examples of that change.
///
ECF_TEST_CASE(test_alter_help_explains_the_change_of_a_repeat) {
    std::string out = render("alter");
    // why no name is given for a Repeat, a Trigger or a Complete
    ECF_CHECK(contains(out, "since a node holds at most one attribute of each of these kinds"));
    // the options, and the examples (run against a server by s_client, TestAlterRepeat.cpp)
    ECF_CHECK(contains(out, "--begin <v>     the first value"));
    ECF_CHECK(contains(out, "--alter=change repeat \"20260115\" /path/to/node"));
    ECF_CHECK(contains(out, "--alter=change repeat \"--begin 20260101 --end 20261231\" /path/to/node"));
    ECF_CHECK(
        contains(out, "--alter=change repeat \"--begin 20260101 --end 20261231 --current 20260115\" /path/to/node"));
    ECF_CHECK(contains(out, "--alter=change repeat \"--step 7\" /path/to/node"));
}

///
/// @brief Verifies that the help of --persona gives its operations, an example, the output and the first version with
///        it, and that the help topics user and defs/persona mention it.
///
ECF_TEST_CASE(test_persona_help_describes_the_operations) {
    // R-CLI-0830
    std::string out = render("persona");
    ECF_CHECK(contains(out, "Create, read, update or remove the Persona of a node"));
    ECF_CHECK(contains(out, "operation: [ create | read | update | remove ]"));
    ECF_CHECK(contains(out, "--persona create /suite alice"));
    ECF_CHECK(contains(out, "persona=<the Persona of the node>"));
    ECF_CHECK(contains(out, "5.20.0"));
    ECF_CHECK(contains(out, client_env_banner));
    ECF_CHECK(!contains(out, task_env_banner));

    // listed with the other user commands, and distinct from the definition keyword
    ECF_CHECK(contains(render("user"), "persona"));
    ECF_CHECK(contains(render("defs/persona"), "persona user"));
}

///
/// @brief Verifies that the generated reference page of --persona exists, and has its description and the name of its
///        command class.
///
ECF_TEST_CASE(test_persona_reference_page_is_generated) {
    // The reference page generated from the help manifest by the ecflow_client_docs target
    const std::string page = ecf::File::test_data("docs/client_api/api/persona.rst", "docs");
    ECF_REQUIREM(fs::exists(page), {"Missing the generated reference page ", page});
    std::ifstream in(page);
    std::stringstream content;
    content << in.rdbuf();
    ECF_CHECK(contains(content.str(), "Create, read, update or remove the Persona of a node"));
    ECF_CHECK(contains(content.str(), "PersonaCmd"));
}

///
/// @brief Verifies that the help of an option that is not a command, here --host, has no section on environment
///        variables.
///
ECF_TEST_CASE(test_command_help_for_option_omits_env_banner) {
    std::string out = render("host");
    // An option is neither a user nor a task command, so no environment banner is appended.
    ECF_CHECK(contains(out, "host"));
    ECF_CHECK(!contains(out, client_env_banner));
    ECF_CHECK(!contains(out, task_env_banner));
}

///
/// @brief Verifies that the help of an unknown topic states that no matching command was found.
///
ECF_TEST_CASE(test_unknown_topic_falls_back_to_command_list) {
    // The renamed-away 'child' topic, and any other unknown name, degrade to the command list.
    std::string out = render("child");
    ECF_CHECK(contains(out, "No matching command found"));
}

///
/// @brief Verifies that the help of a task command, here abort, mentions ECF_SSL if and only if the client is built
///        with OpenSSL.
///
ECF_TEST_CASE(test_env_banner_ssl_visibility_follows_openssl_build) {
    // ECF_SSL carries requires: ECF_OPENSSL in the manifest, so it is advertised in the common
    // environment-variable banner only when the client is built with OpenSSL.
    std::string out = render("abort");
#ifdef ECF_OPENSSL
    ECF_CHECK(contains(out, "ECF_SSL"));
#else
    ECF_CHECK(!contains(out, "ECF_SSL"));
#endif
}

///
/// @brief Verifies that the definition topic of the help lists node types and attributes, with their kind.
///
ECF_TEST_CASE(test_help_definition_lists_all_definition_items) {
    std::string out = render("definition");
    ECF_CHECK(contains(out, "Ecflow definition items:"));
    // "task" is a node type, "trigger" is an attribute; both must appear in the listing.
    ECF_CHECK(contains(out, "task"));
    ECF_CHECK(contains(out, "trigger"));
    ECF_CHECK(contains(out, "node"));
    ECF_CHECK(contains(out, "attribute"));
}

///
/// @brief Verifies that the help of a definition item, here defs/trigger, gives its description without the section on
///        environment variables.
///
ECF_TEST_CASE(test_help_defs_item_renders_detail_without_env_banner) {
    std::string out = render("defs/trigger");
    // Name banner plus the manifest description.
    ECF_CHECK(contains(out, "trigger"));
    ECF_CHECK(contains(out, "A boolean expression keeping the node from executing"));
    // A definition item is not a CLI command, so it gets no environment-variable footer.
    ECF_CHECK(!contains(out, client_env_banner));
    ECF_CHECK(!contains(out, task_env_banner));
}

///
/// @brief Verifies that the help of defs/persona describes the persona keyword of the definition as the account that
///        runs the job, kill and status commands.
///
ECF_TEST_CASE(test_help_defs_persona_describes_the_keyword) {
    std::string out = render("defs/persona");
    ECF_CHECK(contains(out, "persona"));
    ECF_CHECK(contains(out, "The OS account under which the server runs the job, kill and status commands"));
    ECF_CHECK(!contains(out, "No matching definition item found"));
}

///
/// @brief Verifies that the help of an unknown definition item states so, and lists the definition items.
///
ECF_TEST_CASE(test_help_defs_unknown_falls_back_to_definition_item_list) {
    // Falls back to the definition-item list (not the command list), since that is what the
    // user was actually asking about.
    std::string out = render("defs/no-such-item");
    ECF_CHECK(contains(out, "No matching definition item found"));
    ECF_CHECK(contains(out, "trigger"));
}

///
/// @brief Verifies that the help without a topic mentions the definition topics and lists the definition items.
///
ECF_TEST_CASE(test_bare_help_mentions_definition_topic_and_lists_items) {
    std::string out = render("");
    ECF_CHECK(contains(out, "--help=definition"));
    ECF_CHECK(contains(out, "--help=defs/<item>"));
    ECF_CHECK(contains(out, "Definition:"));
    ECF_CHECK(contains(out, "trigger"));
}

///
/// @brief Verifies that a name shared by a command and a definition item, such as event or label, shows the command
///        alone and the item with the defs/ prefix.
///
ECF_TEST_CASE(test_defs_prefix_never_collides_with_a_same_named_command) {
    // event/label/meter/queue/complete are both task commands and definition-item attribute
    // names. A bare render(name) must keep showing the command (unchanged), while
    // render("defs/" + name) must reach the attribute -- exercising, through the full CLI
    // rendering path, the same collision-safety guarantee HelpCatalog's own test covers at the
    // manifest-lookup level.
    struct Case
    {
        std::string name;
        std::string attribute_fingerprint;
    };
    const std::vector<Case> cases = {
        {"event", "event's initial value is true"},
        {"label", "Double-quoted initial text"},
        {"meter", "GUI display hint"},
        {"queue", "lighter-weight alternative to repeat"},
        {"complete", "AND-continuation"},
    };

    for (const auto& c : cases) {
        std::string command_out = render(c.name);
        ECF_CHECKM(contains(command_out, "Argument(s):"), {c.name, ": expected the command's help"});
        ECF_CHECKM(!contains(command_out, c.attribute_fingerprint),
                   {c.name, ": command help unexpectedly contains attribute-only text"});

        std::string attribute_out = render("defs/" + c.name);
        ECF_CHECKM(contains(attribute_out, c.attribute_fingerprint), {c.name, ": expected the attribute's detail"});
        ECF_CHECKM(!contains(attribute_out, "Argument(s):"),
                   {c.name, ": attribute detail unexpectedly contains the command's Argument(s) block"});
    }

    // "task" is both a topic (list task commands) and a definition-item node type.
    ECF_CHECK(contains(render("task"), "Ecflow task client commands:"));
    ECF_CHECK(contains(render("defs/task"), "A leaf node in the node hierarchy."));
}

///
/// @brief Verifies that the help of a command gives the roles it requires, before the environment variables, and that
///        an option has none.
///
ECF_TEST_CASE(test_command_help_shows_the_roles_required) {
    // the help of each command states the roles it requires, before the environment banner
    std::string suspend = render("suspend");
    const auto roles    = suspend.find("Roles required, when the server uses Permissions attributes:");
    ECF_REQUIRE(roles != std::string::npos);
    ECF_CHECK(contains(suspend, "    x at each node addressed"));
    ECF_CHECK(roles < suspend.find(client_env_banner));

    std::string permissions = render("permissions");
    ECF_CHECK(contains(permissions, "    read, effective: r at each node addressed"));
    ECF_CHECK(contains(permissions, "    create, update, delete: p at each node addressed"));

    ECF_CHECK(contains(render("abort"), "    none (task requests are never subject to the authorisation of users)"));

    // Options have no roles
    ECF_CHECK(!contains(render("host"), "Roles required"));
}

///
/// @brief Verifies that every command registered by the client is documented in the help manifest, with its roles.
///
ECF_TEST_CASE(test_every_registered_command_documents_its_roles) {
    // Every command the client registers has its roles in the manifest
    boost::program_options::options_description desc("Client options");
    CtsCmdRegistry registry;
    registry.addAllOptions(desc);
    for (const auto& option : desc.options()) {
        const std::string& name = option->long_name();
        ECF_TEST_CONTEXT("command " << name) {
            // Options are not commands: those of the manifest (e.g. --remove of --complete), and the modifiers that
            // their command documents (--fmt of --permissions, --evaluate of --query)
            if (ecf::HelpCatalog::find_option(name) || name == "fmt" || name == "evaluate") {
                continue;
            }
            ECF_CHECK(ecf::HelpCatalog::find_command(name) != nullptr);
            ECF_CHECK(ecf::HelpCatalog::roles_for(name).has_value());
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
