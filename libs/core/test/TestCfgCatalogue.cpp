// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ecflow/core/cfg/Catalogue.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::cfg::Catalogue;
using ecf::cfg::ConfigurationError;
using ecf::cfg::InvalidValue;
using ecf::cfg::Key;
using ecf::cfg::Names;
using ecf::cfg::Setting;
using ecf::cfg::Type;
using ecf::cfg::Value;

namespace checks = ecf::cfg::checks;

namespace {

///
/// @brief Checks that the given callable throws a ConfigurationError whose message contains the given fragment.
///
/// @tparam F Callable taking no arguments
/// @param[in] f The callable expected to throw
/// @param[in] fragment Text expected in the message of the error
///
template <typename F>
void check_error(F f, const std::string& fragment) {
    ECF_CHECK_EXCEPTION(f(), ConfigurationError, [&](const ConfigurationError& e) {
        const std::string message = e.what();
        ECF_TEST_INFO("message: " << message);
        return message.find(fragment) != std::string::npos;
    });
}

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

const Key port_key("ecflow.server.variables@ECF_PORT");

///
/// @brief Creates a setting resembling the port of the server.
///
/// @return The setting: an integer in [1024, 49150], defaulting to 3141, with a name in every source.
///
Setting port_setting() {
    return Setting(port_key,
                   Type::Integer,
                   value_of<std::int64_t>(3141),
                   Names{"ECF_PORT", "/ecflow/server/variables/ECF_PORT", "ECF_PORT", "port"},
                   checks::range(1024, 49150));
}

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CfgCatalogue)

//
// Setting
//

///
/// @brief Verifies that a setting keeps the key, type, default value and name in each source that it was created with.
///
ECF_TEST_CASE(test_setting_describes_an_input) {
    const auto setting = port_setting();
    ECF_CHECK(setting.key() == port_key);
    ECF_CHECK(setting.type() == Type::Integer);
    ECF_REQUIRE(setting.default_value().has_value());
    ECF_CHECK(*setting.default_value() == value_of<std::int64_t>(3141));
    ECF_CHECK(setting.names().env_cfg == std::optional<std::string>("ECF_PORT"));
    ECF_CHECK(setting.names().ecf_cfg == std::optional<std::string>("/ecflow/server/variables/ECF_PORT"));
    ECF_CHECK(setting.names().env == std::optional<std::string>("ECF_PORT"));
    ECF_CHECK(setting.names().cli == std::optional<std::string>("port"));
}

///
/// @brief Verifies that a setting can be created without a default value and without a name in any source.
///
ECF_TEST_CASE(test_setting_without_default_or_names) {
    const Setting setting(Key("ecflow.server.http"), Type::Boolean, std::nullopt, Names{});
    ECF_CHECK(!setting.default_value().has_value());
    ECF_CHECK(!setting.names().env_cfg.has_value());
    ECF_CHECK(!setting.names().ecf_cfg.has_value());
    ECF_CHECK(!setting.names().env.has_value());
    ECF_CHECK(!setting.names().cli.has_value());
}

///
/// @brief Verifies that a setting cannot be created with a default value of another type, or with one that fails its
///        check.
///
ECF_TEST_CASE(test_setting_refuses_invalid_default) {
    // The default must hold the type of the setting, and pass its check
    check_error([] { Setting(port_key, Type::Integer, value_of<std::string>("3141"), Names{}); }, "ECF_PORT");
    check_error(
        [] { Setting(port_key, Type::Integer, value_of<std::int64_t>(80), Names{}, checks::range(1024, 49150)); },
        "ECF_PORT");
}

//
// Parsing text
//

///
/// @brief Verifies that positive, negative, zero and the largest 64-bit integers are parsed from text.
///
ECF_TEST_CASE(test_parse_integer) {
    const auto setting = Setting(port_key, Type::Integer, std::nullopt, Names{});
    ECF_CHECK(setting.parse("3141") == value_of<std::int64_t>(3141));
    ECF_CHECK(setting.parse("-5") == value_of<std::int64_t>(-5));
    ECF_CHECK(setting.parse("0") == value_of<std::int64_t>(0));
    ECF_CHECK(setting.parse("9223372036854775807") == value_of<std::int64_t>(INT64_MAX));
}

