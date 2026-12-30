// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ecflow/core/CheckPt.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/cfg/ServerCatalogue.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::cfg::ConfigurationError;
using ecf::cfg::InvalidValue;
using ecf::cfg::Key;
using ecf::cfg::Names;
using ecf::cfg::server_catalogue;
using ecf::cfg::Type;
using ecf::cfg::Value;

namespace {

///
/// @brief Creates a value holding the given alternative.
///
/// @tparam T The alternative of Value
/// @param[in] value The value
/// @return The value.
///
template <typename T>
Value value_of(T value) {
    return Value(std::in_place_type<T>, std::move(value));
}

///
/// @brief Describes a setting expected in the server catalogue.
///
struct Expected
{
    std::string key;
    Type type;
    std::optional<Value> default_value;
    Names names;
};

///
/// @brief Lists every input of the server, as available in develop.
///
/// @return The expected settings.
///
std::vector<Expected> expected_settings() {
    auto text                    = [](const std::string& v) { return std::optional<Value>(value_of<std::string>(v)); };
    auto integer                 = [](std::int64_t v) { return std::optional<Value>(value_of<std::int64_t>(v)); };
    auto boolean                 = [](bool v) { return std::optional<Value>(value_of<bool>(v)); };
    auto variable                = [](const std::string& name) { return "ecflow.server.variables@" + name; };
    auto in_file                 = [](const std::string& name) { return "/ecflow/server/variables/" + name; };
    auto in_file_and_environment = [&](const std::string& name) {
        return Names{name, in_file(name), name, std::nullopt};
    };
    auto in_file_only = [&](const std::string& name) { return Names{name, in_file(name), std::nullopt, std::nullopt}; };

    return {
        // server_environment.cfg, overridden by the environment
        {variable("ECF_HOME"), Type::Text, text(Ecf::HOME()), in_file_and_environment("ECF_HOME")},
        {variable("ECF_PORT"),
         Type::Integer,
         integer(Ecf::PORT()),
         Names{"ECF_PORT", in_file("ECF_PORT"), "ECF_PORT", "port"}},
        {variable("ECF_CHECK"), Type::Text, text(Ecf::CHECKPT()), in_file_and_environment("ECF_CHECK")},
        {variable("ECF_CHECKOLD"), Type::Text, text(Ecf::BACKUP_CHECKPT()), in_file_and_environment("ECF_CHECKOLD")},
        {variable("ECF_CHECKINTERVAL"),
         Type::Integer,
         integer(ecf::CheckPt::default_interval()),
         in_file_and_environment("ECF_CHECKINTERVAL")},
        {variable("ECF_LOG"), Type::Text, text(Ecf::LOG_FILE()), in_file_and_environment("ECF_LOG")},
        {variable("ECF_LISTS"),
         Type::Text,
         text(ecf::string_constants::white_list_file),
         in_file_and_environment("ECF_LISTS")},
        {variable("ECF_PASSWD"), Type::Text, text(Ecf::PASSWD_FILE()), in_file_and_environment("ECF_PASSWD")},
        {variable("ECF_CUSTOM_PASSWD"),
         Type::Text,
         text(Ecf::CUSTOM_PASSWD_FILE()),
         in_file_and_environment("ECF_CUSTOM_PASSWD")},
        {variable("ECF_TASK_THRESHOLD"),
         Type::Integer,
         integer(Ecf::TASK_THRESHOLD()),
         in_file_and_environment("ECF_TASK_THRESHOLD")},
        {variable("ECF_PRUNE_NODE_LOG"),
         Type::Integer,
         integer(Ecf::PRUNE_NODE_LOG()),
         in_file_and_environment("ECF_PRUNE_NODE_LOG")},
        // server_environment.cfg only, possibly overridden by the command line
        {variable("ECF_INTERVAL"),
         Type::Integer,
         integer(Ecf::SUBMIT_INTERVAL()),
         Names{"ECF_INTERVAL", in_file("ECF_INTERVAL"), std::nullopt, "ecfinterval"}},
        {variable("ECF_CHECKMODE"), Type::Text, text(Ecf::CHECK_MODE()), in_file_only("ECF_CHECKMODE")},
        {variable("ECF_JOB_CMD"), Type::Text, text(Ecf::JOB_CMD()), in_file_only("ECF_JOB_CMD")},
        {variable("ECF_KILL_CMD"), Type::Text, text(Ecf::KILL_CMD()), in_file_only("ECF_KILL_CMD")},
        {variable("ECF_STATUS_CMD"), Type::Text, text(Ecf::STATUS_CMD()), in_file_only("ECF_STATUS_CMD")},
        {variable("ECF_CHECK_CMD"), Type::Text, text(Ecf::CHECK_CMD()), in_file_only("ECF_CHECK_CMD")},
        {variable("ECF_URL_CMD"), Type::Text, text(Ecf::URL_CMD()), in_file_only("ECF_URL_CMD")},
        {variable("ECF_URL_BASE"), Type::Text, text(Ecf::URL_BASE()), in_file_only("ECF_URL_BASE")},
        {variable("ECF_URL"), Type::Text, text(Ecf::URL()), in_file_only("ECF_URL")},
        {variable("ECF_MICRODEF"), Type::Text, text(Ecf::MICRO()), in_file_only("ECF_MICRODEF")},
        // Environment only, possibly overridden by the command line
        {variable("ECF_SSL"),
         Type::Text,
         std::nullopt,
         Names{std::nullopt, in_file("ECF_SSL"), "ECF_SSL", std::nullopt}},
        {variable("ECF_DEBUG_SERVER"),
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, in_file("ECF_DEBUG_SERVER"), "ECF_DEBUG_SERVER", "debug"}},
        // Configuration file only
        {variable("ECF_HOST"),
         Type::Text,
         std::nullopt,
         Names{std::nullopt, in_file("ECF_HOST"), std::nullopt, std::nullopt}},
        // Command line only
        {"ecflow.server.http",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/http", std::nullopt, "http"}},
        {"ecflow.server.ipv6",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/ipv6", std::nullopt, "v6"}},
        {"ecflow.server.ssl",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/ssl", std::nullopt, "ssl"}},
        {"ecflow.server.job_generation",
         Type::Boolean,
         boolean(true),
         Names{std::nullopt, "/ecflow/server/job_generation", std::nullopt, "dis_job_gen"}},
        // Configuration file only
        {"ecflow.server.log.commands.enabled",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/log/commands/enabled", std::nullopt, std::nullopt}},
        {"ecflow.server.persona.enabled",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/persona/enabled", std::nullopt, std::nullopt}},
        {"ecflow.server.persona.default",
         Type::Text,
         std::nullopt,
         Names{std::nullopt, "/ecflow/server/persona/default", std::nullopt, std::nullopt}},
        {"ecflow.server.whitelist.ignore",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/whitelist/ignore", std::nullopt, std::nullopt}},
        {"ecflow.server.authorisation.audit_only",
         Type::Boolean,
         boolean(false),
         Names{std::nullopt, "/ecflow/server/authorisation/audit_only", std::nullopt, std::nullopt}},
        {"ecflow.server.limits.request_size",
         Type::Integer,
         integer(0),
         Names{std::nullopt, "/ecflow/server/limits/request_size", std::nullopt, std::nullopt}},
        {"ecflow.server.limits.permissions_entries",
         Type::Integer,
         integer(0),
         Names{std::nullopt, "/ecflow/server/limits/permissions_entries", std::nullopt, std::nullopt}},
        {"ecflow.server.limits.handles_per_user",
         Type::Integer,
         integer(0),
         Names{std::nullopt, "/ecflow/server/limits/handles_per_user", std::nullopt, std::nullopt}},
        {"ecflow.server.permissions",
         Type::Json,
         std::nullopt,
         Names{std::nullopt, "/ecflow/server/permissions", std::nullopt, std::nullopt}},
    };
}

///
/// @brief Checks that parsing the given text for the given key throws a ConfigurationError naming the key.
///
/// @param[in] key The key
/// @param[in] text The text
///
void check_refused(const std::string& key, const std::string& text) {
    ECF_TEST_CONTEXT("key: " << key << ", text: '" << text << "'") {
        ECF_CHECK_EXCEPTION(
            (void)server_catalogue().parse(Key(key), text), ConfigurationError, [&](const ConfigurationError& e) {
                return std::string(e.what()).find(key) != std::string::npos;
            });
    }
}

///
/// @brief Checks that parsing the given text for the given key gives the expected value.
///
/// @param[in] key The key
/// @param[in] text The text
/// @param[in] expected The expected value
///
void check_accepted(const std::string& key, const std::string& text, const Value& expected) {
    ECF_TEST_CONTEXT("key: " << key << ", text: '" << text << "'") {
        ECF_CHECK(server_catalogue().parse(Key(key), text) == expected);
    }
}

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CfgServerCatalogue)

///
/// @brief Verifies that the server catalogue holds exactly the expected settings, each with its type, default value and
///        name in every source.
///
ECF_TEST_CASE(test_server_catalogue_describes_every_input) {
    const auto& catalogue = server_catalogue();
    const auto expected   = expected_settings();
    ECF_CHECK_EQUAL(catalogue.settings().size(), expected.size());

    for (const auto& e : expected) {
        ECF_TEST_CONTEXT("key: " << e.key) {
            const auto* setting = catalogue.find(Key(e.key));
            ECF_REQUIRE(setting);
            ECF_CHECK(setting->type() == e.type);
            ECF_CHECK(setting->default_value() == e.default_value);
            ECF_CHECK(setting->names().env_cfg == e.names.env_cfg);
            ECF_CHECK(setting->names().ecf_cfg == e.names.ecf_cfg);
            ECF_CHECK(setting->names().env == e.names.env);
            ECF_CHECK(setting->names().cli == e.names.cli);
        }
    }
}

///
/// @brief Verifies that names are unique within each configuration source, that 21 settings have names in
///        server_environment.cfg and that every setting has a JSON path.
///
ECF_TEST_CASE(test_server_catalogue_names_each_input_once_per_origin) {
    std::vector<std::string> env_cfg, ecf_cfg, env, cli;
    for (const auto& setting : server_catalogue().settings()) {
        if (setting.names().env_cfg) {
            env_cfg.push_back(*setting.names().env_cfg);
        }
        if (setting.names().ecf_cfg) {
            ecf_cfg.push_back(*setting.names().ecf_cfg);
        }
        if (setting.names().env) {
            env.push_back(*setting.names().env);
        }
        if (setting.names().cli) {
            cli.push_back(*setting.names().cli);
        }
    }
    for (auto* names : {&env_cfg, &ecf_cfg, &env, &cli}) {
        std::sort(names->begin(), names->end());
        ECF_CHECK(std::adjacent_find(names->begin(), names->end()) == names->end());
    }
    // The 21 settings accepted in server_environment.cfg
    ECF_CHECK_EQUAL(env_cfg.size(), 21U);
    // Every setting can be set in <host>.<port>.ecf.cfg (R10)
    ECF_CHECK_EQUAL(ecf_cfg.size(), server_catalogue().settings().size());
}

///
/// @brief Verifies the ports accepted, and that every refused text is given the same reason, naming these ports.
///
ECF_TEST_CASE(test_server_catalogue_port) {
    const auto& catalogue = server_catalogue();
    const Key port("ecflow.server.variables@ECF_PORT");
    for (const std::int64_t accepted : {80, 443, 1024, 3141, 49151}) {
        check_accepted(port.key(), std::to_string(accepted), value_of(accepted));
    }
    for (const std::string refused : {"",
                                      "abc",
                                      "8080x",
                                      "+8080",
                                      " 8080",
                                      "8080 ",
                                      "-1",
                                      "0",
                                      "79",
                                      "81",
                                      "442",
                                      "444",
                                      "1023",
                                      "49152",
                                      "65536",
                                      "99999999999999999999"}) {
        ECF_TEST_CONTEXT("text: '" << refused << "'") {
            ECF_CHECK_EXCEPTION((void)catalogue.parse(port, refused), InvalidValue, [&](const InvalidValue& e) {
                ECF_CHECK_EQUAL(e.value(), "'" + refused + "'");
                ECF_CHECK_EQUAL(e.reason(), "expected 80, 443 or a value in [1024, 49151]");
                return true;
            });
        }
    }
}

///
/// @brief Verifies the smallest and largest values accepted by the integer settings of the server, such as ECF_INTERVAL
///        from 1 to 60.
///
ECF_TEST_CASE(test_server_catalogue_integer_ranges) {
    const std::string interval = "ecflow.server.variables@ECF_INTERVAL";
    check_accepted(interval, "1", value_of<std::int64_t>(1));
    check_accepted(interval, "60", value_of<std::int64_t>(60));
    check_refused(interval, "0");
    check_refused(interval, "61");

    // The server holds the following integers as int
    for (const std::string key :
         {"ecflow.server.variables@ECF_CHECKINTERVAL", "ecflow.server.variables@ECF_TASK_THRESHOLD"}) {
        check_accepted(key, "1", value_of<std::int64_t>(1));
        check_accepted(key, "2147483647", value_of<std::int64_t>(2147483647));
        check_refused(key, "0");
        check_refused(key, "-1");
        check_refused(key, "2147483648");
    }

    const std::string prune = "ecflow.server.variables@ECF_PRUNE_NODE_LOG";
    check_accepted(prune, "0", value_of<std::int64_t>(0));
    check_accepted(prune, "2147483647", value_of<std::int64_t>(2147483647));
    check_refused(prune, "-1");
    check_refused(prune, "2147483648");

    // The limits on the inputs: 0 for no limit
    for (const std::string key : {"ecflow.server.limits.request_size",
                                  "ecflow.server.limits.permissions_entries",
                                  "ecflow.server.limits.handles_per_user"}) {
        check_accepted(key, "0", value_of<std::int64_t>(0));
        check_accepted(key, "2147483647", value_of<std::int64_t>(2147483647));
        check_refused(key, "-1");
        check_refused(key, "2147483648");
    }
}

///
/// @brief Verifies that ECF_CHECKMODE accepts only CHECK_NEVER, CHECK_ON_TIME and CHECK_ALWAYS, in upper case.
///
ECF_TEST_CASE(test_server_catalogue_check_mode) {
    const std::string mode = "ecflow.server.variables@ECF_CHECKMODE";
    for (const std::string value : {"CHECK_NEVER", "CHECK_ON_TIME", "CHECK_ALWAYS"}) {
        check_accepted(mode, value, value_of(value));
    }
    for (const std::string value : {"", "check_never", "NEVER"}) {
        check_refused(mode, value);
    }
}

///
/// @brief Verifies that every text setting of the server, except ECF_SSL, refuses an empty text.
///
ECF_TEST_CASE(test_server_catalogue_refuses_empty_text) {
    // Every text setting, except ECF_SSL, is required to be non-empty; ECF_SSL depends on the build, and is
    // verified by test_server_catalogue_ssl_requires_support
    for (const auto& setting : server_catalogue().settings()) {
        if (setting.type() != Type::Text || setting.key() == Key("ecflow.server.variables@ECF_SSL")) {
            continue;
        }
        check_refused(setting.key().key(), "");
    }
}

///
/// @brief Verifies that ECF_DEBUG_SERVER is enabled regardless of its text and that switches with empty values enable
///        HTTP and IPv6 or disable job generation.
///
ECF_TEST_CASE(test_server_catalogue_switches) {
    // ECF_DEBUG_SERVER enables debug when defined, whatever its text
    for (const std::string text : {"", "0", "false", "1"}) {
        check_accepted("ecflow.server.variables@ECF_DEBUG_SERVER", text, value_of(true));
    }
    // Command-line switches take no text: their presence decides the value
    check_accepted("ecflow.server.http", "", value_of(true));
    check_accepted("ecflow.server.ipv6", "", value_of(true));
    check_accepted("ecflow.server.job_generation", "", value_of(false));
}

///
/// @brief Verifies that the setting that logs commands accepts only the texts true and false.
///
ECF_TEST_CASE(test_server_catalogue_log_commands) {
    const std::string key = "ecflow.server.log.commands.enabled";
    check_accepted(key, "true", value_of(true));
    check_accepted(key, "false", value_of(false));
    for (const std::string text : {"", "1", "yes", "True"}) {
        check_refused(key, text);
    }
}

///
/// @brief The setting enabling Personas is a boolean of the configuration file only, disabled by default (R-CFG-0370,
///        R-CFG-0380, D28).
///
ECF_TEST_CASE(test_server_catalogue_persona) {
    const std::string key = "ecflow.server.persona.enabled";
    check_accepted(key, "true", value_of(true));
    check_accepted(key, "false", value_of(false));
    for (const std::string text : {"", "1", "yes", "True"}) {
        check_refused(key, text);
    }

    // The default Persona: any non-empty text here, its syntax checked by the server (R-CFG-1110, R-CFG-1130)
    check_accepted("ecflow.server.persona.default", "ecflow-default", value_of(std::string("ecflow-default")));
    check_refused("ecflow.server.persona.default", "");
}

///
/// @brief Verifies that a server built with SSL accepts any text for ECF_SSL, and that a server built without SSL
///        refuses every request for SSL.
///
ECF_TEST_CASE(test_server_catalogue_ssl_requires_support) {
#ifdef ECF_OPENSSL
    check_accepted("ecflow.server.ssl", "", value_of(true));
    for (const std::string text : {"", "1", "host.port"}) {
        check_accepted("ecflow.server.variables@ECF_SSL", text, value_of(text));
    }
#else
    // A server built without SSL support refuses any request for SSL
    check_refused("ecflow.server.ssl", "");
    for (const std::string text : {"", "1", "host.port"}) {
        check_refused("ecflow.server.variables@ECF_SSL", text);
    }
    server_catalogue().find(Key("ecflow.server.ssl"))->check(value_of(false));
#endif
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
