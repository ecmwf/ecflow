// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "TemporaryFile.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_MultiStatementParsing)

namespace {

///
/// @brief Holds the definition of a suite whose statements are all on a single, ';' joined, line.
///
const std::string single_line_suite =
    "suite s2; clock real +01:00; endclock +02:00; task ta; family f1; task fa; endfamily; task tb; endsuite";

///
/// @brief Builds a definition made of a regular suite followed by a ';' joined one.
///
/// @return The definition, without a final newline
///
std::string two_suites() {
    return "suite s1\n task t1\nendsuite\n" + single_line_suite;
}

///
/// @brief Writes the given content verbatim, in particular without appending a final newline.
///
/// @param[in] path Path to the file to create or overwrite
/// @param[in] content Content to write, taken as is
///
void write_verbatim(const std::string& path, const std::string& content) {
    std::ofstream file(path, std::ios::binary);
    ECF_REQUIREM(file.good(), {"Could not open temporary file ", path});
    file << content;
}

///
/// @brief Parses the given content as a definition file.
///
/// @param[in] content Content of the definition file
/// @param[out] defs Definition restored from the content
/// @param[out] errorMsg Reason for the failure, when the parsing does not succeed
/// @return true when the parsing succeeds, false otherwise
///
bool parse_as_file(const std::string& content, Defs& defs, std::string& errorMsg) {
    TemporaryFile temporary("tmp_%%%%-%%%%-%%%%-%%%%.def");
    write_verbatim(temporary.path(), content);

    std::string warningMsg;
    return defs.restore(temporary.path(), errorMsg, warningMsg);
}

///
/// @brief Parses the given content as a definition string.
///
/// @param[in] content Content of the definition
/// @param[out] defs Definition restored from the content
/// @param[out] errorMsg Reason for the failure, when the parsing does not succeed
/// @return true when the parsing succeeds, false otherwise
///
bool parse_as_string(const std::string& content, Defs& defs, std::string& errorMsg) {
    std::string warningMsg;
    return defs.restore_from_string(content, errorMsg, warningMsg);
}

///
/// @brief Checks that the ';' joined suite is parsed in full, and not truncated at the first
/// statement.
///
/// @param[in] defs Definition expected to contain the suite
///
void check_single_line_suite(const Defs& defs) {
    auto suite = defs.findAbsNode("/s2");
    ECF_REQUIREM(suite, "Expected to find suite /s2");

    auto as_suite = std::dynamic_pointer_cast<Suite>(suite);
    ECF_REQUIREM(as_suite, "Expected /s2 to be a suite");
    ECF_CHECKM(as_suite->clockAttr(), "Expected a clock on /s2");
    ECF_CHECKM(as_suite->clock_end_attr(), "Expected an end clock on /s2");

    for (const auto& path : {"/s2/ta", "/s2/f1", "/s2/f1/fa", "/s2/tb"}) {
        ECF_CHECKM(defs.findAbsNode(path), {"Expected to find node ", path});
    }
}

} // namespace

///
/// @brief Verifies that every statement of a last line joined by semicolons is parsed, from a file and from a string,
///        with and without a final newline.
///
ECF_TEST_CASE(test_parsing_last_line_with_multiple_statements) {
    // The final newline determines whether the underlying stream is still good once the last line has been
    // read; the statements queued from that line must be parsed in either case.
    for (const auto& ending : {"", "\n"}) {
        std::string content = two_suites() + ending;

        Defs from_file;
        std::string errorMsg;
        ECF_REQUIREM(parse_as_file(content, from_file, errorMsg), errorMsg);
        check_single_line_suite(from_file);

        Defs from_string;
        ECF_REQUIREM(parse_as_string(content, from_string, errorMsg), errorMsg);
        check_single_line_suite(from_string);

        ECF_CHECKM(from_file == from_string, "Parse by string != parse by filename");
    }
}

///
/// @brief Verifies that a comment after the statements joined by semicolons on the last line of a file does not prevent
///        any of them from being parsed.
///
ECF_TEST_CASE(test_parsing_last_line_with_multiple_statements_and_comment) {
    std::string content = two_suites() + " # a trailing comment";

    Defs defs;
    std::string errorMsg;
    ECF_REQUIREM(parse_as_file(content, defs, errorMsg), errorMsg);
    check_single_line_suite(defs);
}

///
/// @brief Verifies that a semicolon ending the last line of a file does not prevent the statements of that line from
///        being parsed.
///
ECF_TEST_CASE(test_parsing_last_line_with_trailing_semicolon) {
    std::string content = two_suites() + ";";

    Defs defs;
    std::string errorMsg;
    ECF_REQUIREM(parse_as_file(content, defs, errorMsg), errorMsg);
    check_single_line_suite(defs);
}