///
/// @brief Verifies that an integer setting refuses text with spaces, a plus sign, trailing characters, another
///        notation, or a value out of range.
///
ECF_TEST_CASE(test_parse_integer_refuses_ambiguous_text) {
    const auto setting = Setting(port_key, Type::Integer, std::nullopt, Names{});
    for (const std::string text :
         {"", " 3141", "3141 ", "3141x", "+3141", "0x10", "3.0", "1e3", "9223372036854775808", "-"}) {
        ECF_TEST_CONTEXT("text: '" << text << "'") {
            check_error([&] { (void)setting.parse(text); }, "ECF_PORT");
        }
    }
}

///
/// @brief Verifies that a boolean setting accepts only the exact texts true and false, and refuses any other spelling.
///
ECF_TEST_CASE(test_parse_boolean) {
    const auto setting = Setting(Key("ecflow.server.http"), Type::Boolean, std::nullopt, Names{});
    ECF_CHECK(setting.parse("true") == value_of(true));
    ECF_CHECK(setting.parse("false") == value_of(false));
    for (const std::string text : {"", "1", "0", "yes", "True", "FALSE", " true"}) {
        ECF_TEST_CONTEXT("text: '" << text << "'") {
            check_error([&] { (void)setting.parse(text); }, "ecflow.server.http");
        }
    }
}

///
/// @brief Verifies that a text setting keeps its text unchanged, including empty text, spaces, and text resembling a
///        number or a boolean.
///
ECF_TEST_CASE(test_parse_text_keeps_the_text) {
    const auto setting = Setting(Key("ecflow.server.variables@ECF_MICRODEF"), Type::Text, std::nullopt, Names{});
    for (const std::string text : {"%", "", " spaced ", "3141", "true"}) {
        ECF_TEST_CONTEXT("text: '" << text << "'") {
            ECF_CHECK(setting.parse(text) == value_of<std::string>(text));
        }
    }
}

///
/// @brief Verifies that a setting with its own parsing rule uses that rule for every text, instead of the rule of its
///        type.
///
ECF_TEST_CASE(test_parse_with_custom_rule) {
    // e.g. an environment variable whose mere presence enables an option, whatever its text
    const auto setting = Setting(Key("ecflow.server.variables@ECF_DEBUG_SERVER"),
                                 Type::Boolean,
                                 value_of(false),
                                 Names{std::nullopt, std::nullopt, "ECF_DEBUG_SERVER", "debug"},
                                 {},
                                 [](std::string_view) { return Value(true); });
    for (const std::string text : {"", "0", "false", "anything"}) {
        ECF_TEST_CONTEXT("text: '" << text << "'") {
            ECF_CHECK(setting.parse(text) == value_of(true));
        }
    }
}

///
/// @brief Verifies that parsing the text of a setting also applies its check, so that a port below the range is
///        refused.
///
ECF_TEST_CASE(test_parse_applies_the_check) {
    const auto setting = port_setting();
    ECF_CHECK(setting.parse("1024") == value_of<std::int64_t>(1024));
    check_error([&] { (void)setting.parse("80"); }, "ECF_PORT");
}

//
// Checking values
//

///
/// @brief Verifies that an integer setting refuses a value holding a text or a boolean.
///
ECF_TEST_CASE(test_check_refuses_value_of_another_type) {
    const auto setting = port_setting();
    setting.check(value_of<std::int64_t>(3141));
    check_error([&] { setting.check(value_of<std::string>("3141")); }, "ECF_PORT");
    check_error([&] { setting.check(value_of(true)); }, "ECF_PORT");
}

///
/// @brief Verifies that a range check accepts both of its limits and the values between, and names the range when it
///        refuses a value.
///
ECF_TEST_CASE(test_check_range) {
    const auto setting = port_setting();
    for (const std::int64_t value : {1024, 3141, 49150}) {
        setting.check(value_of(value));
    }
    for (const std::int64_t value : {1023, 49151, 0, -1}) {
        ECF_TEST_CONTEXT("value: " << value) {
            check_error([&] { setting.check(value_of(value)); }, "[1024, 49150]");
        }
    }
}

///
/// @brief Verifies that a listening port is accepted only if it is 80, 443 or in the range 1024 to 49151.
///
ECF_TEST_CASE(test_check_listening_port) {
    const auto check = checks::listening_port();
    for (const std::int64_t value : {80, 443, 1024, 3141, 49151}) {
        ECF_TEST_CONTEXT("value: " << value) {
            ECF_CHECK(!check(value_of(value)));
        }
    }
    for (const std::int64_t value : {-1, 0, 79, 81, 442, 444, 1023, 49152, 65536, 65616}) {
        ECF_TEST_CONTEXT("value: " << value) {
            ECF_CHECK_EQUAL(check(value_of(value)).value_or("accepted"), checks::listening_port_expected);
        }
    }
}

