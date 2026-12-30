// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <variant>
#include <vector>

#include "ecflow/core/cfg/Configuration.hpp"
#include "ecflow/core/cfg/JsonReader.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::cfg::ConfigurationError;
using ecf::cfg::CTree;
using ecf::cfg::JsonReader;

namespace scaffold = ecf::test::scaffold;

namespace {

const std::string origin = "host.3141.ecf.cfg";

///
/// @brief Checks that the given callable throws a ConfigurationError whose message contains every given fragment.
///
/// @tparam F Callable taking no arguments
/// @param[in] f The callable expected to throw
/// @param[in] fragments Texts expected in the message of the error
///
template <typename F>
void check_error(F f, const std::vector<std::string>& fragments) {
    ECF_CHECK_EXCEPTION(f(), ConfigurationError, [&](const ConfigurationError& e) {
        const std::string message = e.what();
        ECF_TEST_INFO("message: " << message);
        for (const auto& fragment : fragments) {
            if (message.find(fragment) == std::string::npos) {
                return false;
            }
        }
        return true;
    });
}

///
/// @brief Checks that reading the given text throws a ConfigurationError whose message contains every given fragment.
///
/// @param[in] text The document
/// @param[in] fragments Texts expected in the message of the error, besides the origin
///
void check_refused(const std::string& text, std::vector<std::string> fragments) {
    ECF_TEST_CONTEXT("text: '" << text << "'") {
        fragments.push_back(origin);
        check_error([&] { (void)JsonReader().read(text, origin); }, fragments);
    }
}

///
/// @brief Returns the message of the ConfigurationError thrown when reading the given text.
///
/// @param[in] text The document
/// @return The message, or `(no error)` when the text is read without error.
///
std::string error_of(const std::string& text) {
    try {
        (void)JsonReader().read(text, origin);
    }
    catch (const ConfigurationError& e) {
        return e.what();
    }
    return "(no error)";
}

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CfgJsonReader)

//
// Reading documents
//

///
/// @brief Verifies that null, booleans, integers, decimal numbers and strings are read from JSON with their type, up to
///        the limits of 64-bit integers.
///
ECF_TEST_CASE(test_read_scalars) {
    const JsonReader reader;

    ECF_CHECK(std::holds_alternative<CTree::Null>(reader.read("null", origin).node()));
    ECF_CHECK_EQUAL(std::get<bool>(reader.read("true", origin).node()), true);
    ECF_CHECK_EQUAL(std::get<bool>(reader.read("false", origin).node()), false);

    ECF_CHECK_EQUAL(std::get<std::int64_t>(reader.read("0", origin).node()), 0);
    ECF_CHECK_EQUAL(std::get<std::int64_t>(reader.read("-5", origin).node()), -5);
    ECF_CHECK_EQUAL(std::get<std::int64_t>(reader.read("9223372036854775807", origin).node()), INT64_MAX);
    ECF_CHECK_EQUAL(std::get<std::int64_t>(reader.read("-9223372036854775808", origin).node()), INT64_MIN);

    // A fraction or an exponent makes a floating-point number
    ECF_CHECK_EQUAL(std::get<double>(reader.read("1.5", origin).node()), 1.5);
    ECF_CHECK_EQUAL(std::get<double>(reader.read("1e3", origin).node()), 1000.0);
    ECF_CHECK_EQUAL(std::get<double>(reader.read("3141.0", origin).node()), 3141.0);

    ECF_CHECK_EQUAL(std::get<std::string>(reader.read(R"("text")", origin).node()), "text");
    ECF_CHECK_EQUAL(std::get<std::string>(reader.read(R"("")", origin).node()), "");
    ECF_CHECK_EQUAL(std::get<std::string>(reader.read(R"("é\n")", origin).node()), "\xc3\xa9\n");

    // Surrounding white space is ignored
    ECF_CHECK_EQUAL(std::get<bool>(reader.read(" \n\ttrue\n", origin).node()), true);

    // The root node has an empty path
    ECF_CHECK_EQUAL(reader.read("true", origin).path(), "");
}