///
/// @brief Verifies that a line made only of semicolons, with or without a comment, is ignored as an empty line,
///        wherever it appears in the definition.
///
ECF_TEST_CASE(test_parsing_line_without_any_statement) {
    // A line made only of ';', possibly followed by a comment, holds no statement, and is ignored as an empty line.
    // The preceding line matters: once several statements were read from one line, the (now empty) list of pending
    // statements keeps its memory.
    const std::string last = "  task t1\nendsuite";
    for (const std::string preceding : {"  edit A '1'\n", "  edit A '1'; edit B '2'\n"}) {
        const std::string expected = "suite s1\n" + preceding + last;

        std::string errorMsg;
        Defs reference;
        ECF_REQUIREM(parse_as_string(expected, reference, errorMsg), errorMsg);
        ECF_REQUIREM(reference.findAbsNode("/s1/t1"), "Expected to find node /s1/t1");

        for (const std::string line : {";", ";;", ";# note", ";;# task x; task y"}) {
            for (const std::string& content : {line + "\n" + expected,                        // first line
                                               "suite s1\n" + preceding + line + "\n" + last, // middle line
                                               expected + "\n" + line,                        // last line
                                               expected + "\n" + line + "\n"}) {              // last line, ended
                ECF_TEST_CONTEXT("Definition:\n" << content) {
                    Defs from_file;
                    ECF_REQUIREM(parse_as_file(content, from_file, errorMsg), errorMsg);
                    ECF_CHECKM(from_file == reference, "Unexpected definition, parsed from a file");

                    Defs from_string;
                    ECF_REQUIREM(parse_as_string(content, from_string, errorMsg), errorMsg);
                    ECF_CHECKM(from_string == reference, "Unexpected definition, parsed from a string");
                }
            }
        }
    }
}

///
/// @brief Verifies that a trigger or complete expression continued onto a blank line, a comment or the end of the
///        definition is parsed as if it were not continued.
///
ECF_TEST_CASE(test_parsing_expression_continued_onto_blank_line) {
    // A trailing '\' joins the next line to the expression. A blank line, or the end of the definition, adds nothing.
    for (const std::string keyword : {"trigger", "complete"}) {
        const std::string start = "suite s1\n  task a\n  task b\n  task t\n    " + keyword + " ";

        for (const auto& [continued, joined] : std::vector<std::pair<std::string, std::string>>{
                 {"a == complete \\\n", "a == complete"},
                 {"a == complete\\\n", "a == complete"},
                 {"a == complete \\\n\\\n", "a == complete"},
                 {"a == complete \\\n  and b == complete \\\n", "a == complete and b == complete"}}) {

            std::string errorMsg;
            Defs reference;
            ECF_REQUIREM(parse_as_string(start + joined + "\nendsuite", reference, errorMsg), errorMsg);

            for (const std::string rest : {"",
                                           "\n",
                                           "\nendsuite",
                                           "\n\nendsuite",
                                           "   \nendsuite",
                                           "\t\nendsuite",
                                           ";\nendsuite",
                                           ";# x\nendsuite",
                                           "# x\nendsuite"}) {
                const std::string content = start + continued + rest;
                ECF_TEST_CONTEXT("Definition:\n" << content) {
                    Defs from_file;
                    ECF_REQUIREM(parse_as_file(content, from_file, errorMsg), errorMsg);
                    ECF_CHECKM(from_file == reference, "Unexpected definition, parsed from a file");

                    Defs from_string;
                    ECF_REQUIREM(parse_as_string(content, from_string, errorMsg), errorMsg);
                    ECF_CHECKM(from_string == reference, "Unexpected definition, parsed from a string");
                }
            }
        }
    }
}

///
/// @brief Verifies that a blank or comment line ends a continued trigger or complete expression, so that the next line
///        is parsed as a statement of its own.
///
ECF_TEST_CASE(test_parsing_statement_after_expression_continued_onto_blank_line) {
    // The blank or comment line ends the expression, so that the next line is a statement of its own
    for (const std::string keyword : {"trigger", "complete"}) {
        const std::string start = "suite s1\n  task a\n  task t\n    " + keyword + " a == complete";

        for (const std::string rest : {"    edit V 'x'\n  task u\nendsuite", "  task u\nendsuite"}) {
            std::string errorMsg;
            Defs reference;
            ECF_REQUIREM(parse_as_string(start + "\n" + rest, reference, errorMsg), errorMsg);
            ECF_REQUIREM(reference.findAbsNode("/s1/u"), "Expected to find node /s1/u");

            for (const std::string continuation : {" \\\n", "\\\n", " \\\n\\\n"}) {
                for (const std::string blank : {"\n", "\n\n", "   \n", ";\n", "# x\n"}) {
                    const std::string content = start + continuation + blank + rest;
                    ECF_TEST_CONTEXT("Definition:\n" << content) {
                        for (auto parse : {parse_as_file, parse_as_string}) {
                            Defs defs;
                            ECF_REQUIREM(parse(content, defs, errorMsg), errorMsg);
                            ECF_CHECKM(defs == reference, "Unexpected definition");
                        }
                    }
                }
            }
        }
    }
}