///
/// @brief Verifies that the text of an origin gives a checked value, or a refusal that names the origin.
///
ECF_TEST_CASE(test_parse_from) {
    const Setting port(Key("ecflow.test.port"),
                       Type::Integer,
                       std::nullopt,
                       {},
                       checks::listening_port(),
                       {},
                       std::string(checks::listening_port_expected));
    ECF_CHECK_EQUAL(std::get<std::int64_t>(ecf::cfg::parse_from(port, "443", "--port")), 443);
    for (const std::string text : {"", "x", "0"}) {
        std::string message = "(no error)";
        try {
            (void)ecf::cfg::parse_from(port, text, "--port");
        }
        catch (const ConfigurationError& e) {
            message = e.what();
        }
        ECF_CHECK_EQUAL(message, "--port: invalid value '" + text + "': expected 80, 443 or a value in [1024, 49151]");
    }
}

///
/// @brief Verifies which texts are written as an integer, whatever their size.
///
ECF_TEST_CASE(test_is_integer) {
    for (const std::string text : {"0", "80", "-1", "+8080", "99999999999999999999"}) {
        ECF_CHECKM(ecf::cfg::is_integer(text), text);
    }
    for (const std::string text : {"", "-", "+", "--1", "8080x", "x", " 80", "80 ", "8.0", "0x50"}) {
        ECF_CHECKM(!ecf::cfg::is_integer(text), {"'", text, "'"});
    }
}

///
/// @brief Verifies that a setting that states what it expects gives this reason for every refusal.
///
ECF_TEST_CASE(test_setting_states_what_it_expects) {
    const std::string expected = "expected an even value";
    const Setting setting(port_key, Type::Integer, std::nullopt, Names{}, checks::range(2, 2), {}, expected);
    ECF_CHECK_EQUAL(setting.expected(), expected);
    ECF_CHECK_EQUAL(port_setting().expected(), "");

    auto refused = [&](auto refuse) {
        try {
            refuse();
        }
        catch (const InvalidValue& e) {
            return e.value() + ": " + e.reason();
        }
        return std::string("accepted");
    };
    for (const std::string text : {"", "two", "3"}) {
        ECF_CHECK_EQUAL(refused([&] { (void)setting.parse(text); }), "'" + text + "': " + expected);
    }
    ECF_CHECK_EQUAL(refused([&] { setting.check(value_of<std::int64_t>(3)); }), "3: " + expected);
    ECF_CHECK_EQUAL(refused([&] { setting.check(value_of(true)); }), "true: " + expected);
    ECF_CHECK_EQUAL(refused([&] { (void)setting.parse("2"); }), "accepted");
}

///
/// @brief Verifies that a check for a minimum accepts the minimum and larger values, and names the minimum when it
///        refuses a smaller value.
///
ECF_TEST_CASE(test_check_at_least) {
    const Setting setting(
        Key("ecflow.server.variables@ECF_PRUNE_NODE_LOG"), Type::Integer, std::nullopt, Names{}, checks::at_least(0));
    setting.check(value_of<std::int64_t>(0));
    setting.check(value_of<std::int64_t>(180));
    check_error([&] { setting.check(value_of<std::int64_t>(-1)); }, "at least 0");
}

///
/// @brief Verifies that the check for non-empty text accepts any text but the empty one.
///
ECF_TEST_CASE(test_check_non_empty) {
    const Setting setting(
        Key("ecflow.server.variables@ECF_JOB_CMD"), Type::Text, std::nullopt, Names{}, checks::non_empty());
    setting.check(value_of<std::string>("%ECF_JOB%"));
    check_error([&] { setting.check(value_of<std::string>("")); }, "empty");
}

///
/// @brief Verifies that a check for a set of texts requires an exact match, and lists the accepted texts when it
///        refuses a value.
///
ECF_TEST_CASE(test_check_one_of) {
    const Setting setting(Key("ecflow.server.variables@ECF_CHECKMODE"),
                          Type::Text,
                          std::nullopt,
                          Names{},
                          checks::one_of({"CHECK_NEVER", "CHECK_ON_TIME", "CHECK_ALWAYS"}));
    for (const std::string value : {"CHECK_NEVER", "CHECK_ON_TIME", "CHECK_ALWAYS"}) {
        setting.check(value_of(value));
    }
    for (const std::string value : {"", "check_never", "CHECK_ON_TIME ", "NEVER"}) {
        ECF_TEST_CONTEXT("value: '" << value << "'") {
            check_error([&] { setting.check(value_of(value)); }, "CHECK_NEVER, CHECK_ON_TIME, CHECK_ALWAYS");
        }
    }
}