///
/// @brief Verifies that nested JSON objects and arrays are read as a tree in which each node has its path, with array
///        items named by position.
///
ECF_TEST_CASE(test_read_objects_and_arrays) {
    const auto tree = JsonReader().read(R"({
        "version": 1,
        "variables": { "ECF_PORT": 3141, "ECF_HOME": "/home" },
        "list": [ true, { "a": null }, [] ],
        "empty": {}
    })",
                                        origin);

    ECF_REQUIRE(std::holds_alternative<CTree::Mapping>(tree.node()));
    ECF_CHECK_EQUAL(std::get<CTree::Mapping>(tree.node()).size(), 4U);

    const auto* version = tree.find("version");
    ECF_REQUIRE(version);
    ECF_CHECK_EQUAL(version->path(), "/version");
    ECF_CHECK_EQUAL(std::get<std::int64_t>(version->node()), 1);

    const auto* variables = tree.find("variables");
    ECF_REQUIRE(variables);
    ECF_CHECK_EQUAL(variables->path(), "/variables");
    const auto* port = variables->find("ECF_PORT");
    ECF_REQUIRE(port);
    ECF_CHECK_EQUAL(port->path(), "/variables/ECF_PORT");
    ECF_CHECK_EQUAL(std::get<std::int64_t>(port->node()), 3141);
    const auto* home = variables->find("ECF_HOME");
    ECF_REQUIRE(home);
    ECF_CHECK_EQUAL(home->path(), "/variables/ECF_HOME");
    ECF_CHECK_EQUAL(std::get<std::string>(home->node()), "/home");

    const auto* list = tree.find("list");
    ECF_REQUIRE(list);
    ECF_REQUIRE(std::holds_alternative<CTree::Sequence>(list->node()));
    const auto& items = std::get<CTree::Sequence>(list->node());
    ECF_REQUIRE_EQUAL(items.size(), 3U);
    ECF_CHECK_EQUAL(items[0].path(), "/list/0");
    ECF_CHECK_EQUAL(std::get<bool>(items[0].node()), true);
    ECF_CHECK_EQUAL(items[1].path(), "/list/1");
    const auto* a = items[1].find("a");
    ECF_REQUIRE(a);
    ECF_CHECK_EQUAL(a->path(), "/list/1/a");
    ECF_CHECK(std::holds_alternative<CTree::Null>(a->node()));
    ECF_CHECK_EQUAL(items[2].path(), "/list/2");
    ECF_CHECK(std::get<CTree::Sequence>(items[2].node()).empty());

    const auto* empty = tree.find("empty");
    ECF_REQUIRE(empty);
    ECF_CHECK(std::get<CTree::Mapping>(empty->node()).empty());
}