///
/// @brief Verifies that a line holding only a continuation character adds nothing to a trigger or complete expression,
///        which goes on in the next line.
///
ECF_TEST_CASE(test_parsing_expression_continued_over_line_with_only_continuation) {
    // A line made only of '\' adds nothing to the expression, and continues it on the next line
    for (const std::string keyword : {"trigger", "complete"}) {
        const std::string start = "suite s1\n  task a\n  task b\n  task t\n    " + keyword + " a == complete";

        std::string errorMsg;
        Defs reference;
        ECF_REQUIREM(parse_as_string(start + " and b == complete\nendsuite", reference, errorMsg), errorMsg);

        for (const std::string first : {" \\\n", "\\\n"}) {
            for (const std::string only : {"\\\n", "    \\\n", "\\  \n", "\\\n\\\n"}) {
                const std::string content = start + first + only;
                ECF_TEST_CONTEXT("Definition:\n" << content) {
                    for (auto parse : {parse_as_file, parse_as_string}) {
                        Defs defs;
                        ECF_REQUIREM(parse(content + " and b == complete\nendsuite", defs, errorMsg), errorMsg);
                        ECF_CHECKM(defs == reference, "Unexpected definition");

                        // The lines are joined as they are, and two expressions need an operator
                        Defs invalid;
                        std::string reason;
                        ECF_CHECKM(!parse(content + "b == complete\nendsuite", invalid, reason),
                                   "Expected the parsing to fail");
                        ECF_CHECKM(reason.find("Failed to parse " + keyword + " a == complete b == complete") !=
                                       std::string::npos,
                                   reason);
                    }
                }
            }
        }
    }
}

///
/// @brief Verifies that the rest of a trigger or complete expression is refused as an invalid statement when a blank or
///        comment line separates it from its start.
///
ECF_TEST_CASE(test_parsing_expression_detached_by_blank_line_fails) {
    // The blank or comment line ends the expression, so that the rest of it is a statement of its own, which is not
    // valid
    for (const std::string keyword : {"trigger", "complete"}) {
        const std::string start = "suite s1\n  task a\n  task b\n  task t\n    " + keyword + " ";

        for (const std::string first :
             {"a == complete \\\n", "a == complete\\\n", "a == complete and \\\n", "a == complete \\\n\\\n"}) {
            for (const std::string blank : {"\n", "\n\n", "   \n", ";\n", "# x\n"}) {
                for (const std::string detached : {"b == complete", "and b == complete"}) {
                    const std::string content = start + first + blank + detached + "\nendsuite";
                    ECF_TEST_CONTEXT("Definition:\n" << content) {
                        for (auto parse : {parse_as_file, parse_as_string}) {
                            Defs defs;
                            std::string errorMsg;
                            ECF_CHECKM(!parse(content, defs, errorMsg), "Expected the parsing to fail");
                            ECF_CHECKM(errorMsg.find("Could not parse '" + detached + "'") != std::string::npos,
                                       errorMsg);
                        }
                    }
                }
            }
        }
    }
}

///
/// @brief Verifies that the line number reported for a parsing error counts the empty lines before it, for a file and
///        for a string.
///
ECF_TEST_CASE(test_parsing_error_reports_line_number_counting_empty_lines) {
    const std::string content = "\nsuite s1\n\n\n  task t\n    unknown\nendsuite\n";
    for (auto parse : {parse_as_file, parse_as_string}) {
        Defs defs;
        std::string errorMsg;
        ECF_CHECKM(!parse(content, defs, errorMsg), "Expected the parsing to fail");
        ECF_CHECKM(errorMsg.find("around line number 6") != std::string::npos, errorMsg);
    }
}

///
/// @brief Verifies that a trigger or complete expression that is empty or ends with an operator is refused, with a
///        reason, when only a blank line continues it.
///
ECF_TEST_CASE(test_parsing_incomplete_expression_continued_onto_blank_line_fails) {
    for (const std::string keyword : {"trigger", "complete"}) {
        for (const auto& [continued, reason] : std::vector<std::pair<std::string, std::string>>{
                 {" a == complete and \\\n", "Failed to parse " + keyword + " a == complete and"},
                 {" \\\n", "Invalid trigger"}}) { // the same reason is given for both keywords

            for (const std::string rest :
                 {"", "\n", "\nendsuite", "   \nendsuite", "\t\nendsuite", ";\nendsuite", ";# x\nendsuite"}) {
                const std::string content = "suite s1\n  task a\n  task t\n    " + keyword + continued + rest;
                ECF_TEST_CONTEXT("Definition:\n" << content) {
                    for (auto parse : {parse_as_file, parse_as_string}) {
                        Defs defs;
                        std::string errorMsg;
                        ECF_CHECKM(!parse(content, defs, errorMsg), "Expected the parsing to fail");
                        ECF_CHECKM(errorMsg.find(reason) != std::string::npos, errorMsg);
                    }
                }
            }
        }
    }
}