///
/// @brief Verifies that an unsupported feature refuses, with the given reason, any value but false, while a supported
///        feature accepts every value.
///
ECF_TEST_CASE(test_check_only_when_supported) {
    const auto reason = std::string("this server was built without SSL support");

    // A supported feature accepts every value
    const Setting supported(
        Key("ecflow.server.ssl"), Type::Boolean, value_of(false), Names{}, checks::only_when_supported(true, reason));
    supported.check(value_of(true));
    supported.check(value_of(false));

    // An unsupported feature accepts only false, i.e. not requested
    const Setting option(
        Key("ecflow.server.ssl"), Type::Boolean, value_of(false), Names{}, checks::only_when_supported(false, reason));
    option.check(value_of(false));
    check_error([&] { option.check(value_of(true)); }, reason);

    const Setting variable(Key("ecflow.server.variables@ECF_SSL"),
                           Type::Text,
                           std::nullopt,
                           Names{},
                           checks::only_when_supported(false, reason));
    for (const std::string value : {"", "1", "host.port"}) {
        ECF_TEST_CONTEXT("value: '" << value << "'") {
            check_error([&] { variable.check(value_of(value)); }, reason);
        }
    }
}

///
/// @brief Verifies that parsing errors identify the setting and quote the input, while validation errors show the typed
///        value, and that both give the reason for refusal.
///
ECF_TEST_CASE(test_refusals_carry_their_parts) {
    const auto setting = port_setting();
    auto refusal       = [](auto f) -> InvalidValue {
        try {
            f();
        }
        catch (const InvalidValue& e) {
            return e;
        }
        ECF_FAIL("expected InvalidValue");
        return InvalidValue(Key("none"), "", "");
    };

    // Parsing shows the text as given, in single quotes
    const auto malformed = refusal([&] { (void)setting.parse("3141x"); });
    ECF_CHECK(malformed.key() == port_key);
    ECF_CHECK_EQUAL(malformed.value(), "'3141x'");
    ECF_CHECK_EQUAL(malformed.reason(), "expected an integer");

    const auto out_of_range = refusal([&] { (void)setting.parse("80"); });
    ECF_CHECK_EQUAL(out_of_range.value(), "'80'");
    ECF_CHECK_EQUAL(out_of_range.reason(), "expected a value in [1024, 49150]");
    ECF_CHECK_EQUAL(std::string(out_of_range.what()),
                    "Invalid value '80' for 'ecflow.server.variables@ECF_PORT': expected a value in [1024, 49150]");

    // Checking shows the value
    const auto checked = refusal([&] { setting.check(value_of<std::int64_t>(80)); });
    ECF_CHECK_EQUAL(checked.value(), "80");
    ECF_CHECK_EQUAL(checked.reason(), "expected a value in [1024, 49150]");

    const auto mistyped = refusal([&] { setting.check(value_of<std::string>("3141")); });
    ECF_CHECK_EQUAL(mistyped.value(), "'3141'");
    ECF_CHECK_EQUAL(mistyped.reason(), "expected an integer, not a text");
}

//
// Catalogue
//

