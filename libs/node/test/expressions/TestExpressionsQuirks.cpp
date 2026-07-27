// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// @brief Documents, class by class, where V2 is to follow expression_spec.rst instead of V1.
///
/// V2 follows docs/ug/user_manual/expression_spec.rst where V1 disagrees with it. Each test case below checks one
/// class of the catalogue of ExpressionsQuirks.hpp, and its comment states:
///
///   - the behaviour of V1;
///   - the behaviour required by the specification, quoting its section;
///   - whether the cases are DEVIATIONS (V1 and V2 must differ: the test asserts the recorded V1
///     outcome and the specification outcome for V2, so the difference is shown to exist) or
///     AGREEMENTS (V1 follows the specification: V2 must equal V1).
///
/// The expected V2 outcomes are readings of the specification that the user has confirmed, class by class;
/// each class carries the status "confirmed".
///
/// V1 is run in forked child processes, since it crashes on some chained comparisons.
///

#include <sstream>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ExpressionsQuirks.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::expressions;

namespace {

///
/// @brief Maximum number of failed checks listed in a failure message.
///
constexpr std::size_t k_max_listed = 50;

///
/// @brief Checks every case of one catalogue class against V1 and V2.
///
/// @param[in] id The identifier of the class, for example "whitespace".
///
void check_class(const std::string& id) {
    const QuirkClass& quirks = quirk_class(id);

    std::size_t deviations = 0;
    for (const auto& quirk : quirks.cases) {
        deviations += quirk.is_deviation() ? 1 : 0;
    }
    BOOST_TEST_MESSAGE(quirks.id << " (" << quirks.status << "): " << quirks.title << "; " << quirks.cases.size()
                                 << " case(s), " << deviations << " DEVIATION(s), " << quirks.cases.size() - deviations
                                 << " AGREEMENT(s)");
    BOOST_REQUIRE(!quirks.cases.empty());

    RunOptions options;
    options.jobs                            = 4;
    options.batch_size                      = 200;
    options.timeout_ms                      = 5000;
    const std::vector<std::string> failures = check_quirk_class(quirks, options);

    std::ostringstream report;
    std::size_t failed_deviations = 0;
    std::size_t failed_agreements = 0;
    for (const auto& failure : failures) {
        if (failure.find("': V2 gives ") != std::string::npos) {
            (failure.rfind("DEVIATION", 0) == 0 ? failed_deviations : failed_agreements) += 1;
        }
    }
    report << quirks.id << ": " << failures.size() << " failed check(s) over " << quirks.cases.size()
           << " case(s); V2 fails " << failed_deviations << " DEVIATION(s) and " << failed_agreements
           << " AGREEMENT(s)\n";
    for (std::size_t i = 0; i < failures.size() && i < k_max_listed; ++i) {
        report << "  " << failures[i] << "\n";
    }
    if (failures.size() > k_max_listed) {
        report << "  ... and " << failures.size() - k_max_listed << " more\n";
    }
    BOOST_CHECK_MESSAGE(failures.empty(), report.str());
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_ExpressionsDifferential)

BOOST_AUTO_TEST_SUITE(T_Quirks)

///
/// @brief Every term of an and-chain is kept, without any text rewrite.
///
/// V1: in an and-chain of three or more terms, a bare arithmetic term (":X + 1", "1-1") that is not
/// the last term makes V1 drop every term before the last comparison; as the last term, it is dropped.
///
/// Specification ("Syntactic grammar"): "and_expr : [ not ] comparison { and [ not ] comparison }", and
/// ("Precedence and associativity") "A run of comparisons joined only by and is left-associative".
///
/// V1 also rejects a negated bare arithmetic expression ("not 2 + 3") as an and-term, except as the second of
/// two terms after a term without negation; and, since the dropped terms are not checked, it accepts a chain with a
/// term that it rejects alone ("a == complete or /:e1 and 1 and 2" is or(a, 2), "a == complete and 1 and +2" is
/// and(a, 1)).
///
/// V1 also reads "/suite:attrib1gt /suite/family:attrib2" as a division by the relative path
/// "suite/family:attrib2".
///
/// Specification ("Tokenisation"): "the lexer consumes the longest run that forms a single" token, so
/// "/suite/family:attrib2" is one attribute, and two operands follow each other without an operator.
///
/// Kind: DEVIATION for the chains on which V1 drops terms, drops an invalid term or rejects a negated arithmetic
/// term, and for an operand followed, with or without whitespace, by "/" and a name that is not all digits;
/// AGREEMENT for the chains with an attribute ending in "gt", and for a "/" followed by whitespace, by ":" or by
/// digits only, which remains a division.
///
BOOST_AUTO_TEST_CASE(test_and_chains_keep_every_term) {
    ECF_NAME_THIS_TEST();
    check_class("and-chains");
}

///
/// @brief A negated head is followed by a right-recursive subexpression.
///
/// V1: "not a == complete and (b == complete or c == complete)" is accepted, and
/// "!(a == complete) and b == complete or c == complete" is and(not a, or(b, c)).
///
/// Specification ("Syntactic grammar"): "subexpression : head [ (and | or) subexpression ]" and
/// "head : [ not ] "(" subexpression ")" | and_expr"; ("Precedence and associativity") unary not "negates
/// the whole comparison or parenthesised group that follows it, in every position", and "Once an or
/// — or a parenthesised boolean group — is involved, the surrounding heads are chained
/// right-associatively".
///
/// Kind: AGREEMENT, for every spelling of not (not, !, ~) and of and/or.
///
BOOST_AUTO_TEST_CASE(test_negated_head_and_subexpression) {
    ECF_NAME_THIS_TEST();
    check_class("negated-head");
}

///
/// @brief An integer glued to "/" is a division, unless the path is followed by ":" or "<flag>".
///
/// V1: reads "10/2 == 5" as a division and "10/2 == complete" as a node path; reads "10/a:v > 1" as
/// 10 divided by "a:v", and "10/a<flag>late" as 10 divided by a flag; rejects "10/2:v > 1".
///
/// Specification ("Lexical elements"): a run of digits glued to "/" starts a node path only where the
/// grammar admits a node path; "10/a:v" is one attribute by longest match.
///
/// Kind: AGREEMENT for the divisions and for the node paths and attributes before a state; DEVIATION for
/// an integer-led path followed by ":" or "<flag>" in arithmetic.
///
BOOST_AUTO_TEST_CASE(test_integer_glued_to_slash) {
    ECF_NAME_THIS_TEST();
    check_class("integer-glued-to-slash");
}

///
/// @brief Keyword-shaped words are node names in a node path.
///
/// V1: "complete == complete", "and/a == complete" and "/s/set == complete" are node-state comparisons.
///
/// Specification ("Keywords"): "there is otherwise no reserved-word list (a node may legitimately be
/// named complete, and complete == complete is a valid comparison of that node against the state)".
///
/// Kind: AGREEMENT, for every node state, event state, boolean and comparison word and flag name, as a
/// bare name, as a first path segment and as a last path segment. Datetime-shaped names are tested with the digit-led
/// names.
///
BOOST_AUTO_TEST_CASE(test_keyword_shaped_node_names) {
    ECF_NAME_THIS_TEST();
    check_class("keyword-shaped-names");
}

///
/// @brief Only space and tab are whitespace.
///
/// V1: skips every whitespace character, including \\n, \\r, \\v and \\f, anywhere in the input.
///
/// Specification ("Lexical elements"): "Whitespace (spaces and tabs) separates tokens".
///
/// Kind: DEVIATION, for each of \\n, \\r, \\v and \\f, at the start, at the end and in place of each
/// space of two expressions.
///
BOOST_AUTO_TEST_CASE(test_only_space_and_tab_are_whitespace) {
    ECF_NAME_THIS_TEST();
    check_class("whitespace");
}

///
/// @brief Suspended is not a node state.
///
/// V1: its fast path accepts "a == suspended" and "a eq suspended"; its grammar rejects
/// "a != suspended" and "/s/a == suspended".
///
/// Specification ("Syntactic grammar"): "node_state : "complete" | "aborted" | "queued" | "submitted" |
/// "active" | "unknown"".
///
/// Kind: DEVIATION for the forms accepted by the fast path; AGREEMENT for the others.
///
BOOST_AUTO_TEST_CASE(test_suspended_is_not_a_node_state) {
    ECF_NAME_THIS_TEST();
    check_class("suspended-state");
}

///
/// @brief Node paths, attributes and flag references contain no whitespace.
///
/// V1: accepts whitespace after a "/" of a path ("/ a"), after the colon of an attribute ("a: b") or of
/// a parent attribute (": X"), and around "<flag>" ("a <flag> late"); it rejects whitespace before "/" or
/// ":".
///
/// Specification ("Lexical elements"): "a node_path, attribute, parent_attribute, flag_ref and datetime
/// are single lexemes and may not contain interior whitespace".
///
/// Kind: DEVIATION for the forms accepted by V1, with space and tab; AGREEMENT for the others.
///
BOOST_AUTO_TEST_CASE(test_no_whitespace_inside_lexemes) {
    ECF_NAME_THIS_TEST();
    check_class("single-lexemes");
}

///
/// @brief A bare node path is not an operand.
///
/// V1: rejects "a == 1", "a > 0", "/s/a + 1 > 0" and "1.5 != 1".
///
/// Specification ("Notes on the productions"): "A bare node_path on its own (e.g. /a/b) is not a valid
/// operand — it must appear in a state comparison".
///
/// Kind: AGREEMENT, for every comparison and arithmetic operator, with several path forms.
///
BOOST_AUTO_TEST_CASE(test_bare_node_path_is_not_an_operand) {
    ECF_NAME_THIS_TEST();
    check_class("bare-node-path");
}

///
/// @brief A digit-led name is a name.
///
/// V1: rejects "12:ev", "1 > 12:ev", "12:b != 1", "20240101T000000:x == 1" and "12<flag>late"; accepts a
/// digit-led name after a "/" ("/s/12<flag>late").
///
/// Specification ("Lexical elements"): "name : (letter | digit | "_") { letter | digit | "_" | "." }",
/// "attribute : node_path ":" name", and "flag_ref : ( node_path | "/" ) flag flag_name".
///
/// Kind: DEVIATION, for integer-shaped, zero-led and datetime-shaped names; AGREEMENT for a digit-led name
/// after a "/".
///
BOOST_AUTO_TEST_CASE(test_digit_led_names_are_names) {
    ECF_NAME_THIS_TEST();
    check_class("digit-led-names");
}

///
/// @brief Comparisons do not chain.
///
/// V1: accepts "1 < 2 < 3" as less-than(less-than(1, 2), 3), and crashes (SIGSEGV) when the three
/// operands of a chain of two comparisons are arithmetic expressions. The crash comes from undefined
/// behaviour: on other platforms (for example Alpine Linux, with musl), V1 rejects some of these inputs.
///
/// Specification ("Precedence and associativity"): "a comparison joins two arithmetic expressions and
/// does not chain".
///
/// V1 also accepts a doubled equality operator written "====" ("1====1") as a single comparison, and
/// rejects the other doubled operators ("1 == == 1", "1!=!=1").
///
/// Kind: DEVIATION, for every pair and every triple of comparison operators, for "====", and for the
/// inputs on which V1 crashes (expected V1 outcome: crashed or rejected); AGREEMENT for the other doubled operators.
///
BOOST_AUTO_TEST_CASE(test_comparisons_do_not_chain) {
    ECF_NAME_THIS_TEST();
    check_class("comparison-chains");
}

///
/// @brief Repeated separators, parent paths, and doubled operators and states.
///
/// V1: accepts "/a//b", "a//b", "..//../a" and "../a//b"; rejects "..", "../.." and "./a//b"; accepts
/// "a == complete and && b == complete" and "a:b == set clear", ignoring the doubled word.
///
/// Specification ("Syntactic grammar"): "absolute_path : [ "/" ] name { "/"+ name }",
/// "dot_path : "." "/"+ name { "/"+ name }", "dotdot_path : ".." { "/"+ ".." } { "/"+ name }", and a
/// single and/or between heads and a single event_state after eq_op.
///
/// Kind: AGREEMENT for the repeated separators in absolute, relative and parent paths; DEVIATION for the
/// repeated separators after "./", for the parent paths made of ".." only, and for the doubled operators and
/// states.
///
BOOST_AUTO_TEST_CASE(test_paths_and_doubled_words) {
    ECF_NAME_THIS_TEST();
    check_class("paths-and-doubled-words");
}

///
/// @brief The word-form not is followed by a space, a tab or a parenthesised group.
///
/// V1: rejects "not(a == complete)"; reads "not\\ta == complete" as the node "not\\ta"; reads
/// "not/s/f != unknown" as the node path "not/s/f".
///
/// Specification ("Operators"): "All three forms may be directly followed by a parenthesised group";
/// "before a comparison, the word form not must be followed by whitespace", where ("Lexical elements")
/// whitespace is "spaces and tabs"; ("Keywords") keywords are "recognised only as complete tokens (never as
/// a prefix of a longer name)".
///
/// When no comparison follows the word not, not is the name of a node ("not == complete"): ("Keywords")
/// "there is otherwise no reserved-word list". V1 accepts this only with == or eq and nothing else.
///
/// Kind: AGREEMENT for "!(", for the node paths starting with "not/", and for "not == complete"; DEVIATION
/// for "not(", for a tab after not, and for the node not compared with != or joined to another term.
///
BOOST_AUTO_TEST_CASE(test_word_form_not) {
    ECF_NAME_THIS_TEST();
    check_class("word-form-not");
}

///
/// @brief A name is ASCII letters, digits, _ and ., not starting with a dot.
///
/// V1: rejects bytes from 0x80 upwards and a leading dot in its grammar, but its fast path accepts any
/// byte in a bare left operand ("a\\x80 == complete").
///
/// Specification ("Lexical elements"): "name : (letter | digit | "_") { letter | digit | "_" | "." }".
///
/// Kind: AGREEMENT for the forms rejected by the V1 grammar; DEVIATION for the bare left operands
/// accepted by the fast path.
///
BOOST_AUTO_TEST_CASE(test_name_characters) {
    ECF_NAME_THIS_TEST();
    check_class("name-characters");
}

///
/// @brief A word followed by a colon and a name is an attribute.
///
/// V1: reads ":A ge:B" as a comparison and "a:b == 1 and:V" as a conjunction; rejects
/// "a:b == set:x".
///
/// Specification ("Lexical analysis"): "Tokenisation is greedy (longest match): the lexer consumes the
/// longest run that forms a single name or integer before any keyword is considered", so "ge:B" is the
/// attribute B of the node ge.
///
/// Kind: DEVIATION, for every word-form comparison and boolean operator glued to ":", and for an event
/// state glued to ":".
///
BOOST_AUTO_TEST_CASE(test_longest_match_makes_attributes) {
    ECF_NAME_THIS_TEST();
    check_class("longest-match");
}

///
/// @brief Characters outside the grammar, including NUL, are rejected.
///
/// V1: its fast path accepts any character in a bare left operand ("a$b == complete",
/// ")==aborted"); it stops at an embedded NUL ("1\\0" is the integer 1).
///
/// Specification ("Lexical elements" and "Syntactic grammar"): the lexemes are made of the characters
/// of the productions only; the input is the whole string.
///
/// Kind: DEVIATION.
///
BOOST_AUTO_TEST_CASE(test_characters_outside_the_grammar) {
    ECF_NAME_THIS_TEST();
    check_class("foreign-characters");
}

///
/// @brief An integer beyond the range of int is rejected with an error.
///
/// V1: rejects "3000000000 > 1" and ":V == 99999999999" with an error message.
///
/// Specification ("Operands"): an integer is "A non-negative integer literal" evaluated as an integer;
/// an out-of-range literal is an invalid expression, reported as a parse error.
///
/// Kind: AGREEMENT (V2 currently throws instead of rejecting).
///
BOOST_AUTO_TEST_CASE(test_integer_overflow_is_rejected) {
    ECF_NAME_THIS_TEST();
    check_class("integer-overflow");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