///
/// @brief Verifies that a file holding a whole suite on a single line, with statements joined by semicolons and no
///        final newline, is parsed in full.
///
ECF_TEST_CASE(test_parsing_definition_made_of_a_single_line) {
    Defs defs;
    std::string errorMsg;
    ECF_REQUIREM(parse_as_file(single_line_suite, defs, errorMsg), errorMsg);
    check_single_line_suite(defs);
    ECF_CHECK_EQUAL(defs.suites().size(), static_cast<size_t>(1));
}

///
/// @brief Verifies that a suite written on a single line is refused when its end clock precedes its start clock, from a
///        file and from a string.
///
ECF_TEST_CASE(test_parsing_invalid_statement_in_last_line_fails) {
    // The end clock precedes the start clock, which is only detected once the whole line is parsed.
    std::string content = "suite s1; clock real +02:00; endclock +01:00; task t1; endsuite";

    {
        Defs defs;
        std::string errorMsg;
        ECF_CHECKM(!parse_as_file(content, defs, errorMsg), "Expected parsing of file to fail");
    }
    {
        Defs defs;
        std::string errorMsg;
        ECF_CHECKM(!parse_as_string(content, defs, errorMsg), "Expected parsing of string to fail");
    }
}

///
/// @brief Verifies that DefsString provides every line of a definition, empty ones included, and that a final newline
///        does not add another line.
///
ECF_TEST_CASE(test_defs_string_provides_every_line) {
    // A definition string is traversed line by line, independently of a final newline being present.
    for (const std::string ending : {"", "\n", "\n\n"}) {
        DefsString defs_as_string("\nsuite s1\n\n\n task t1\nendsuite" + ending);

        std::vector<std::string> lines;
        while (defs_as_string.good()) {
            std::string line;
            defs_as_string.getline(line);
            lines.push_back(line);
        }

        std::vector<std::string> expected{"", "suite s1", "", "", " task t1", "endsuite"};
        if (ending == "\n\n") {
            expected.emplace_back(); // only the final newline does not start another line
        }
        ECF_CHECK_EQUAL_COLLECTIONS(lines.begin(), lines.end(), expected.begin(), expected.end());
    }
}

///
/// @brief Verifies that empty statements, made by repeated, leading or trailing semicolons, and commented statements do
///        not change the definition parsed.
///
ECF_TEST_CASE(test_parsing_ignores_empty_statements) {
    Defs expected;
    std::string errorMsg;
    ECF_REQUIREM(parse_as_string("suite s\n task a\n task b\nendsuite\n", expected, errorMsg), errorMsg);

    for (const std::string content : {"suite s; task a; task b; endsuite",
                                      "suite s;; task a;;; task b; endsuite;;",
                                      "; suite s; task a; task b; endsuite",
                                      "suite s; ; task a; task b; endsuite; ",
                                      "suite s;task a;task b;endsuite;# task c; task d",
                                      "# task c; task d\nsuite s; task a; task b; endsuite"}) {
        Defs from_file;
        ECF_REQUIREM(parse_as_file(content, from_file, errorMsg), errorMsg);
        ECF_CHECKM(from_file == expected, {"Unexpected definition, parsed from a file: ", content});

        Defs from_string;
        ECF_REQUIREM(parse_as_string(content, from_string, errorMsg), errorMsg);
        ECF_CHECKM(from_string == expected, {"Unexpected definition, parsed from a string: ", content});
    }
}

///
/// @brief Verifies that a semicolon inside a quoted variable value belongs to the value, while it separates the
///        statements of a line made only of edit statements.
///
ECF_TEST_CASE(test_parsing_separator_in_variable_value) {
    // The separator belongs to the value, unless every statement of the line is an 'edit'
    Defs defs;
    std::string errorMsg;
    ECF_REQUIREM(
        parse_as_string("suite s\n edit A 'x;y'\n edit B '1';; edit C '2';\n task t\nendsuite\n", defs, errorMsg),
        errorMsg);

    auto suite = defs.findAbsNode("/s");
    ECF_REQUIREM(suite, "Expected to find suite /s");
    ECF_CHECK_EQUAL(suite->variables().size(), 3u);
    ECF_CHECK_EQUAL(suite->findVariable("A").value(), "x;y");
    ECF_CHECK_EQUAL(suite->findVariable("B").value(), "1");
    ECF_CHECK_EQUAL(suite->findVariable("C").value(), "2");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