///
/// @brief Verifies that a catalogue finds its settings by key, returns nothing for an unknown key, and lists the
///        settings in the order of their keys.
///
ECF_TEST_CASE(test_catalogue_finds_settings_by_key) {
    const Catalogue catalogue(
        {port_setting(), Setting(Key("ecflow.server.http"), Type::Boolean, value_of(false), Names{})});
    ECF_REQUIRE(catalogue.find(port_key));
    ECF_CHECK(catalogue.find(port_key)->type() == Type::Integer);
    ECF_REQUIRE(catalogue.find(Key("ecflow.server.http")));
    ECF_CHECK(catalogue.find(Key("ecflow.server.unknown")) == nullptr);

    std::vector<std::string> keys;
    for (const auto& setting : catalogue.settings()) {
        keys.push_back(setting.key().key());
    }
    // Ordered by key
    const std::vector<std::string> expected{"ecflow.server.http", "ecflow.server.variables@ECF_PORT"};
    ECF_CHECK_EQUAL_COLLECTIONS(keys.begin(), keys.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that a catalogue cannot be created with two settings of the same key.
///
ECF_TEST_CASE(test_catalogue_refuses_duplicate_keys) {
    check_error([] { Catalogue({port_setting(), port_setting()}); }, "ECF_PORT");
}

///
/// @brief Verifies that the path of a key has one segment for each part of the key, whether separated by a dot or by an
///        at sign.
///
ECF_TEST_CASE(test_path_of_key) {
    ECF_CHECK_EQUAL(ecf::cfg::path_of(Key("a")), "/a");
    ECF_CHECK_EQUAL(ecf::cfg::path_of(Key("a.b.c")), "/a/b/c");
    ECF_CHECK_EQUAL(ecf::cfg::path_of(Key("a.b@c")), "/a/b/c");
    ECF_CHECK_EQUAL(ecf::cfg::path_of(Key("ecflow.server.variables@ECF_PORT")), "/ecflow/server/variables/ECF_PORT");
}

///
/// @brief Verifies that a setting cannot be created with a name in the JSON configuration file that differs from the
///        path of its key.
///
ECF_TEST_CASE(test_setting_refuses_name_in_file_other_than_its_path) {
    // The name in <host>.<port>.ecf.cfg is the path designated by the key
    for (const std::string name : {"/ecflow/server/variables/ECF_HOME",
                                   "ecflow/server/variables/ECF_PORT",
                                   "/ecflow/server/variables/ecf_port",
                                   "/ecflow/server/variables@ECF_PORT",
                                   "ecflow.server.variables@ECF_PORT",
                                   ""}) {
        ECF_TEST_CONTEXT("name: '" << name << "'") {
            const Names names{std::nullopt, name, std::nullopt, std::nullopt};
            check_error([&] { Setting(port_key, Type::Integer, std::nullopt, names); },
                        "/ecflow/server/variables/ECF_PORT");
        }
    }
}

///
/// @brief Verifies that a catalogue refuses two keys that designate the same place or places inside each other, and
///        accepts keys that only share a prefix.
///
ECF_TEST_CASE(test_catalogue_refuses_ambiguous_keys) {
    auto boolean = [](const std::string& key) { return Setting(Key(key), Type::Boolean, std::nullopt, Names{}); };

    // The same place
    check_error([&] { Catalogue({boolean("a.b.c"), boolean("a.b@c")}); }, "'a.b.c' and 'a.b@c'");
    // A place inside another
    check_error([&] { Catalogue({boolean("a.b"), boolean("a.b.c")}); }, "'a.b' and 'a.b.c'");
    check_error([&] { Catalogue({boolean("a.b"), boolean("a.b@c")}); }, "'a.b' and 'a.b@c'");
    check_error([&] { Catalogue({boolean("a@b"), boolean("a.b.c")}); }, "'a@b' and 'a.b.c'");
    check_error([&] { Catalogue({boolean("a.b"), boolean("a.b_c"), boolean("a.b.c.d")}); }, "'a.b' and 'a.b.c.d'");

    // Places side by side are accepted
    const Catalogue catalogue({boolean("a.b"), boolean("a.bc"), boolean("a.b_c"), boolean("a.c@b"), boolean("a@bd")});
    ECF_CHECK_EQUAL(catalogue.settings().size(), 5U);
}

///
/// @brief Verifies that the layer of defaults holds only the settings of the catalogue that have a default value.
///
ECF_TEST_CASE(test_defaults_layer) {
    // Only the settings with a default are in the layer
    const Catalogue catalogue(
        {port_setting(), Setting(Key("ecflow.server.http"), Type::Boolean, std::nullopt, Names{})});
    const auto layer = ecf::cfg::defaults_layer(catalogue);
    ECF_CHECK_EQUAL(layer.name, std::string(ecf::cfg::layers::defaults));
    ECF_REQUIRE_EQUAL(layer.entries.size(), 1U);
    ECF_CHECK(layer.entries.at(port_key) == value_of<std::int64_t>(3141));
}

///
/// @brief Verifies that a catalogue parses and checks a value with the setting of the given key, and refuses an unknown
///        key.
///
ECF_TEST_CASE(test_catalogue_parses_and_checks_by_key) {
    const Catalogue catalogue({port_setting()});
    ECF_CHECK(catalogue.parse(port_key, "3142") == value_of<std::int64_t>(3142));
    catalogue.check(port_key, value_of<std::int64_t>(3142));
    check_error([&] { (void)catalogue.parse(port_key, "80"); }, "ECF_PORT");

    // An unknown key is refused (R11)
    check_error([&] { (void)catalogue.parse(Key("ecflow.server.unknown"), "1"); }, "ecflow.server.unknown");
    check_error([&] { catalogue.check(Key("ecflow.server.unknown"), value_of(true)); }, "ecflow.server.unknown");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
