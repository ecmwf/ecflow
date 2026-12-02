// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// @brief Checks the trigger/complete expression parser against the expression specification.
///
/// The specification is ``docs/ug/user_manual/expression_spec.rst``. Each production of its grammar, lexical and
/// syntactic, has examples that the parser accepts and examples that it rejects. An accepted example is pinned to
/// the fully-bracketed flat rendering of its abstract syntax tree, so that the grouping stated by the specification
/// is checked as well as the acceptance.
///
/// The examples also cover the cases that the specification settles explicitly, where earlier parsers disagreed:
///   - a bare node path is not an operand;
///   - the keywords are not reserved, so a node can be named after a state, an operator or a flag;
///   - the word form ``not`` is followed by a space, a tab or a parenthesised group;
///   - a name is made of ASCII letters, digits, ``_`` and ``.`` only;
///   - every term of an ``and`` chain is kept, however its operands are spelled;
///   - repeated separators are allowed in every kind of node path.
///

#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/ExprDuplicate.hpp"
#include "ecflow/node/ExprParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Expressions)

ECF_TEST_SUITE(T_Conformance)

namespace {

///
/// @brief One example of the specification: an expression, and the outcome that the specification gives it.
///
struct Example
{
    std::string production;              ///< Name of the production of the grammar that the example exercises.
    std::string expression;              ///< Expression text, as written in a trigger or complete attribute.
    std::optional<std::string> expected; ///< Fully-bracketed rendering when accepted; empty when rejected.
};

///
/// @brief Returns an example that the parser accepts, with the fully-bracketed rendering of its tree.
///
/// @param[in] production Name of the production that the example exercises, as listed by productions().
/// @param[in] expression Expression text.
/// @param[in] bracketed  Fully-bracketed flat rendering expected for the tree of @p expression.
/// @return The example.
///
Example accepted(const std::string& production, const std::string& expression, const std::string& bracketed) {
    return {production, expression, bracketed};
}

///
/// @brief Returns an example that the parser rejects.
///
/// @param[in] production Name of the production that the example exercises, as listed by productions().
/// @param[in] expression Expression text.
/// @return The example.
///
Example rejected(const std::string& production, const std::string& expression) {
    return {production, expression, std::nullopt};
}

///
/// @brief Returns the productions of the grammar of the specification, lexical and syntactic.
///
/// @return The names of the productions, as written in the specification.
///
const std::vector<std::string>& productions() {
    static const std::vector<std::string> names{
        // Lexical productions
        "name",
        "integer",
        "datetime",
        "flag",
        // Syntactic productions
        "expression",
        "subexpression",
        "head",
        "and_expr",
        "comparison",
        "calc_expr",
        "calc_factor",
        "attribute",
        "parent_attribute",
        "flag_ref",
        "cal_function",
        "node_path",
        "absolute_path",
        "dot_path",
        "dotdot_path",
        "node_state",
        "event_state",
        "flag_name",
        "and",
        "or",
        "not",
        "eq_op",
        "cmp_op",
        "arith_op",
    };
    return names;
}

///
/// @brief Returns the examples of the specification, grouped by production.
///
/// @return Every example, with the outcome that the specification gives it.
///
const std::vector<Example>& examples() {
    static const std::vector<Example> all{
        // name: (letter | digit | "_") { letter | digit | "_" | "." }
        accepted("name", "t_1.x == complete", "(t_1.x == complete)"),
        accepted("name", "_t == complete", "(_t == complete)"),
        accepted("name", "4dvar == complete", "(4dvar == complete)"),
        rejected("name", ".t == complete"),
        rejected("name", "t-1 == complete"),
        rejected("name", "a$b == complete"),
        // Only ASCII letters, digits, "_" and "." form a name
        rejected("name",
                 "/s/t\xc3\xa2"
                 "che == complete"),
        rejected("name", "/s/t\x80 == complete"),

        // integer: digit { digit }
        accepted("integer", "240", "240"),
        accepted("integer", "t:step >= 240", "(t:step >= 240)"),
        accepted("integer", "2147483647 == 1", "(2147483647 == 1)"),
        rejected("integer", "1.5 > 1"),
        rejected("integer", "1 000 == 1000"),
        rejected("integer", "1 == 515and 2 == 2"),
        // An integer operand does not exceed the largest signed 32-bit integer
        rejected("integer", "2147483648 == 1"),
        rejected("integer", "4294967296 == 1"),

        // datetime: eight digits, "T", six digits
        accepted("datetime", ":X > 20240101T000000", "(:X > 20240101T000000)"),
        accepted("datetime", "20240101T060000 > 1", "(20240101T060000 > 1)"),
        rejected("datetime", ":X > 20240101T0000"),
        rejected("datetime", ":X > 20240101 T000000"),
        // A datetime operand is a valid calendar instant
        rejected("datetime", ":X > 20241301T000000"),
        rejected("datetime", ":X > 20240230T000000"),
        rejected("datetime", ":X > 20240101T250000"),

        // flag: "<flag>"
        accepted("flag", "/s/t<flag>late", "/s/t<flag>late"),
        rejected("flag", "/s/t<Flag>late"),
        rejected("flag", "/s/t<flags>late"),
        rejected("flag", "/s/t<>late"),

        // expression: subexpression
        accepted("expression", "1", "1"),
        accepted("expression", "a == complete", "(a == complete)"),
        rejected("expression", ""),
        rejected("expression", "a == complete b == complete"),
        // Whitespace is spaces and tabs, anywhere between tokens
        accepted("expression", "  a == complete  ", "(a == complete)"),
        accepted("expression", "a\t==\tcomplete", "(a == complete)"),
        accepted("expression", "( a == complete )", "(a == complete)"),
        rejected("expression", "a == complete\nand b == complete"),
        rejected("expression", "a == complete\rand b == complete"),

        // subexpression: head [ (and | or) subexpression ]
        accepted("subexpression", "a == complete or b == complete", "((a == complete) or (b == complete))"),
        accepted("subexpression",
                 "a == complete or b == complete and c == complete",
                 "((a == complete) or ((b == complete) and (c == complete)))"),
        accepted("subexpression", "1==1 and 2==2 or 3==3", "(((1 == 1) and (2 == 2)) or (3 == 3))"),
        accepted("subexpression",
                 "(a==complete or b==complete) and c==complete",
                 "(((a == complete) or (b == complete)) and (c == complete))"),
        // Once an "or" or a parenthesised group is involved, the heads are chained right-associatively
        accepted("subexpression",
                 "a == complete or b == complete or c == complete",
                 "((a == complete) or ((b == complete) or (c == complete)))"),
        accepted("subexpression",
                 "(a == complete) and b == complete or c == complete",
                 "((a == complete) and ((b == complete) or (c == complete)))"),
        accepted("subexpression",
                 "a == complete and (b == complete) and c == complete",
                 "((a == complete) and ((b == complete) and (c == complete)))"),
        rejected("subexpression", "a == complete or"),
        rejected("subexpression", "or a == complete"),

        // head: [ not ] "(" subexpression ")" | and_expr
        accepted("head", "(a == complete)", "(a == complete)"),
        accepted("head", "not (a == complete)", "not ((a == complete))"),
        accepted("head", "!(a == complete) and b == complete", "(! ((a == complete)) and (b == complete))"),
        rejected("head", "(a == complete"),
        rejected("head", "a == complete)"),
        rejected("head", "()"),
        rejected("head", "not not a == complete"),
        rejected("head", "!!a == complete"),

        // and_expr: [ not ] comparison { and [ not ] comparison }
        accepted("and_expr",
                 "a==complete and b==complete and c==complete",
                 "(((a == complete) and (b == complete)) and (c == complete))"),
        accepted("and_expr", "not a==complete and b==complete", "(not ((a == complete)) and (b == complete))"),
        accepted("and_expr", "a == complete and not b == complete", "((a == complete) and not ((b == complete)))"),
        // Every term of an "and" chain is kept, whatever its operands
        accepted("and_expr",
                 "a == complete and :X + 1 and b == complete",
                 "(((a == complete) and (:X + 1)) and (b == complete))"),
        accepted("and_expr",
                 "/s/t:ev_wgt == set and /s/a == complete and /s/b == complete",
                 "(((/s/t:ev_wgt == set) and (/s/a == complete)) and (/s/b == complete))"),
        rejected("and_expr", "a == complete and and b == complete"),
        rejected("and_expr", "a == complete and"),
        rejected("and_expr", "a == complete and /suite/task and b == complete"),

        // comparison: node state, event state or numeric comparison
        accepted("comparison", "a == complete", "(a == complete)"),
        accepted("comparison", "a:ev == set", "(a:ev == set)"),
        accepted("comparison", ":X <= 2", "(:X <= 2)"),
        accepted("comparison", "5<=6", "(5 <= 6)"),
        accepted("comparison", "a:b == set:x", "(a:b == set:x)"),
        rejected("comparison", "t < complete"),
        rejected("comparison", "a:ev < set"),
        rejected("comparison", "1 < 2 < 3"),
        rejected("comparison", "complete == a"),
        rejected("comparison", ":ev == set"),
        rejected("comparison", "a == not complete"),
        rejected("comparison", "a:ev == not set"),
        // A bare node path is not an operand
        rejected("comparison", "/suite/task"),
        rejected("comparison", "a == 1"),
        rejected("comparison", "a > 0"),
        rejected("comparison", "/suite/task + 1 == 2"),

        // calc_expr: calc_factor { arith_op calc_factor }
        accepted("calc_expr", "1 + 2 * 3 == 9", "(((1 + 2) * 3) == 9)"),
        accepted("calc_expr", "t:step + 20 ge t:step1 - 20", "((t:step + 20) >= (t:step1 - 20))"),
        accepted("calc_expr", ":YMD + 1 == 20240102", "((:YMD + 1) == 20240102)"),
        accepted("calc_expr", "10 - 2 - 3 == 5", "(((10 - 2) - 3) == 5)"),
        rejected("calc_expr", "1 + == 2"),
        rejected("calc_expr", "1 2 == 3"),

        // calc_factor: datetime | integer | "(" calc_expr ")" | parent_attribute | cal_function | flag_ref | attribute
        accepted("calc_factor", "1 + (2 * 3) == 7", "((1 + (2 * 3)) == 7)"),
        accepted("calc_factor", "(obs:YMD + 1) <= /o/main:YMD", "((obs:YMD + 1) <= /o/main:YMD)"),
        accepted("calc_factor", "/s/t<flag>late + 1 == 2", "((/s/t<flag>late + 1) == 2)"),
        rejected("calc_factor", "1 + () == 1"),
        accepted("calc_factor", "20240101T000000", "20240101T000000"),
        accepted("calc_factor", "cal::date_to_julian(20240101)", "date_to_julian(arg:20240101) = 2460311"),
        rejected("calc_factor", "1 + (2 * 3 == 7"),
        rejected("calc_factor", "1 + (2 == 3) == 1"),
        rejected("calc_factor", "1 + (a == complete) == 2"),
        // There is no unary sign
        rejected("calc_factor", "-5"),
        rejected("calc_factor", "+5 == 5"),

        // attribute: node_path ":" name
        accepted("attribute", "/s/f/t:step >= 240", "(/s/f/t:step >= 240)"),
        accepted("attribute", "a/b:step", "a/b:step"),
        accepted("attribute", "20240101T000000:ev == set", "(20240101T000000:ev == set)"),
        accepted("attribute", "10/a:v > 1", "(10/a:v > 1)"),
        rejected("attribute", "/s/f/t: step > 1"),
        rejected("attribute", "/s/f/t :step > 1"),
        rejected("attribute", "/s/f/t: > 1"),
        rejected("attribute", "a:.x > 1"),
        // By longest match, "ge:B" is an attribute, not an operator followed by an operand
        rejected("attribute", ":A ge:B"),

        // parent_attribute: ":" name
        accepted("parent_attribute", ":YMD", ":YMD"),
        accepted("parent_attribute", ":YMD == 20240101", "(:YMD == 20240101)"),
        rejected("parent_attribute", ": YMD == 1"),
        rejected("parent_attribute", ":.x > 1"),
        rejected("parent_attribute", ": == 1"),

        // flag_ref: ( node_path | "/" ) flag flag_name
        accepted("flag_ref", "/s/t<flag>zombie", "/s/t<flag>zombie"),
        accepted("flag_ref", "/<flag>late", "/<flag>late"),
        accepted("flag_ref", "../t<flag>late", "../t<flag>late"),
        accepted("flag_ref", "10/a<flag>late", "10/a<flag>late"),
        rejected("flag_ref", "<flag>late"),
        rejected("flag_ref", ":X<flag>late"),
        rejected("flag_ref", "/s/t <flag>late"),
        rejected("flag_ref", "/s/t<flag> late"),

        // cal_function: ("cal::date_to_julian" | "cal::julian_to_date") "(" ( attribute | integer ) ")"
        accepted("cal_function",
                 "cal::date_to_julian(/o/main:YMD) == cal::date_to_julian(20240101)",
                 "(date_to_julian(arg:0) = 0 == date_to_julian(arg:20240101) = 2460311)"),
        accepted("cal_function",
                 "cal::julian_to_date(2460311) == 20240101",
                 "(julian_to_date(arg:2460311) = 20240101 == 20240101)"),
        rejected("cal_function", "cal::date_to_julian(:YMD) > 1"),
        rejected("cal_function", "cal::date_to_julian(1, 2) > 1"),
        rejected("cal_function", "cal::to_julian(1) > 1"),
        accepted("cal_function",
                 "cal::date_to_julian( 20240101 ) == 2460311",
                 "(date_to_julian(arg:20240101) = 2460311 == 2460311)"),
        rejected("cal_function", "cal::date_to_julian() > 1"),
        rejected("cal_function", "cal::Date_to_julian(1) > 1"),
        rejected("cal_function", "cal::date_to_julian(20240101T000000) > 1"),
        rejected("cal_function", "cal::date_to_julian(1 + 2) > 1"),

        // node_path: absolute_path | dot_path | dotdot_path
        accepted("node_path", "a == complete", "(a == complete)"),
        accepted("node_path", "t0 == complete", "(t0 == complete)"),
        accepted("node_path", "10/2 == complete", "(10/2 == complete)"),
        accepted("node_path", "1 == complete", "(1 == complete)"),
        accepted("node_path", "20240101T000000 == complete", "(20240101T000000 == complete)"),
        accepted("node_path", "20241301T000000 == complete", "(20241301T000000 == complete)"),
        accepted("node_path", "4294967296 == complete", "(4294967296 == complete)"),
        rejected("node_path", "/ a == complete"),
        rejected("node_path", "/s /f == complete"),

        // absolute_path: [ "/" ] name { "/"+ name }
        accepted("absolute_path", "/s/f/t == complete", "(/s/f/t == complete)"),
        accepted("absolute_path", "s/f == complete", "(s/f == complete)"),
        accepted("absolute_path", "/a//b == complete", "(/a//b == complete)"),
        accepted("absolute_path", "a//b == complete", "(a//b == complete)"),
        rejected("absolute_path", "/s/ == complete"),
        rejected("absolute_path", "// == complete"),
        rejected("absolute_path", "//a == complete"),
        rejected("absolute_path", "/ == complete"),

        // dot_path: "." "/"+ name { "/"+ name }
        accepted("dot_path", "./t == complete", "(./t == complete)"),
        accepted("dot_path", "./f/t == complete", "(./f/t == complete)"),
        accepted("dot_path", ".//t == complete", "(.//t == complete)"),
        rejected("dot_path", "./ == complete"),
        rejected("dot_path", "./../t == complete"),
        rejected("dot_path", ". == complete"),

        // dotdot_path: ".." { "/"+ ".." } { "/"+ name }
        accepted("dotdot_path", "../t == complete", "(../t == complete)"),
        accepted("dotdot_path", "../../f/t == complete", "(../../f/t == complete)"),
        accepted("dotdot_path", ".. == complete", "(.. == complete)"),
        accepted("dotdot_path", "..//../a == complete", "(..//../a == complete)"),
        accepted("dotdot_path", "../a//b == complete", "(../a//b == complete)"),
        rejected("dotdot_path", ".../t == complete"),
        accepted("dotdot_path", "../.. == complete", "(../.. == complete)"),
        rejected("dotdot_path", "../ == complete"),
        rejected("dotdot_path", "../a/../b == complete"),

        // node_state: "complete" | "aborted" | "queued" | "submitted" | "active" | "unknown"
        accepted("node_state", "a == complete", "(a == complete)"),
        accepted("node_state", "a == aborted", "(a == aborted)"),
        accepted("node_state", "a == queued", "(a == queued)"),
        accepted("node_state", "a == submitted", "(a == submitted)"),
        accepted("node_state", "a == active", "(a == active)"),
        accepted("node_state", "a == unknown", "(a == unknown)"),
        accepted("node_state", "a != complete", "(a != complete)"),
        // The keywords are not reserved: a node can be named after a state or an operator
        accepted("node_state", "complete == complete", "(complete == complete)"),
        accepted("node_state", "active == aborted", "(active == aborted)"),
        accepted("node_state", "set == complete", "(set == complete)"),
        accepted("node_state", "set/a == complete", "(set/a == complete)"),
        accepted("node_state", "nota == complete", "(nota == complete)"),
        accepted("node_state", "not == complete", "(not == complete)"),
        accepted("node_state", "and == complete", "(and == complete)"),
        accepted("node_state", "eq eq complete", "(eq == complete)"),
        accepted("node_state", "late == complete", "(late == complete)"),
        accepted("node_state", "a == complete and and == complete", "((a == complete) and (and == complete))"),
        accepted("node_state", "or == complete or or == complete", "((or == complete) or (or == complete))"),
        accepted("node_state", "not:x == 1", "(not:x == 1)"),
        rejected("node_state", "a == suspended"),
        rejected("node_state", "a == Complete"),
        rejected("node_state", "a == late"),
        rejected("node_state", "a == set"),

        // event_state: "set" | "clear"
        accepted("event_state", "a:ev == set", "(a:ev == set)"),
        accepted("event_state", "/data/get:ready == set", "(/data/get:ready == set)"),
        accepted("event_state", "a:ev == clear", "(a:ev == clear)"),
        accepted("event_state", "a:ev != set", "(a:ev != set)"),
        rejected("event_state", "a:ev == Set"),
        rejected("event_state", "a:ev == complete"),

        // flag_name: "late" | "zombie" | "archived"
        accepted("flag_name", "/s/t<flag>late", "/s/t<flag>late"),
        accepted("flag_name", "/s/t<flag>zombie", "/s/t<flag>zombie"),
        accepted("flag_name", "/s/t<flag>archived", "/s/t<flag>archived"),
        rejected("flag_name", "/s/t<flag>aborted"),
        rejected("flag_name", "/s/t<flag>Late"),

        // and: "and" | "AND" | "&&"
        accepted("and", "a==complete and b==complete", "((a == complete) and (b == complete))"),
        accepted("and", "a == complete and b == complete", "((a == complete) and (b == complete))"),
        accepted("and", "a==complete AND b==complete", "((a == complete) and (b == complete))"),
        accepted("and", "a==complete&&b==complete", "((a == complete) and (b == complete))"),
        rejected("and", "a==complete AnD b==complete"),
        rejected("and", "a==complete & b==complete"),
        accepted("and", "(a==complete)and(b==complete)", "((a == complete) and (b == complete))"),
        rejected("and", "a==complete andb==complete"),
        rejected("and", "a==completeand b==complete"),

        // or: "or" | "OR" | "||"
        accepted("or", "a==complete or b==complete", "((a == complete) or (b == complete))"),
        accepted("or", "./model == complete or ./model == aborted", "((./model == complete) or (./model == aborted))"),
        accepted("or", "a==complete OR b==complete", "((a == complete) or (b == complete))"),
        accepted("or", "a==complete||b==complete", "((a == complete) or (b == complete))"),
        rejected("or", "a==complete Or b==complete"),
        rejected("or", "a==complete | b==complete"),

        // not: "not" | "!" | "~"
        accepted("not", "not ./model == complete", "not ((./model == complete))"),
        accepted("not", "!a == complete", "! ((a == complete))"),
        accepted("not", "~a == complete", "~ ((a == complete))"),
        accepted("not", "not :X + 1 > 2", "not (((:X + 1) > 2))"),
        accepted("not", ":X == not :Y + 1", "(:X == not ((:Y + 1)))"),
        // The word form is followed by a space, a tab or a parenthesised group
        accepted("not", "not\ta == complete", "not ((a == complete))"),
        accepted("not", "not(a == complete)", "not ((a == complete))"),
        accepted("not", "!(a == complete)", "! ((a == complete))"),
        rejected("not", "NOT a == complete"),
        rejected("not", "Not a == complete"),
        accepted("not", "~(a == complete)", "~ ((a == complete))"),
        accepted("not", "not (not (a == complete))", "not (not ((a == complete)))"),
        rejected("not", "not1 == 1"),

        // eq_op: "==" | "eq" | "!=" | "ne"
        accepted("eq_op", "a eq complete", "(a == complete)"),
        accepted("eq_op", "a ne complete", "(a != complete)"),
        accepted("eq_op", "a==complete", "(a == complete)"),
        accepted("eq_op", "1 != 2", "(1 != 2)"),
        accepted("eq_op", "1 eq 1", "(1 == 1)"),
        accepted("eq_op", "1 ne 2", "(1 != 2)"),
        accepted("eq_op", "(1)eq(1)", "(1 == 1)"),
        rejected("eq_op", "a = complete"),
        rejected("eq_op", "a EQ complete"),
        rejected("eq_op", "a eqcomplete"),

        // cmp_op: eq_op | "<" | "lt" | "<=" | "le" | ">" | "gt" | ">=" | "ge"
        accepted("cmp_op", "1 < 2", "(1 < 2)"),
        accepted("cmp_op", "1 lt 2", "(1 < 2)"),
        accepted("cmp_op", "1 le 2", "(1 <= 2)"),
        accepted("cmp_op", "1 > 2", "(1 > 2)"),
        accepted("cmp_op", "1 gt 2", "(1 > 2)"),
        accepted("cmp_op", "1 >= 2", "(1 >= 2)"),
        accepted("cmp_op", "1 ge 2", "(1 >= 2)"),
        rejected("cmp_op", "1 =< 2"),
        rejected("cmp_op", "1 LT 2"),
        rejected("cmp_op", "5 le6"),
        rejected("cmp_op", "1 <> 2"),

        // arith_op: "+" | "-" | "*" | "/" | "%"
        accepted("arith_op", "1 + 2 == 3", "((1 + 2) == 3)"),
        accepted("arith_op", "3 - 2 == 1", "((3 - 2) == 1)"),
        accepted("arith_op", "2 * 3 == 6", "((2 * 3) == 6)"),
        accepted("arith_op", "10/2 == 5", "((10 / 2) == 5)"),
        accepted("arith_op", ":YMD/100 == 202401", "((:YMD / 100) == 202401)"),
        accepted("arith_op", "a:x / b:y > 1", "((a:x / b:y) > 1)"),
        accepted("arith_op", "7 % 4 == 3", "((7 % 4) == 3)"),
        // "/" is a division where no path starts: before ":", "(", "." or an integer
        accepted("arith_op", ":A/:B > 1", "((:A / :B) > 1)"),
        accepted("arith_op", ":A/(2) > 1", "((:A / 2) > 1)"),
        accepted("arith_op", ":A/./t:x > 1", "((:A / ./t:x) > 1)"),
        accepted("arith_op", ":A/../t:x > 1", "((:A / ../t:x) > 1)"),
        rejected("arith_op", ":A/2x:v > 1"),
        rejected("arith_op", "1 ^ 2 == 3"),
        rejected("arith_op", "1 ** 2 == 1"),
        rejected("arith_op", ":A /s/b:x > 1"),
        rejected("arith_op", ":A/s/b:x > 1"),
    };
    return all;
}

///
/// @brief Parses an expression with the production parser.
///
/// @param[in]  expr      Trigger/complete expression to parse.
/// @param[out] bracketed Fully-bracketed flat rendering of the resulting tree, set only when accepted.
/// @param[out] error     Diagnostic message, set only when rejected.
/// @return true when @p expr is accepted, with or without a tree; false otherwise.
///
bool parse(const std::string& expr, std::string& bracketed, std::string& error) {
    // The process-wide duplicate-AST cache is cleared before the parse, so that no tree is reused from earlier
    // parses, and again when the call returns.
    { ExprDuplicate clear_before; }
    ExprDuplicate clear_after;

    ExprParser parser(expr);
    if (!parser.doParse(error)) {
        return false;
    }
    const AstTop* ast = parser.getAst();
    if (!ast) {
        // An accepted expression without a tree is a defect of the parser, never a rejection.
        ECF_CHECKM(false, {"'", expr, "' was accepted, but the parser returned no tree"});
        bracketed = "<no tree>";
        return true;
    }
    std::ostringstream ss;
    ast->print_flat(ss, true /*add_brackets*/);
    bracketed = ss.str();
    return true;
}

} // namespace