///
/// @brief Verifies that the fields of a JSON object keep the order of the document, and are not sorted.
///
ECF_TEST_CASE(test_read_keeps_document_order) {
    const auto tree    = JsonReader().read(R"({ "c": 1, "a": 2, "b": 3 })", origin);
    const auto& fields = std::get<CTree::Mapping>(tree.node());

    std::vector<std::string> keys;
    for (const auto& [key, value] : fields) {
        keys.push_back(key);
    }
    const std::vector<std::string> expected{"c", "a", "b"};
    ECF_CHECK_EQUAL_COLLECTIONS(keys.begin(), keys.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that the slash and tilde characters in a JSON key are escaped in the path of its node, as in JSON
///        Pointer.
///
ECF_TEST_CASE(test_read_escapes_keys_in_paths) {
    // As per JSON Pointer, '~' is written '~0' and '/' is written '~1'
    const auto tree = JsonReader().read(R"({ "a/b": { "m~n": 1, "": 2 } })", origin);

    const auto* ab = tree.find("a/b");
    ECF_REQUIRE(ab);
    ECF_CHECK_EQUAL(ab->path(), "/a~1b");
    const auto* mn = ab->find("m~n");
    ECF_REQUIRE(mn);
    ECF_CHECK_EQUAL(mn->path(), "/a~1b/m~0n");
    const auto* empty = ab->find("");
    ECF_REQUIRE(empty);
    ECF_CHECK_EQUAL(empty->path(), "/a~1b/");
}

//
// Refusing malformed or ambiguous documents
//

///
/// @brief Verifies that a key repeated in a JSON object, at any depth and even with the same value, is refused with its
///        path.
///
ECF_TEST_CASE(test_refuse_duplicate_keys) {
    check_refused(R"({ "a": 1, "a": 2 })", {"/a", "duplicate"});
    check_refused(R"({ "a": 1, "a": 1 })", {"/a", "duplicate"});
    check_refused(R"({ "v": { "x": 1, "y": 2, "x": {} } })", {"/v/x", "duplicate"});
    check_refused(R"([ {}, { "k": 1, "k": 2 } ])", {"/1/k", "duplicate"});
}

///
/// @brief Verifies that a JSON integer beyond the range of 64-bit signed integers is refused with its path and value.
///
ECF_TEST_CASE(test_refuse_integers_out_of_range) {
    check_refused("9223372036854775808", {"9223372036854775808", "range"});
    check_refused("-9223372036854775809", {"-9223372036854775809", "range"});
    check_refused("18446744073709551616", {"18446744073709551616", "range"});
    check_refused(R"({ "p": 99999999999999999999 })", {"/p", "99999999999999999999", "range"});
    check_refused("[ 1, 9223372036854775808 ]", {"/1", "9223372036854775808", "range"});
}

///
/// @brief Verifies that a JSON number too large for a double is refused, while the largest double is accepted and an
///        underflow becomes zero.
///
ECF_TEST_CASE(test_refuse_floating_point_numbers_out_of_range) {
    check_refused("1e400", {"1e400", "overflow"});
    check_refused("-1e400", {"-1e400", "overflow"});
    check_refused(R"({ "p": { "q": 1e400 } })", {origin + ": /p/q: ", "1e400", "overflow"});
    check_refused("1.8e308", {"1.8e308", "overflow"});
    check_refused("0.00018e312", {"0.00018e312", "overflow"});

    // The largest double is accepted, and an underflow becomes zero
    const JsonReader reader;
    ECF_CHECK_EQUAL(std::get<double>(reader.read("1.7976931348623157e308", origin).node()),
                    std::numeric_limits<double>::max());
    ECF_CHECK_EQUAL(std::get<double>(reader.read("1e-400", origin).node()), 0.0);
}

///
/// @brief Verifies that malformed JSON is refused as a syntax error, including empty text, trailing commas, invalid
///        literals and invalid UTF-8.
///
ECF_TEST_CASE(test_refuse_syntax_errors) {
    for (const std::string text : {"",
                                   "   ",
                                   "{",
                                   "}",
                                   "[1,]",
                                   R"({ "a": 1, })",
                                   R"({ 'a': 1 })",
                                   R"({ "a" 1 })",
                                   R"({ a: 1 })",
                                   "tru",
                                   "True",
                                   "+1",
                                   "01",
                                   ".5",
                                   "NaN",
                                   "Infinity",
                                   R"("unterminated)",
                                   "\"\xff\""}) {
        check_refused(text, {"syntax error"});
    }
}

///
/// @brief Verifies that the message of a JSON syntax error gives the line and column of the error.
///
ECF_TEST_CASE(test_refuse_syntax_errors_with_position) {
    check_refused("{\n  \"a\": 1,\n}", {"line 3, column 1"});
    check_refused("{\n  \"a\": 1\n  \"b\": 2\n}", {"line 3, column 5"});
}

///
/// @brief Verifies that the message of a JSON error gives the origin, the path when known and the reason, without the
///        identifier of the parser exception.
///
ECF_TEST_CASE(test_error_messages) {
    // The origin, then the path when known, then the reason
    ECF_CHECK_EQUAL(error_of(R"({ "a": 1, "a": 2 })"), origin + ": /a: duplicate key 'a'");
    ECF_CHECK_EQUAL(error_of(R"({ "a/b": [ { "~": 1, "~": 2 } ] })"), origin + ": /a~1b/0/~0: duplicate key '~'");
    ECF_CHECK_EQUAL(error_of(R"({ "p": 9223372036854775808 })"),
                    origin + ": /p: integer 9223372036854775808 is out of the range of a 64-bit signed integer");
    ECF_CHECK_EQUAL(error_of("9223372036854775808"),
                    origin + ": integer 9223372036854775808 is out of the range of a 64-bit signed integer");

    // The syntax errors keep the position given by the parser, without the identifier of its exception
    const auto syntax = error_of("{ \"a\": }");
    ECF_TEST_INFO("message: " << syntax);
    ECF_CHECK(syntax.rfind(origin + ": parse error at line 1, column 8: syntax error", 0) == 0);
    ECF_CHECK(syntax.find("json.exception") == std::string::npos);
}

///
/// @brief Verifies that any content after the first JSON value is refused as a syntax error.
///
ECF_TEST_CASE(test_refuse_content_after_the_document) {
    for (const std::string text : {"{} {}", "1 2", "{}x", "[] ,", "true false"}) {
        check_refused(text, {"syntax error"});
    }
}

///
/// @brief Verifies that comments are refused in JSON as a syntax error, whatever their style.
///
ECF_TEST_CASE(test_refuse_comments) {
    for (const std::string text : {"// comment\n{}", "{} // comment", "{ /* comment */ }", "# comment\n{}"}) {
        check_refused(text, {"syntax error"});
    }
}

//
// Reading files
//

///
/// @brief Verifies that a JSON file is read into a tree that gives access to a nested value.
///
ECF_TEST_CASE(test_read_file) {
    const scaffold::WithTestFile file(scaffold::AutomaticTestFile{"ecf.cfg"},
                                      R"({ "variables": { "ECF_PORT": 3141 } })");

    const auto tree       = JsonReader().read_file(file.path());
    const auto* variables = tree.find("variables");
    ECF_REQUIRE(variables);
    const auto* port = variables->find("ECF_PORT");
    ECF_REQUIRE(port);
    ECF_CHECK_EQUAL(std::get<std::int64_t>(port->node()), 3141);
}

///
/// @brief Verifies that the error for a repeated key in a JSON file names the file and the path of the key.
///
ECF_TEST_CASE(test_read_file_names_the_file_in_errors) {
    const scaffold::WithTestFile file(scaffold::AutomaticTestFile{"ecf.cfg"}, R"({ "a": 1, "a": 2 })");

    check_error([&] { (void)JsonReader().read_file(file.path()); }, {file.path().string(), "/a", "duplicate"});
}

///
/// @brief Verifies that reading a missing JSON file is an error that names the file.
///
ECF_TEST_CASE(test_read_file_refuses_missing_file) {
    const std::string missing = "missing." + origin;
    check_error([&] { (void)JsonReader().read_file(missing); }, {missing});
}

///
/// @brief Verifies that reading a directory as a JSON file is an error that names the directory.
///
ECF_TEST_CASE(test_read_file_refuses_directory) {
    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    check_error([&] { (void)JsonReader().read_file(directory.path()); }, {directory.path().string()});
}

///
/// @brief Verifies that a JSON file without read permission is refused as a file that cannot be read; the check is
///        skipped if it stays readable.
///
ECF_TEST_CASE(test_read_file_refuses_unreadable_file) {
    const scaffold::WithTestFile file(scaffold::AutomaticTestFile{"ecf.cfg"}, "{}");
    std::filesystem::permissions(file.path(), std::filesystem::perms::none);

    if (std::ifstream(file.path())) {
        // e.g. when running as root, permissions do not prevent reading
        ECF_TEST_MESSAGE("Skipped: the file remains readable without permissions");
    }
    else {
        check_error([&] { (void)JsonReader().read_file(file.path()); }, {file.path().string(), "cannot be read"});
    }

    std::filesystem::permissions(file.path(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