///
/// @brief Verifies that the examples cover every production of the specification, with at least one accepted and one
///        rejected expression each.
///
ECF_TEST_CASE(test_every_production_has_accepted_and_rejected_examples) {
    std::map<std::string, std::pair<int, int>> counts; // production -> (accepted, rejected)
    for (const auto& name : productions()) {
        counts[name] = {0, 0};
    }

    for (const auto& example : examples()) {
        auto found = counts.find(example.production);
        ECF_REQUIREM(found != counts.end(),
                     {"Example '", example.expression, "' names an unknown production '", example.production, "'"});
        if (example.expected) {
            ++found->second.first;
        }
        else {
            ++found->second.second;
        }
    }

    for (const auto& [name, count] : counts) {
        ECF_CHECKM(count.first > 0, {"Production '", name, "' has no accepted example"});
        ECF_CHECKM(count.second > 0, {"Production '", name, "' has no rejected example"});
    }
}

///
/// @brief Verifies that every example is accepted or rejected as the specification states, and that the syntax tree of
///        an accepted example is written with the expected brackets.
///
ECF_TEST_CASE(test_examples_of_the_specification) {
    for (const auto& example : examples()) {
        std::string bracketed;
        std::string error;
        const bool is_accepted = parse(example.expression, bracketed, error);

        if (example.expected) {
            ECF_CHECKM(is_accepted,
                       {"[",
                        example.production,
                        "] expected '",
                        example.expression,
                        "' to be accepted, but it was rejected: ",
                        error});
            if (is_accepted) {
                ECF_CHECKM(bracketed == *example.expected,
                           {"[",
                            example.production,
                            "] '",
                            example.expression,
                            "' parsed as '",
                            bracketed,
                            "', expected '",
                            *example.expected,
                            "'"});
            }
        }
        else {
            ECF_CHECKM(!is_accepted,
                       {"[",
                        example.production,
                        "] expected '",
                        example.expression,
                        "' to be rejected, but it was accepted as '",
                        bracketed,
                        "'"});
        }
    }
}

///
/// @brief Verifies that a division or modulo by a literal zero is parsed, and then rejected by the check of the
///        expression with an error that names the zero.
///
ECF_TEST_CASE(test_division_by_a_literal_zero_is_rejected_by_the_check) {
    // The parser accepts a division by zero; the check of the definition rejects it, when the divisor is zero.
    for (const std::string expr : {"1 / 0 == 0", "7 % 0 == 0"}) {
        ExprDuplicate reclaim;
        ExprParser parser(expr);
        std::string error;
        ECF_REQUIREM(parser.doParse(error), {"expected '", expr, "' to be accepted: ", error});
        ECF_REQUIRE(parser.getAst());
        std::string check_error;
        ECF_CHECKM(!parser.getAst()->check(check_error), {"expected the check of '", expr, "' to fail"});
        ECF_CHECKM(check_error.find("zero") != std::string::npos,
                   {"expected the check of '", expr, "' to report a division by zero, got: '", check_error, "'"});
    }

    ExprDuplicate reclaim;
    ExprParser parser("1 / 2 == 0");
    std::string error;
    ECF_REQUIREM(parser.doParse(error), {"expected '1 / 2 == 0' to be accepted: ", error});
    ECF_REQUIRE(parser.getAst());
    std::string check_error;
    ECF_CHECKM(parser.getAst()->check(check_error), {"expected the check to pass: ", check_error});
}

///
/// @brief Verifies that the expression of a calendar function shows the operand as written, not its evaluated value.
///
ECF_TEST_CASE(test_function_keeps_its_source_argument) {
    // The flat rendering of a function shows the evaluated argument; its expression shows the source operand.
    const std::vector<std::pair<std::string, std::string>> cases{
        {"cal::date_to_julian(/o/main:YMD) > 1", "date_to_julian( arg:/o/main:YMD)"},
        {"cal::julian_to_date(a/b:J) > 1", "julian_to_date( arg:a/b:J)"},
        {"cal::date_to_julian(20240101) > 1", "date_to_julian( arg:20240101)"},
    };
    for (const auto& [expr, argument] : cases) {
        ExprDuplicate reclaim;
        ExprParser parser(expr);
        std::string error;
        ECF_REQUIREM(parser.doParse(error), {"expected '", expr, "' to be accepted: ", error});
        ECF_REQUIRE(parser.getAst());
        const std::string expression = parser.getAst()->expression();
        ECF_CHECKM(expression.find(argument) != std::string::npos,
                   {"expected the expression of '", expr, "' to contain '", argument, "', got '", expression, "'"});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
