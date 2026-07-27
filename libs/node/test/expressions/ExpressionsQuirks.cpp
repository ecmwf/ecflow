// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ExpressionsQuirks.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace ecf::test::expressions {

//
// Expected outcomes
//

bool ExpectedOutcome::matches(const ParseOutcome& actual) const {
    if (alternative && actual.kind == *alternative) {
        return true;
    }
    if (actual.kind != kind) {
        return false;
    }
    return kind != OutcomeKind::Accepted || actual.structure == structure;
}

ParseOutcome ExpectedOutcome::as_outcome() const {
    ParseOutcome outcome;
    outcome.kind      = kind;
    outcome.structure = structure;
    // The renderings are not part of the expectation; keep them equal for both parsers.
    outcome.flat      = structure;
    outcome.bracketed = structure;
    return outcome;
}

std::string describe(const ExpectedOutcome& expected) {
    std::string text = to_string(expected.kind);
    if (expected.alternative) {
        text += std::string(" or ") + to_string(*expected.alternative);
    }
    if (expected.kind == OutcomeKind::Accepted) {
        text += " " + escape(expected.structure);
    }
    return text;
}

bool QuirkCase::is_deviation() const {
    return !(v1.kind == v2.kind && (v1.kind != OutcomeKind::Accepted || v1.structure == v2.structure));
}

namespace {

//
// Builders of structure dumps (see dump_structure())
//

std::string top(const std::string& root) {
    return "top(" + root + ")";
}
std::string op(const std::string& type, const std::string& left, const std::string& right) {
    return type + "(" + left + "," + right + ")";
}
std::string negate(const std::string& operand) {
    return "not(" + operand + ")";
}
std::string node(const std::string& path) {
    return "node{" + path + "}";
}
std::string state(const std::string& name) {
    return "node-state{" + name + "}";
}
std::string event(const std::string& name) {
    return "event-state{" + name + "}";
}
std::string variable(const std::string& path, const std::string& name) {
    return "variable{" + path + ":" + name + "}";
}
std::string parent(const std::string& name) {
    return "parent_variable{:" + name + "}";
}
std::string integer(const std::string& value) {
    return "integer{" + value + "}";
}
std::string flag(const std::string& path, const std::string& name) {
    return "flag{" + path + "<flag>" + name + "}";
}
std::string node_is(const std::string& path, const std::string& name) {
    return op("equal", node(path), state(name));
}

ExpectedOutcome accepted(const std::string& root) {
    return {OutcomeKind::Accepted, top(root)};
}
ExpectedOutcome rejected() {
    return {OutcomeKind::Rejected, {}};
}
/// V1 crashes through undefined behaviour on some platforms, and rejects the input on others.
ExpectedOutcome crashed_or_rejected() {
    return {OutcomeKind::Crashed, {}, OutcomeKind::Rejected};
}

//
// Vocabulary
//

const std::vector<std::string> k_comparisons = {"==", "eq", "!=", "ne", "<", "lt", "<=", "le", ">", "gt", ">=", "ge"};
const std::vector<std::string> k_word_comparisons = {"eq", "ne", "lt", "le", "gt", "ge"};
const std::vector<std::string> k_node_states      = {"complete", "aborted", "queued", "submitted", "active", "unknown"};
const std::vector<std::string> k_keywords = {"complete", "aborted", "queued", "submitted", "active",   "unknown", "set",
                                             "clear",    "and",     "or",     "eq",        "ne",       "lt",      "le",
                                             "gt",       "ge",      "late",   "zombie",    "archived", "AND",     "OR"};

std::string comparison_type(const std::string& token) {
    static const std::map<std::string, std::string> types = {{"==", "equal"},
                                                             {"eq", "equal"},
                                                             {"!=", "not-equal"},
                                                             {"ne", "not-equal"},
                                                             {"<", "less-than"},
                                                             {"lt", "less-than"},
                                                             {"<=", "less-equal"},
                                                             {"le", "less-equal"},
                                                             {">", "greater-than"},
                                                             {"gt", "greater-than"},
                                                             {">=", "greater-equal"},
                                                             {"ge", "greater-equal"}};
    return types.at(token);
}

QuirkCase make(std::string input, std::string item, ExpectedOutcome v1, ExpectedOutcome v2) {
    return {std::move(input), std::move(item), std::move(v1), std::move(v2)};
}

QuirkCase agree(std::string input, std::string item, const ExpectedOutcome& both) {
    return make(std::move(input), std::move(item), both, both);
}

//
// The classes
//

QuirkClass class_and_chains() {
    QuirkClass c{"and-chains", "Every term of an and-chain is kept, without any text rewrite", "confirmed", {}};
    const std::string a = node_is("a", "complete");
    const std::string b = node_is("b", "complete");
    const std::string d = node_is("d", "complete");

    // DEVIATION: V1 drops the terms before the last comparison when a bare arithmetic term is not last.
    const std::vector<std::pair<std::string, std::string>> terms = {
        {":X + 1", op("plus", parent("X"), integer("1"))},
        {":X - 1", op("minus", parent("X"), integer("1"))},
        {":X * 2", op("multiply", parent("X"), integer("2"))},
        {":X % 2", op("modulo", parent("X"), integer("2"))},
        {"1 + 1", op("plus", integer("1"), integer("1"))},
        {"1-1", op("minus", integer("1"), integer("1"))},
    };
    for (const auto& [text, tree] : terms) {
        c.cases.push_back(make("a == complete and " + text + " and b == complete",
                               "and-chains",
                               accepted(b),
                               accepted(op("and", op("and", a, tree), b))));
        c.cases.push_back(make(text + " and a == complete and b == complete",
                               "and-chains",
                               accepted(b),
                               accepted(op("and", op("and", tree, a), b))));
        c.cases.push_back(make("a == complete and " + text + " and b == complete and d == complete",
                               "and-chains",
                               accepted(d),
                               accepted(op("and", op("and", op("and", a, tree), b), d))));
        c.cases.push_back(make("a == complete and b == complete and " + text,
                               "and-chains",
                               accepted(op("and", a, b)),
                               accepted(op("and", op("and", a, b), tree))));
    }

    // AGREEMENT: attribute names ending in "gt" do not trigger any rewrite.
    for (const std::string name : {"ev_wgt", "hgt", "xgt", "wgt"}) {
        const std::string first = op("equal", variable("/s/t", name), event("set"));
        const std::string sa    = node_is("/s/a", "complete");
        const std::string sb    = node_is("/s/b", "complete");
        const std::string sc    = node_is("/s/c", "complete");
        c.cases.push_back(agree("/s/t:" + name + " == set and /s/a == complete and /s/b == complete",
                                "and-chains",
                                accepted(op("and", op("and", first, sa), sb))));
        c.cases.push_back(
            agree("/s/t:" + name + " == set and /s/a == complete and /s/b == complete and /s/c == complete",
                  "and-chains",
                  accepted(op("and", op("and", op("and", first, sa), sb), sc))));
        c.cases.push_back(agree("/s/t:" + name + " == set and (a == complete and b == complete)",
                                "and-chains",
                                accepted(op("and", first, op("and", a, b)))));
        c.cases.push_back(agree("/s/t:" + name + " == set and @@@ and b == complete", "and-chains", rejected()));
    }

    // DEVIATION: a negated bare arithmetic expression (with an operator or a group) is kept as an and-term,
    // wherever it is in the chain; V1 accepts it only as the second of two terms after a term without negation.
    const std::string two_plus_three = op("plus", integer("2"), integer("3"));
    const std::string not_sum        = negate(two_plus_three);
    c.cases.push_back(
        make("not 1 and not 2 + 3", "and-chains", rejected(), accepted(op("and", negate(integer("1")), not_sum))));
    c.cases.push_back(
        make("not 1 and not (2 + 3)", "and-chains", rejected(), accepted(op("and", negate(integer("1")), not_sum))));
    c.cases.push_back(
        make("not a == complete and not 2 + 3", "and-chains", rejected(), accepted(op("and", negate(a), not_sum))));
    c.cases.push_back(make("a == complete and b == complete and not 2 + 3",
                           "and-chains",
                           rejected(),
                           accepted(op("and", op("and", a, b), not_sum))));
    c.cases.push_back(
        make("a == complete and :x and ~ :y + 1",
             "and-chains",
             rejected(),
             accepted(op("and", op("and", a, parent("x")), negate(op("plus", parent("y"), integer("1")))))));
    // DEVIATION: the terms that V1 drops are not checked, so V1 accepts a chain with a term that is invalid on
    // its own ("/:e1" has no node name, "20241399T999999" is no valid date and time).
    c.cases.push_back(
        make("a == complete or /:e1 and 1 and 2", "and-chains", accepted(op("or", a, integer("2"))), rejected()));
    c.cases.push_back(make("/:e1 and 1 and 2", "and-chains", accepted(integer("2")), rejected()));
    c.cases.push_back(make(
        "a == complete and 1 and 20241399T999999 % 0", "and-chains", accepted(op("and", a, integer("1"))), rejected()));
    for (const std::string sign : {"+", "-", "*"}) {
        c.cases.push_back(make(
            "a == complete and 1 and " + sign + "2", "and-chains", accepted(op("and", a, integer("1"))), rejected()));
    }
    // AGREEMENT: the same terms alone are rejected by both parsers.
    c.cases.push_back(agree("/:e1", "and-chains", rejected()));
    c.cases.push_back(agree("a == complete or /:e1", "and-chains", rejected()));
    c.cases.push_back(agree("20241399T999999 % 2", "and-chains", rejected()));
    c.cases.push_back(agree("a == complete and +2", "and-chains", rejected()));

    // AGREEMENT: the same term as the second of two terms, without an operator, compared, or after or.
    c.cases.push_back(agree("a == complete and not 2 + 3", "and-chains", accepted(op("and", a, not_sum))));
    c.cases.push_back(
        agree("not 1 and not 2", "and-chains", accepted(op("and", negate(integer("1")), negate(integer("2"))))));
    c.cases.push_back(agree(
        "not a == complete and not :y + 1 == 2",
        "and-chains",
        accepted(op("and", negate(a), negate(op("equal", op("plus", parent("y"), integer("1")), integer("2")))))));
    c.cases.push_back(agree("not 1 or not 2 + 3", "and-chains", accepted(op("or", negate(integer("1")), not_sum))));

    // DEVIATION: after an operand, with or without whitespace, a "/" directly followed by a name that is not all
    // digits starts an absolute path (longest match), so two operands follow each other without an operator.
    const std::string divided = op("divide", variable("/suite", "attrib1gt"), variable("suite/family", "attrib2"));
    c.cases.push_back(make("/suite:attrib1gt /suite/family:attrib2 == 1",
                           "and-chains",
                           accepted(op("equal", divided, integer("1"))),
                           rejected()));
    c.cases.push_back(
        make(":A /suite/b:x > 1",
             "and-chains",
             accepted(op("greater-than", op("divide", parent("A"), variable("suite/b", "x")), integer("1"))),
             rejected()));
    c.cases.push_back(
        make(":A/suite/b:x > 1",
             "and-chains",
             accepted(op("greater-than", op("divide", parent("A"), variable("suite/b", "x")), integer("1"))),
             rejected()));
    c.cases.push_back(
        make("a:x/b:y > 1",
             "and-chains",
             accepted(op("greater-than", op("divide", variable("a", "x"), variable("b", "y")), integer("1"))),
             rejected()));
    // AGREEMENT: a "/" followed by whitespace, by ":" or by a name of digits only, is a division.
    c.cases.push_back(
        agree("a:x / b:y > 1",
              "and-chains",
              accepted(op("greater-than", op("divide", variable("a", "x"), variable("b", "y")), integer("1")))));
    c.cases.push_back(agree(":YMD/100 > 0",
                            "and-chains",
                            accepted(op("greater-than", op("divide", parent("YMD"), integer("100")), integer("0")))));
    c.cases.push_back(agree(
        ":A/:B > 1", "and-chains", accepted(op("greater-than", op("divide", parent("A"), parent("B")), integer("1")))));
    const std::string a_over_x = op("divide", parent("A"), variable("suite/b", "x"));
    c.cases.push_back(agree(":A / suite/b:x > 1", "and-chains", accepted(op("greater-than", a_over_x, integer("1")))));
    c.cases.push_back(
        agree(":A / /suite/b:x > 1",
              "and-chains",
              accepted(op("greater-than", op("divide", parent("A"), variable("/suite/b", "x")), integer("1")))));
    c.cases.push_back(agree(":YMD /100 > 0",
                            "and-chains",
                            accepted(op("greater-than", op("divide", parent("YMD"), integer("100")), integer("0")))));
    c.cases.push_back(agree(":A /:B > 1",
                            "and-chains",
                            accepted(op("greater-than", op("divide", parent("A"), parent("B")), integer("1")))));
    return c;
}

QuirkClass class_negated_head() {
    QuirkClass c{"negated-head",
                 "head [(and | or) subexpression]: a negated head is followed by a subexpression",
                 "confirmed",
                 {}};
    const std::string a                                                = node_is("a", "complete");
    const std::string b                                                = node_is("b", "complete");
    const std::string d                                                = node_is("c", "complete");
    const std::vector<std::pair<std::string, std::string>> connectives = {{"and", "or"}, {"AND", "OR"}, {"&&", "||"}};
    for (const std::string n : {"not ", "! ", "~ ", "!", "~"}) {
        for (const auto& [conj, disj] : connectives) {
            // A negated comparison followed by "and (group)" is accepted.
            c.cases.push_back(agree(n + "a == complete " + conj + " (b == complete " + disj + " c == complete)",
                                    "negated-head",
                                    accepted(op("and", negate(a), op("or", b, d)))));
            // The subexpression after a negated group is right-recursive.
            const std::string group = (n == "not " ? std::string("not (") : n + "(") + "a == complete)";
            c.cases.push_back(agree(group + " " + conj + " b == complete " + disj + " c == complete",
                                    "negated-head",
                                    accepted(op("and", negate(a), op("or", b, d)))));
        }
    }
    return c;
}

QuirkClass class_keyword_shaped_names() {
    QuirkClass c{"keyword-shaped-names",
                 "Keyword-shaped words are node names in a node path (no reserved words)",
                 "confirmed",
                 {}};
    for (const auto& keyword : k_keywords) {
        c.cases.push_back(
            agree(keyword + " == complete", "keyword-shaped-names", accepted(node_is(keyword, "complete"))));
        c.cases.push_back(agree(keyword + " != aborted",
                                "keyword-shaped-names",
                                accepted(op("not-equal", node(keyword), state("aborted")))));
        c.cases.push_back(
            agree(keyword + "/a == complete", "keyword-shaped-names", accepted(node_is(keyword + "/a", "complete"))));
        c.cases.push_back(agree(
            "/s/" + keyword + " == complete", "keyword-shaped-names", accepted(node_is("/s/" + keyword, "complete"))));
    }
    return c;
}

QuirkClass class_whitespace() {
    QuirkClass c{
        "whitespace", "Only space and tab are whitespace; \\n, \\r, \\v and \\f are rejected", "confirmed", {}};
    const std::vector<std::pair<std::string, std::string>> bases = {
        {"a == complete and b == complete", op("and", node_is("a", "complete"), node_is("b", "complete"))},
        {":X + 1 > 2 or 1",
         op("or", op("greater-than", op("plus", parent("X"), integer("1")), integer("2")), integer("1"))},
    };
    for (const std::string ws : {"\n", "\r", "\v", "\f"}) {
        for (const auto& [base, tree] : bases) {
            c.cases.push_back(make(ws + base, "whitespace", accepted(tree), rejected()));
            c.cases.push_back(make(base + ws, "whitespace", accepted(tree), rejected()));
            for (std::size_t i = 0; i < base.size(); ++i) {
                if (base[i] == ' ') {
                    std::string input = base;
                    input[i]          = ws[0];
                    c.cases.push_back(make(input, "whitespace", accepted(tree), rejected()));
                }
            }
        }
    }
    return c;
}

QuirkClass class_suspended_state() {
    QuirkClass c{"suspended-state", "suspended is not a node state", "confirmed", {}};
    for (const std::string name : {"a", "b", "t1", "x_1"}) {
        for (const std::string eq : {"==", "eq"}) {
            c.cases.push_back(make(name + " " + eq + " suspended",
                                   "suspended-state",
                                   accepted(op("equal", node(name), state("suspended"))),
                                   rejected()));
        }
        c.cases.push_back(agree(name + " != suspended", "suspended-state", rejected()));
        c.cases.push_back(agree(name + " ne suspended", "suspended-state", rejected()));
    }
    for (const std::string path : {"/s/a", "./a", "../a"}) {
        c.cases.push_back(agree(path + " == suspended", "suspended-state", rejected()));
    }
    return c;
}

QuirkClass class_single_lexemes() {
    QuirkClass c{"single-lexemes",
                 "A node path, an attribute and a flag reference are single lexemes, without interior whitespace",
                 "confirmed",
                 {}};
    for (const std::string ws : {" ", "\t"}) {
        for (const std::string& path : {"/" + ws + "a", "/a/" + ws + "b", "/s/" + ws + "a/b"}) {
            c.cases.push_back(
                make(path + " == complete", "single-lexemes", accepted(node_is(path, "complete")), rejected()));
        }
        for (const std::string path : {"a", "/s/a", "../a"}) {
            c.cases.push_back(make(path + ":" + ws + "b == 1",
                                   "single-lexemes",
                                   accepted(op("equal", variable(path, "b"), integer("1"))),
                                   rejected()));
            for (const std::string name : {"late", "zombie", "archived"}) {
                for (const std::string& form :
                     {ws + "<flag>" + name, "<flag>" + ws + name, ws + "<flag>" + ws + name}) {
                    c.cases.push_back(make(path + form, "single-lexemes", accepted(flag(path, name)), rejected()));
                }
            }
        }
        // Whitespace after the colon of a parent attribute.
        c.cases.push_back(make(
            ":" + ws + "X > 1", "single-lexemes", accepted(op("greater-than", parent("X"), integer("1"))), rejected()));
        c.cases.push_back(make("a == complete and :" + ws + "X == 1",
                               "single-lexemes",
                               accepted(op("and", node_is("a", "complete"), op("equal", parent("X"), integer("1")))),
                               rejected()));
        // Agreements: whitespace before a separator is rejected by V1 as well.
        c.cases.push_back(agree("/a" + ws + "/b == complete", "single-lexemes", rejected()));
        c.cases.push_back(agree("a" + ws + ":b == 1", "single-lexemes", rejected()));
    }
    return c;
}

QuirkClass class_bare_node_path() {
    QuirkClass c{"bare-node-path", "A bare node path is not an operand", "confirmed", {}};
    for (const std::string path : {"a", "/s/a", "./a", "../a", "1.5"}) {
        for (const auto& cmp : k_comparisons) {
            c.cases.push_back(agree(path + " " + cmp + " 1", "bare-node-path", rejected()));
        }
        for (const std::string arith : {"+", "-", "*", "/", "%"}) {
            c.cases.push_back(agree(path + " " + arith + " 1 > 0", "bare-node-path", rejected()));
        }
        c.cases.push_back(agree("1 < " + path, "bare-node-path", rejected()));
        c.cases.push_back(agree(path, "bare-node-path", rejected()));
    }
    return c;
}

QuirkClass class_digit_led_names() {
    QuirkClass c{"digit-led-names",
                 "A digit-led name is a name: 12:ev and 20240101T000000:x are attributes, 12<flag>late is a flag",
                 "confirmed",
                 {}};
    for (const std::string name : {"1", "12", "007", "20240101", "20240101T000000"}) {
        c.cases.push_back(make(name + ":ev", "digit-led-names", rejected(), accepted(variable(name, "ev"))));
        c.cases.push_back(make("1 > " + name + ":ev",
                               "digit-led-names",
                               rejected(),
                               accepted(op("greater-than", integer("1"), variable(name, "ev")))));
        c.cases.push_back(make(name + ":b != 1",
                               "digit-led-names",
                               rejected(),
                               accepted(op("not-equal", variable(name, "b"), integer("1")))));
        c.cases.push_back(make(
            name + ":x == 1", "digit-led-names", rejected(), accepted(op("equal", variable(name, "x"), integer("1")))));
        c.cases.push_back(make(name + "<flag>late", "digit-led-names", rejected(), accepted(flag(name, "late"))));
        c.cases.push_back(make("1 > " + name + "<flag>zombie",
                               "digit-led-names",
                               rejected(),
                               accepted(op("greater-than", integer("1"), flag(name, "zombie")))));
    }
    // AGREEMENT: a digit-led name after a "/" was already a name in V1.
    c.cases.push_back(agree("/s/12<flag>late", "digit-led-names", accepted(flag("/s/12", "late"))));
    c.cases.push_back(agree("../12<flag>zombie", "digit-led-names", accepted(flag("../12", "zombie"))));
    return c;
}

QuirkClass class_integer_glued_to_slash() {
    QuirkClass c{"integer-glued-to-slash",
                 "An integer glued to / is a division, unless the path is followed by : or <flag> (longest match)",
                 "confirmed",
                 {}};
    const std::string ten_by_two = op("divide", integer("10"), integer("2"));
    // AGREEMENT: a plain integer-led path is not an operand, so the only reading is a division.
    for (const std::string input : {"10/2 == 5", "10 /2 == 5", "10/ 2 == 5", "10 / 2 == 5"}) {
        c.cases.push_back(agree(input, "integer-glued-to-slash", accepted(op("equal", ten_by_two, integer("5")))));
    }
    c.cases.push_back(agree(":YMD - 20240101/100 > 0",
                            "integer-glued-to-slash",
                            accepted(op("greater-than",
                                        op("divide", op("minus", parent("YMD"), integer("20240101")), integer("100")),
                                        integer("0")))));
    c.cases.push_back(agree("100/:X != 2",
                            "integer-glued-to-slash",
                            accepted(op("not-equal", op("divide", integer("100"), parent("X")), integer("2")))));
    // AGREEMENT: before a node state or an event state, the only reading is a node path or an attribute.
    c.cases.push_back(agree("10/2 == complete", "integer-glued-to-slash", accepted(node_is("10/2", "complete"))));
    c.cases.push_back(
        agree("12/archive eq complete", "integer-glued-to-slash", accepted(node_is("12/archive", "complete"))));
    c.cases.push_back(
        agree("10/a:ev == set", "integer-glued-to-slash", accepted(op("equal", variable("10/a", "ev"), event("set")))));
    // DEVIATION: an integer-led path followed by ":" or "<flag>" is one attribute or flag reference.
    c.cases.push_back(make("10/a:v > 1",
                           "integer-glued-to-slash",
                           accepted(op("greater-than", op("divide", integer("10"), variable("a", "v")), integer("1"))),
                           accepted(op("greater-than", variable("10/a", "v"), integer("1")))));
    c.cases.push_back(
        make("10/a/b:v > 1",
             "integer-glued-to-slash",
             accepted(op("greater-than", op("divide", integer("10"), variable("a/b", "v")), integer("1"))),
             accepted(op("greater-than", variable("10/a/b", "v"), integer("1")))));
    c.cases.push_back(make("10/a<flag>late",
                           "integer-glued-to-slash",
                           accepted(op("divide", integer("10"), flag("a", "late"))),
                           accepted(flag("10/a", "late"))));
    c.cases.push_back(make("10/2:v > 1",
                           "integer-glued-to-slash",
                           rejected(),
                           accepted(op("greater-than", variable("10/2", "v"), integer("1")))));
    return c;
}

QuirkClass class_comparison_chains() {
    QuirkClass c{"comparison-chains", "Comparisons do not chain", "confirmed", {}};
    for (const auto& first : k_comparisons) {
        for (const auto& second : k_comparisons) {
            const std::string two =
                op(comparison_type(second), op(comparison_type(first), integer("1"), integer("2")), integer("3"));
            c.cases.push_back(
                make("1 " + first + " 2 " + second + " 3", "comparison-chains", accepted(two), rejected()));
            for (const auto& third : k_comparisons) {
                c.cases.push_back(make("1 " + first + " 2 " + second + " 3 " + third + " 4",
                                       "comparison-chains",
                                       accepted(op(comparison_type(third), two, integer("4"))),
                                       rejected()));
            }
        }
    }
    c.cases.push_back(make(":A == 1 == 1",
                           "comparison-chains",
                           accepted(op("equal", op("equal", parent("A"), integer("1")), integer("1"))),
                           rejected()));
    c.cases.push_back(make(":A == ! 1 == 1",
                           "comparison-chains",
                           accepted(op("equal", op("equal", parent("A"), negate(integer("1"))), integer("1"))),
                           rejected()));
    // V1 crashes when the three operands of a chain of two comparisons are arithmetic expressions, or
    // rejects the input on the platforms where the undefined behaviour does not crash it.
    for (const auto& cmp : k_comparisons) {
        c.cases.push_back(
            make("1 + 2 " + cmp + " 1 + 2 == 1 + 2", "comparison-chains", crashed_or_rejected(), rejected()));
        c.cases.push_back(
            make(":A + 1 < :A * 2 " + cmp + " 1 - 2", "comparison-chains", crashed_or_rejected(), rejected()));
    }
    // A doubled equality operator is a single comparison in V1 only when it is written "====".
    c.cases.push_back(
        make("1====1", "comparison-chains", accepted(op("equal", integer("1"), integer("1"))), rejected()));
    c.cases.push_back(
        make("1 ==== 1", "comparison-chains", accepted(op("equal", integer("1"), integer("1"))), rejected()));
    c.cases.push_back(make("a====complete", "comparison-chains", accepted(node_is("a", "complete")), rejected()));
    for (const std::string input : {"1 == == 1", "1!=!=1", "a == == complete", ":X >= >= 1"}) {
        c.cases.push_back(agree(input, "comparison-chains", rejected()));
    }
    return c;
}

QuirkClass class_paths_and_doubled_words() {
    QuirkClass c{"paths-and-doubled-words",
                 "\"/\"+ in absolute and .. paths; .. and ../.. are paths; doubled operators and states are rejected",
                 "confirmed",
                 {}};
    for (const std::string path : {"/a//b", "a//b", "..//../a", "../a//b", "/a///b", "../../a//b"}) {
        c.cases.push_back(agree(path + " == complete", "paths-and-doubled-words", accepted(node_is(path, "complete"))));
        c.cases.push_back(agree(
            path + ":v == 1", "paths-and-doubled-words", accepted(op("equal", variable(path, "v"), integer("1")))));
    }
    for (const std::string path : {"..", "../..", "../../..", "..//.."}) {
        c.cases.push_back(
            make(path + " == complete", "paths-and-doubled-words", rejected(), accepted(node_is(path, "complete"))));
        c.cases.push_back(
            make(path + " eq aborted", "paths-and-doubled-words", rejected(), accepted(node_is(path, "aborted"))));
        c.cases.push_back(make(path + ":v == 1",
                               "paths-and-doubled-words",
                               rejected(),
                               accepted(op("equal", variable(path, "v"), integer("1")))));
    }
    for (const std::string path : {"./a//b", ".//a", "./a///b", ".//a//b"}) {
        c.cases.push_back(
            make(path + " == complete", "paths-and-doubled-words", rejected(), accepted(node_is(path, "complete"))));
        c.cases.push_back(make(path + ":v == 1",
                               "paths-and-doubled-words",
                               rejected(),
                               accepted(op("equal", variable(path, "v"), integer("1")))));
    }

    const std::string a = node_is("a", "complete");
    const std::string b = node_is("b", "complete");
    for (const std::string conj : {"and &&", "and AND"}) {
        c.cases.push_back(make("a == complete " + conj + " b == complete",
                               "paths-and-doubled-words",
                               accepted(op("and", a, b)),
                               rejected()));
    }
    for (const std::string disj : {"or ||", "or OR"}) {
        c.cases.push_back(make("a == complete " + disj + " b == complete",
                               "paths-and-doubled-words",
                               accepted(op("or", a, b)),
                               rejected()));
    }
    c.cases.push_back(make("a:b == set clear",
                           "paths-and-doubled-words",
                           accepted(op("equal", variable("a", "b"), event("clear"))),
                           rejected()));
    // Agreements: V1 rejects these doubled words as well.
    for (const std::string doubled : {"and and", "AND &&", "&& and", "OR ||", "|| or", "and and &&", "or or ||"}) {
        c.cases.push_back(agree("a == complete " + doubled + " b == complete", "paths-and-doubled-words", rejected()));
    }
    c.cases.push_back(agree("a:b == clear set", "paths-and-doubled-words", rejected()));
    c.cases.push_back(agree("a == complete complete", "paths-and-doubled-words", rejected()));
    return c;
}

QuirkClass class_word_form_not() {
    QuirkClass c{
        "word-form-not", "The word-form not is followed by a space, a tab or a parenthesised group", "confirmed", {}};
    const std::string a                                           = node_is("a", "complete");
    const std::string b                                           = node_is("b", "complete");
    const std::vector<std::pair<std::string, std::string>> groups = {
        {"(a == complete)", a},
        {"(1)", integer("1")},
        {"(:X > 1)", op("greater-than", parent("X"), integer("1"))},
        {"(a == complete or b == complete)", op("or", a, b)},
    };
    for (const auto& [group, tree] : groups) {
        c.cases.push_back(make("not" + group, "word-form-not", rejected(), accepted(negate(tree))));
        c.cases.push_back(agree("!" + group, "word-form-not", accepted(negate(tree))));
    }
    c.cases.push_back(
        make("not\ta == complete", "word-form-not", accepted(node_is("not\ta", "complete")), accepted(negate(a))));
    c.cases.push_back(make("not\t(a == complete)", "word-form-not", rejected(), accepted(negate(a))));
    c.cases.push_back(make("not\t:X", "word-form-not", rejected(), accepted(negate(parent("X")))));
    for (const std::string path : {"not/s/f", "not/a", "not/not"}) {
        c.cases.push_back(
            agree(path + " != unknown", "word-form-not", accepted(op("not-equal", node(path), state("unknown")))));
        c.cases.push_back(agree(path + " == complete", "word-form-not", accepted(node_is(path, "complete"))));
    }

    // When no comparison follows the word not, not is the name of a node (there is no reserved word).
    const std::string not_complete = node_is("not", "complete");
    const std::string not_active   = op("not-equal", node("not"), state("active"));
    c.cases.push_back(agree("not == complete", "word-form-not", accepted(not_complete)));
    c.cases.push_back(agree("not eq complete", "word-form-not", accepted(not_complete)));
    c.cases.push_back(agree("not\tne active", "word-form-not", accepted(not_active)));
    c.cases.push_back(agree("!not == complete", "word-form-not", accepted(negate(not_complete))));
    c.cases.push_back(agree("not not == complete", "word-form-not", accepted(negate(not_complete))));
    c.cases.push_back(
        agree("not:ev == set", "word-form-not", accepted(op("equal", variable("not", "ev"), event("set")))));
    c.cases.push_back(make("not != active", "word-form-not", rejected(), accepted(not_active)));
    c.cases.push_back(make("not ne active", "word-form-not", rejected(), accepted(not_active)));
    c.cases.push_back(
        make("not == complete and a == complete", "word-form-not", rejected(), accepted(op("and", not_complete, a))));
    c.cases.push_back(
        make("a == complete and not == complete", "word-form-not", rejected(), accepted(op("and", a, not_complete))));
    c.cases.push_back(
        make("not == complete or a == complete", "word-form-not", rejected(), accepted(op("or", not_complete, a))));
    return c;
}

QuirkClass class_name_characters() {
    QuirkClass c{"name-characters", "A name is ASCII letters, digits, _ and ., not starting with .", "confirmed", {}};
    c.cases.push_back(agree("/s/t\xc3\xa2"
                            "che == complete",
                            "name-characters",
                            rejected()));
    c.cases.push_back(agree(":x\xff > 1", "name-characters", rejected()));
    c.cases.push_back(agree("a:\xc3\xa9 == 1", "name-characters", rejected()));
    c.cases.push_back(agree("/s/\x80 == complete", "name-characters", rejected()));
    // The V1 fast path accepts any byte in a bare left operand.
    for (const std::string name : {"a\x80",
                                   "t\xc3\xa2"
                                   "che",
                                   "\xc3\xa9t\xc3\xa9",
                                   "x\xff"}) {
        c.cases.push_back(
            make(name + " == complete", "name-characters", accepted(node_is(name, "complete")), rejected()));
    }
    c.cases.push_back(agree(":.x > 1", "name-characters", rejected()));
    c.cases.push_back(agree("a:.x > 1", "name-characters", rejected()));
    c.cases.push_back(agree("/s/.x == complete", "name-characters", rejected()));
    c.cases.push_back(agree(":.x", "name-characters", rejected()));
    return c;
}

QuirkClass class_longest_match() {
    QuirkClass c{"longest-match", "Longest match: a word followed by : and a name is an attribute", "confirmed", {}};
    for (const auto& word : k_word_comparisons) {
        const std::string type = comparison_type(word);
        c.cases.push_back(
            make(":A " + word + ":B", "longest-match", accepted(op(type, parent("A"), parent("B"))), rejected()));
        c.cases.push_back(
            make("1 " + word + ":v", "longest-match", accepted(op(type, integer("1"), parent("v"))), rejected()));
    }
    const std::string first = op("equal", variable("a", "b"), integer("1"));
    for (const std::string conj : {"and", "AND"}) {
        c.cases.push_back(
            make("a:b == 1 " + conj + ":V", "longest-match", accepted(op("and", first, parent("V"))), rejected()));
    }
    for (const std::string disj : {"or", "OR"}) {
        c.cases.push_back(
            make("a:b == 1 " + disj + ":V", "longest-match", accepted(op("or", first, parent("V"))), rejected()));
    }
    c.cases.push_back(make("~ 20240101T000000 eq:X",
                           "longest-match",
                           accepted(negate(op("equal", "instant{20240101T000000}", parent("X")))),
                           rejected()));
    for (const std::string word : {"set", "clear"}) {
        c.cases.push_back(make("a:b == " + word + ":x",
                               "longest-match",
                               rejected(),
                               accepted(op("equal", variable("a", "b"), variable(word, "x")))));
    }
    return c;
}

QuirkClass class_foreign_characters() {
    QuirkClass c{"foreign-characters", "Characters outside the grammar, including NUL, are rejected", "confirmed", {}};
    for (const char ch : std::string("$%,;'\"`?@#[]{}^\\")) {
        const std::string name = std::string("a") + ch + "b";
        c.cases.push_back(
            make(name + " == complete", "foreign-characters", accepted(node_is(name, "complete")), rejected()));
    }
    c.cases.push_back(
        make("%NODE% == complete", "foreign-characters", accepted(node_is("%NODE%", "complete")), rejected()));
    c.cases.push_back(make(")==aborted", "foreign-characters", accepted(node_is(")", "aborted")), rejected()));
    c.cases.push_back(
        make(std::string("a == complete\0", 14), "foreign-characters", accepted(node_is("a", "complete")), rejected()));
    c.cases.push_back(make(std::string("1\0", 2), "foreign-characters", accepted(integer("1")), rejected()));
    c.cases.push_back(make(std::string("a == complete\0 and b == complete", 32),
                           "foreign-characters",
                           accepted(node_is("a", "complete")),
                           rejected()));
    return c;
}

QuirkClass class_integer_overflow() {
    QuirkClass c{"integer-overflow",
                 "An integer beyond the range of int is rejected with an error, never an exception",
                 "confirmed",
                 {}};
    for (const std::string input : {"3000000000 > 1",
                                    "2147483648 == 1",
                                    "99999999999",
                                    ":V == 99999999999",
                                    "a:v == 99999999999",
                                    "1 + 4294967296 > 0",
                                    "cal::date_to_julian(99999999999) == 1",
                                    "cal::julian_to_date(3000000000) == 1"}) {
        c.cases.push_back(agree(input, "integer-overflow", rejected()));
    }
    return c;
}

} // namespace

const std::vector<QuirkClass>& quirk_catalogue() {
    static const std::vector<QuirkClass> catalogue = {class_and_chains(),
                                                      class_negated_head(),
                                                      class_integer_glued_to_slash(),
                                                      class_keyword_shaped_names(),
                                                      class_whitespace(),
                                                      class_suspended_state(),
                                                      class_single_lexemes(),
                                                      class_bare_node_path(),
                                                      class_digit_led_names(),
                                                      class_comparison_chains(),
                                                      class_paths_and_doubled_words(),
                                                      class_word_form_not(),
                                                      class_name_characters(),
                                                      class_longest_match(),
                                                      class_foreign_characters(),
                                                      class_integer_overflow()};
    return catalogue;
}

const QuirkClass& quirk_class(const std::string& id) {
    for (const auto& quirks : quirk_catalogue()) {
        if (quirks.id == id) {
            return quirks;
        }
    }
    throw std::out_of_range("no quirk class " + id);
}

std::vector<std::string> check_quirk_class(const QuirkClass& quirks, RunOptions options) {
    std::vector<std::string> inputs;
    inputs.reserve(quirks.cases.size());
    for (const auto& quirk : quirks.cases) {
        inputs.push_back(quirk.input);
    }
    options.report_all = true;
    options.classifier = classify_plainly;

    // Failed checks of the recorded V1 outcomes and of the classification come first: they are errors
    // of the catalogue, whereas failed V2 checks are the differences still to be implemented.
    std::vector<std::string> failures;
    std::vector<std::string> v2_failures;
    std::vector<bool> seen(quirks.cases.size(), false);
    run_differential(ListSource(inputs), options, [&](const Difference& d) {
        const QuirkCase& quirk = quirks.cases[d.index];
        seen[d.index]          = true;
        const char* kind       = quirk.is_deviation() ? "DEVIATION" : "AGREEMENT";
        if (!quirk.v1.matches(d.v1)) {
            failures.push_back(std::string(kind) + " " + quirk.item + " '" + escape(quirk.input) + "': V1 gives " +
                               to_string(d.v1.kind) + " " + escape(d.v1.structure) + ", recorded " +
                               describe(quirk.v1));
        }
        if (!quirk.v2.matches(d.v2)) {
            v2_failures.push_back(std::string(kind) + " " + quirk.item + " '" + escape(quirk.input) + "': V2 gives " +
                                  to_string(d.v2.kind) + " " + escape(d.v2.structure) + ", specification " +
                                  describe(quirk.v2));
        }
    });
    for (std::size_t i = 0; i < seen.size(); ++i) {
        if (!seen[i]) {
            failures.push_back("'" + escape(quirks.cases[i].input) + "': no outcome reported");
        }
    }

    // The classification of the differential runs must recognise each case.
    for (const auto& quirk : quirks.cases) {
        const Classification c =
            classify_against_specification(quirk.input, quirk.v1.as_outcome(), quirk.v2.as_outcome());
        if (quirk.is_deviation()) {
            if (c.verdict != Verdict::ExpectedDeviation || c.label != "expected deviation " + quirk.item) {
                failures.push_back("DEVIATION " + quirk.item + " '" + escape(quirk.input) + "': classified '" +
                                   c.label + "', expected 'expected deviation " + quirk.item + "'");
            }
        }
        else if (c.verdict != Verdict::Agree) {
            failures.push_back("AGREEMENT " + quirk.item + " '" + escape(quirk.input) + "': classified '" + c.label +
                               "', expected no difference");
        }
    }
    failures.insert(failures.end(), v2_failures.begin(), v2_failures.end());
    return failures;
}

//
// Classification
//

namespace {

///
/// @brief A parsed structure dump: a type, a leaf value and the operands.
///
struct Tree
{
    std::string type;
    std::string value; ///< The text between braces, for a leaf.
    std::vector<Tree> children;
};

Tree parse_tree(const std::string& text, std::size_t& i) {
    Tree tree;
    while (i < text.size() && text[i] != '(' && text[i] != '{' && text[i] != ',' && text[i] != ')') {
        tree.type += text[i++];
    }
    if (i < text.size() && text[i] == '{') {
        // Leaf values can contain any byte but a closing brace followed by a delimiter of the dump.
        ++i;
        std::size_t depth = 0;
        while (i < text.size()) {
            const char ch = text[i];
            if (ch == '}' && depth == 0 &&
                (i + 1 == text.size() || text[i + 1] == ',' || text[i + 1] == ')' || text[i + 1] == '(')) {
                break;
            }
            tree.value += ch;
            ++i;
        }
        ++i;
        if (tree.type == "function" && i < text.size() && text[i] == '(') {
            ++i;
            tree.children.push_back(parse_tree(text, i));
            ++i;
        }
        return tree;
    }
    if (i < text.size() && text[i] == '(') {
        ++i;
        tree.children.push_back(parse_tree(text, i));
        while (i < text.size() && text[i] == ',') {
            ++i;
            tree.children.push_back(parse_tree(text, i));
        }
        ++i; // ')'
    }
    return tree;
}

Tree parse_tree(const std::string& text) {
    std::size_t i = 0;
    return parse_tree(text, i);
}

bool is_comparison(const std::string& type) {
    return type == "equal" || type == "not-equal" || type == "less-than" || type == "less-equal" ||
           type == "greater-than" || type == "greater-equal";
}

bool is_arithmetic_or_not(const std::string& type) {
    return type == "plus" || type == "minus" || type == "multiply" || type == "divide" || type == "modulo" ||
           type == "not";
}

template <typename Predicate>
bool any_node(const Tree& tree, Predicate&& predicate) {
    if (predicate(tree)) {
        return true;
    }
    return std::any_of(
        tree.children.begin(), tree.children.end(), [&](const Tree& child) { return any_node(child, predicate); });
}

bool has_comparison_below(const Tree& tree) {
    for (const auto& child : tree.children) {
        if (is_comparison(child.type)) {
            return true;
        }
        if (is_arithmetic_or_not(child.type) && has_comparison_below(child)) {
            return true;
        }
    }
    return false;
}

bool is_leaf_with_path(const Tree& tree) {
    return tree.type == "node" || tree.type == "variable" || tree.type == "flag";
}

void collect_leaves(const Tree& tree, std::vector<std::string>& leaves) {
    if (tree.children.empty()) {
        leaves.push_back(tree.type + "{" + tree.value + "}");
    }
    for (const auto& child : tree.children) {
        collect_leaves(child, leaves);
    }
}

bool is_name_char(char ch) {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) != 0 || ch == '_' || ch == '.';
}

bool is_word_char(char ch) {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) != 0 || ch == '_';
}

///
/// @brief Splits an input into rough tokens: words, and runs of symbol characters, at whitespace.
///
std::vector<std::string> rough_tokens(const std::string& input) {
    std::vector<std::string> tokens;
    std::string current;
    auto flush = [&] {
        if (!current.empty()) {
            tokens.push_back(current);
            current.clear();
        }
    };
    for (std::size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (ch == ' ' || ch == '\t') {
            flush();
        }
        else if (ch == '(' || ch == ')') {
            flush();
            tokens.emplace_back(1, ch);
        }
        else if (!current.empty() && is_name_char(current.back()) != is_name_char(ch) && ch != ':' &&
                 current.back() != ':' && ch != '/' && current.back() != '/') {
            flush();
            current += ch;
        }
        else {
            current += ch;
        }
    }
    flush();
    return tokens;
}

bool is_boolean_operator(const std::string& token) {
    return token == "and" || token == "AND" || token == "&&" || token == "or" || token == "OR" || token == "||";
}

bool is_comparison_operator(const std::string& token) {
    return std::find(k_comparisons.begin(), k_comparisons.end(), token) != k_comparisons.end();
}

//
// Deviations: each predicate tells whether the deviation applies and whether V2 conforms.
//

struct Deviation
{
    const char* item;
    bool (*applies)(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2);
    bool (*conforms)(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2);
};

bool accepted_by(const ParseOutcome& outcome) {
    return outcome.kind == OutcomeKind::Accepted;
}

bool v2_rejects(const std::string&, const ParseOutcome&, const ParseOutcome& v2) {
    return v2.kind == OutcomeKind::Rejected;
}

bool v2_accepts(const std::string&, const ParseOutcome&, const ParseOutcome& v2) {
    return accepted_by(v2);
}

/// A NUL byte that V1 treats as the end of the input.
bool nul_byte_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    return accepted_by(v1) && input.find('\0') != std::string::npos;
}

/// A line break, carriage return, vertical tab or form feed that V1 skips.
bool line_break_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    return accepted_by(v1) && input.find_first_of("\n\r\v\f") != std::string::npos;
}

/// Suspended used as a node state.
bool suspended_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome&) {
    return accepted_by(v1) && v1.structure.find("node-state{suspended}") != std::string::npos;
}

/// The word "not" followed by a tab, which V1 reads as part of a name or rejects.
bool not_tab_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2) {
    std::size_t at = input.find("not\t");
    while (at != std::string::npos && at > 0 && is_name_char(input[at - 1])) {
        at = input.find("not\t", at + 1);
    }
    if (at == std::string::npos) {
        return false;
    }
    if (accepted_by(v1)) {
        return any_node(parse_tree(v1.structure), [](const Tree& t) {
            return is_leaf_with_path(t) && t.value.find("not\t") != std::string::npos;
        });
    }
    return accepted_by(v2);
}
/// The word form not directly followed by a parenthesised group, rejected by V1.
/// The word not as the name of a node, rejected by V1 outside its fast path.
bool node_named_not_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    return v1.kind == OutcomeKind::Rejected && accepted_by(v2) && v2.structure.find("node{not}") != std::string::npos;
}

bool not_group_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (v1.kind != OutcomeKind::Rejected || !accepted_by(v2)) {
        return false;
    }
    for (std::size_t at = input.find("not("); at != std::string::npos; at = input.find("not(", at + 1)) {
        if (at == 0 || !is_name_char(input[at - 1])) {
            return true;
        }
    }
    return false;
}
bool not_tab_conforms(const std::string&, const ParseOutcome&, const ParseOutcome& v2) {
    return accepted_by(v2) && v2.structure.find("not(") != std::string::npos;
}

/// A byte from 0x80 upwards in a name that the V1 fast path accepts.
bool non_ascii_name_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome&) {
    return accepted_by(v1) && any_node(parse_tree(v1.structure), [](const Tree& t) {
               return is_leaf_with_path(t) && std::any_of(t.value.begin(), t.value.end(), [](char ch) {
                          return static_cast<unsigned char>(ch) >= 0x80;
                      });
           });
}

/// Whitespace inside a node path, an attribute or a flag reference.
bool interior_whitespace_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    if (!accepted_by(v1)) {
        return false;
    }
    const Tree tree = parse_tree(v1.structure);
    if (any_node(tree, [](const Tree& t) {
            return is_leaf_with_path(t) && t.value.find_first_of(" \t") != std::string::npos;
        })) {
        return true;
    }
    for (std::size_t i = 0; i + 1 < input.size(); ++i) {
        // Whitespace after the colon of a node attribute or of a parent attribute ("::" is not a colon of either).
        if (input[i] == ':' && (i == 0 || input[i - 1] != ':') && (input[i + 1] == ' ' || input[i + 1] == '\t')) {
            return true;
        }
    }
    for (std::size_t at = input.find("<flag>"); at != std::string::npos; at = input.find("<flag>", at + 1)) {
        const bool before = at > 0 && (input[at - 1] == ' ' || input[at - 1] == '\t');
        const bool after  = at + 6 < input.size() && (input[at + 6] == ' ' || input[at + 6] == '\t');
        if (before || after) {
            return true;
        }
    }
    return false;
}

/// A character outside the grammar in a node path that the V1 fast path accepts.
bool foreign_character_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome&) {
    return accepted_by(v1) && any_node(parse_tree(v1.structure), [](const Tree& t) {
               return t.type == "node" && std::any_of(t.value.begin(), t.value.end(), [](char ch) {
                          return !is_name_char(ch) && ch != '/';
                      });
           });
}

/// A doubled equality operator written "====", accepted by V1 as a single comparison.
bool doubled_equality_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    return accepted_by(v1) && input.find("====") != std::string::npos;
}

/// Tells whether the input chains two comparisons: two comparison operators at the same bracket depth, with no
/// boolean operator between them at that depth. The test reads the input, since V1 may keep only a fragment of a
/// chain in its tree.
bool chains_comparisons(const std::string& input) {
    std::string text = input;
    // A flag reference is one operand ("and<flag>late" is not the operator "and").
    for (std::size_t at = text.find("<flag>"); at != std::string::npos; at = text.find("<flag>")) {
        text.replace(at, 6, "_flag_");
    }
    // A comparison or boolean symbol glued to an operand (">/s/a", "<:x", "&&/s/a") is split from it.
    std::string spaced;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if ((ch == '&' || ch == '|') && i + 1 < text.size() && text[i + 1] == ch) {
            spaced += ' ';
            spaced += ch;
            spaced += ch;
            spaced += ' ';
            ++i;
        }
        else if (ch == '<' || ch == '>' || ((ch == '=' || ch == '!') && i + 1 < text.size() && text[i + 1] == '=')) {
            spaced += ' ';
            spaced += ch;
            if (i + 1 < text.size() && text[i + 1] == '=') {
                spaced += '=';
                ++i;
            }
            spaced += ' ';
        }
        else {
            spaced += ch;
        }
    }
    // An operator word glued to a path ("or/s/a", "ne/s/a:x") is the operator followed by the path, since "/" is an
    // operator symbol that delimits a keyword.
    std::vector<std::string> tokens;
    for (const auto& token : rough_tokens(spaced)) {
        bool split = false;
        for (const std::string word : {"and", "AND", "or", "OR", "eq", "ne", "lt", "le", "gt", "ge"}) {
            if (token.size() > word.size() && token.compare(0, word.size(), word) == 0 && token[word.size()] == '/') {
                tokens.push_back(word);
                tokens.push_back(token.substr(word.size()));
                split = true;
                break;
            }
        }
        if (!split) {
            tokens.push_back(token);
        }
    }
    std::vector<std::size_t> counts(1, 0);
    bool expect_operand = true;
    for (const auto& token : tokens) {
        if (token == "(") {
            counts.push_back(0);
            expect_operand = true;
        }
        else if (token == ")") {
            if (counts.size() > 1) {
                counts.pop_back();
            }
            expect_operand = false;
        }
        else if (is_boolean_operator(token) || token.find("&&") != std::string::npos ||
                 token.find("||") != std::string::npos) {
            counts.back()  = 0;
            expect_operand = true;
        }
        else if (token == "not" || token == "!" || token == "~") {
            expect_operand = true;
        }
        else if (is_comparison_operator(token) && std::isalpha(static_cast<unsigned char>(token[0])) != 0 &&
                 expect_operand) {
            // A word-form comparison where an operand is expected is a node name ("eq == complete").
            expect_operand = false;
        }
        else if (is_comparison_operator(token) || token.find("==") != std::string::npos ||
                 token.find("!=") != std::string::npos || token.find("<=") != std::string::npos ||
                 token.find(">=") != std::string::npos || token == "<" || token == ">") {
            if (++counts.back() >= 2) {
                return true;
            }
            expect_operand = true;
        }
        else {
            const char last = token.back();
            expect_operand  = !(is_name_char(last) || last == ')');
        }
    }
    return false;
}

/// A comparison chained to another comparison, accepted by V1 or crashing it.
bool chained_comparison_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    if (accepted_by(v1)) {
        return chains_comparisons(input) || any_node(parse_tree(v1.structure), [](const Tree& t) {
                   return is_comparison(t.type) && has_comparison_below(t);
               });
    }
    return v1.kind == OutcomeKind::Crashed && chains_comparisons(input);
}

/// Doubled boolean operators or doubled event states, accepted by V1.
bool doubled_word_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    if (!accepted_by(v1)) {
        return false;
    }
    const auto tokens = rough_tokens(input);
    for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
        const bool next_is_name = i + 2 < tokens.size() && is_comparison_operator(tokens[i + 2]);
        if (is_boolean_operator(tokens[i]) && is_boolean_operator(tokens[i + 1]) && !next_is_name) {
            return true;
        }
        const bool event_i    = tokens[i] == "set" || tokens[i] == "clear";
        const bool event_next = tokens[i + 1] == "set" || tokens[i + 1] == "clear";
        if (event_i && event_next && !next_is_name) {
            return true;
        }
    }
    return false;
}

/// A path starting with "./" and containing repeated separators (such as ./a//b), accepted by V2 and
/// rejected by V1.
bool dot_path_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (v1.kind != OutcomeKind::Rejected || !accepted_by(v2)) {
        return false;
    }
    return any_node(parse_tree(v2.structure), [](const Tree& t) {
        if (!is_leaf_with_path(t)) {
            return false;
        }
        const std::string path = t.value.substr(0, t.value.find_first_of(":<"));
        return path.rfind("./", 0) == 0 && path.find("//") != std::string::npos;
    });
}

/// A parent path made of ".." only (such as .. or ../..), accepted by V2 and rejected by V1.
bool dotdot_path_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (v1.kind != OutcomeKind::Rejected || !accepted_by(v2)) {
        return false;
    }
    return any_node(parse_tree(v2.structure), [](const Tree& t) {
        if (!is_leaf_with_path(t)) {
            return false;
        }
        std::string path = t.value.substr(0, t.value.find_first_of(":<"));
        if (path.size() < 2 || path.rfind("..", 0) != 0) {
            return false;
        }
        for (const char ch : path) {
            if (ch != '.' && ch != '/') {
                return false;
            }
        }
        return path.size() >= 2 && path.compare(path.size() - 2, 2, "..") == 0;
    });
}

/// An integer-led node path followed by ":" or "<flag>", read by V2 as one attribute or flag reference.
bool integer_led_path_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (!accepted_by(v2)) {
        return false;
    }
    return any_node(parse_tree(v2.structure), [&v1](const Tree& t) {
        if (!is_leaf_with_path(t)) {
            return false;
        }
        const std::size_t end = t.value.find_first_of(":<");
        if (end == std::string::npos || t.value.empty() || t.value[0] < '0' || t.value[0] > '9' ||
            t.value.find('/') >= end) {
            return false;
        }
        // V1 reads the same operand only before an event state, where no other reading exists.
        return !accepted_by(v1) || v1.structure.find("{" + t.value + "}") == std::string::npos;
    });
}

/// A word-form operator glued to ":" after an operand, accepted by V1 or crashing it; by longest match,
/// the word starts an attribute.
bool glued_word_operator_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome&) {
    if (!accepted_by(v1) && v1.kind != OutcomeKind::Crashed) {
        return false;
    }
    static const std::vector<std::string> words = {"eq", "ne", "lt", "le", "gt", "ge", "and", "AND", "or", "OR"};
    for (const auto& word : words) {
        for (std::size_t at = input.find(word); at != std::string::npos; at = input.find(word, at + 1)) {
            const std::size_t glue = at + word.size();
            if (at == 0 || is_name_char(input[at - 1]) || glue + 1 >= input.size() || input[glue] != ':' ||
                !is_word_char(input[glue + 1])) {
                continue;
            }
            if (input[at - 1] == ')') {
                return true;
            }
            // An operand ends before the word.
            std::size_t k = at;
            while (k > 0 && (input[k - 1] == ' ' || input[k - 1] == '\t')) {
                --k;
            }
            if (k == at || k == 0) {
                continue;
            }
            if (input[k - 1] == ')') {
                return true;
            }
            // The word before must be an operand, not an operator word such as "not" or "le".
            std::size_t w = k;
            while (w > 0 && is_name_char(input[w - 1])) {
                --w;
            }
            const std::string previous = input.substr(w, k - w);
            if (!previous.empty() && previous != "not" &&
                std::find(words.begin(), words.end(), previous) == words.end()) {
                return true;
            }
        }
    }
    return false;
}

/// An event-state word glued to ":" read as an attribute (set:x), accepted by V2 and rejected by V1.
bool state_word_attribute_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (v1.kind != OutcomeKind::Rejected || !accepted_by(v2)) {
        return false;
    }
    return any_node(parse_tree(v2.structure), [](const Tree& t) {
        return t.type == "variable" && (t.value.rfind("set:", 0) == 0 || t.value.rfind("clear:", 0) == 0);
    });
}

/// An attribute or a flag reference of a digit-led node name, accepted by V2 and rejected by V1.
bool digit_led_name_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (v1.kind != OutcomeKind::Rejected || !accepted_by(v2)) {
        return false;
    }
    return any_node(parse_tree(v2.structure), [](const Tree& t) {
        return (t.type == "variable" || t.type == "flag") && !t.value.empty() &&
               std::isdigit(static_cast<unsigned char>(t.value[0])) != 0;
    });
}

/// An operand, then "/" directly followed by a name that is not all digits, read by V1 as a division.
bool path_after_operand_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (!accepted_by(v1)) {
        return false;
    }
    for (std::size_t at = input.find('/'); at != std::string::npos; at = input.find('/', at + 1)) {
        if (at == 0) {
            continue;
        }
        if (input[at - 1] != ' ' && input[at - 1] != '\t') {
            // Without whitespace, the "/" ends an operand only after the name of an attribute (a:x/b:y, :A/s/b:x),
            // of a flag (a<flag>late/b:x) or after a closing bracket; after any other name, it continues a node
            // path (a/b).
            std::size_t name = at;
            while (name > 0 && is_name_char(input[name - 1])) {
                --name;
            }
            const bool after_attribute = name < at && name > 0 &&
                                         ((input[name - 1] == ':' && (name < 2 || input[name - 2] != ':')) ||
                                          (name >= 6 && input.compare(name - 6, 6, "<flag>") == 0));
            // An all-digit name that starts an operand is read by V1 as an integer dividend (10/a); by longest
            // match, it starts a node path, which differs from V1 only where V2 then rejects the expression.
            bool after_integer = !accepted_by(v2) && name < at &&
                                 (name == 0 || !(input[name - 1] == '/' || input[name - 1] == '.' ||
                                                 input[name - 1] == ':' || input[name - 1] == '>'));
            for (std::size_t q = name; after_integer && q < at; ++q) {
                after_integer = input[q] >= '0' && input[q] <= '9';
            }
            if (!after_attribute && !after_integer && input[at - 1] != ')') {
                continue;
            }
            if (at + 1 >= input.size() || input[at + 1] == '.' || !is_name_char(input[at + 1])) {
                continue;
            }
            for (std::size_t q = at + 1; q < input.size() && is_name_char(input[q]); ++q) {
                if (input[q] < '0' || input[q] > '9') {
                    return true;
                }
            }
            continue;
        }
        std::size_t end = at;
        while (end > 0 && (input[end - 1] == ' ' || input[end - 1] == '\t')) {
            --end;
        }
        if (end == 0 || !(is_name_char(input[end - 1]) || input[end - 1] == ')')) {
            continue;
        }
        std::size_t word = end;
        while (word > 0 && is_name_char(input[word - 1])) {
            --word;
        }
        const std::string before = input.substr(word, end - word);
        if (before == "and" || before == "AND" || before == "or" || before == "OR" || before == "not" ||
            before == "eq" || before == "ne" || before == "lt" || before == "le" || before == "gt" || before == "ge") {
            continue;
        }
        if (at + 1 >= input.size() || input[at + 1] == '.' || !is_name_char(input[at + 1])) {
            continue;
        }
        for (std::size_t q = at + 1; q < input.size() && is_name_char(input[q]); ++q) {
            if (input[q] < '0' || input[q] > '9') {
                return true;
            }
        }
    }
    return false;
}

/// Tells whether the input holds a term that is invalid on its own: an attribute of "/" without a node name
/// ("/:e1"), a date and time out of range ("20241399T999999"), or a term led by an arithmetic operator ("and +2").
bool has_term_invalid_alone(const std::string& input) {
    for (const std::string word : {"and", "AND", "&&"}) {
        for (std::size_t at = input.find(word); at != std::string::npos; at = input.find(word, at + 1)) {
            std::size_t next = at + word.size();
            if (std::isalpha(static_cast<unsigned char>(word[0])) != 0 &&
                ((at > 0 && is_name_char(input[at - 1])) || (next < input.size() && is_name_char(input[next])))) {
                continue;
            }
            while (next < input.size() && (input[next] == ' ' || input[next] == '\t')) {
                ++next;
            }
            if (next < input.size() && std::string("+-*%").find(input[next]) != std::string::npos) {
                return true;
            }
        }
    }
    for (std::size_t at = input.find("/:"); at != std::string::npos; at = input.find("/:", at + 1)) {
        if (at == 0 || !is_name_char(input[at - 1])) {
            return true;
        }
    }
    // A date and time is eight digits, "T" and six digits, delimited by characters that are not part of a name.
    const auto all_digits = [](const std::string& text) {
        return std::all_of(text.begin(), text.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
    };
    for (std::size_t at = input.find('T'); at != std::string::npos; at = input.find('T', at + 1)) {
        if (at < 8 || at + 7 > input.size() || (at > 8 && is_name_char(input[at - 9])) ||
            (at + 7 < input.size() && is_name_char(input[at + 7]))) {
            continue;
        }
        const std::string date = input.substr(at - 8, 8);
        const std::string time = input.substr(at + 1, 6);
        if (!all_digits(date) || !all_digits(time)) {
            continue;
        }
        const int month  = std::stoi(date.substr(4, 2));
        const int day    = std::stoi(date.substr(6, 2));
        const int hour   = std::stoi(time.substr(0, 2));
        const int minute = std::stoi(time.substr(2, 2));
        const int second = std::stoi(time.substr(4, 2));
        if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59) {
            return true;
        }
    }
    return false;
}

/// A chain whose dropped terms V1 does not check, accepted by V1 although a term is invalid on its own.
bool unchecked_dropped_term_applies(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (!accepted_by(v1) || accepted_by(v2)) {
        return false;
    }
    const bool has_and = input.find("and") != std::string::npos || input.find("AND") != std::string::npos ||
                         input.find("&&") != std::string::npos;
    return has_and && has_term_invalid_alone(input);
}

/// A negated bare arithmetic expression as an and-term, rejected by V1 and accepted by V2.
bool negated_arithmetic_term_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (v1.kind != OutcomeKind::Rejected || !accepted_by(v2)) {
        return false;
    }
    static const std::vector<std::string> arithmetic = {"plus", "minus", "multiply", "divide", "modulo"};
    return any_node(parse_tree(v2.structure), [](const Tree& t) {
        if (t.type != "and") {
            return false;
        }
        for (const auto& term : t.children) {
            if (term.type == "not" && term.children.size() == 1 &&
                std::find(arithmetic.begin(), arithmetic.end(), term.children[0].type) != arithmetic.end()) {
                return true;
            }
        }
        return false;
    });
}

/// V1 drops terms of an and-chain that V2 keeps.
bool dropped_terms_applies(const std::string&, const ParseOutcome& v1, const ParseOutcome& v2) {
    if (!accepted_by(v1) || !accepted_by(v2)) {
        return false;
    }
    std::vector<std::string> l1;
    std::vector<std::string> l2;
    collect_leaves(parse_tree(v1.structure), l1);
    collect_leaves(parse_tree(v2.structure), l2);
    std::sort(l1.begin(), l1.end());
    std::sort(l2.begin(), l2.end());
    return l1.size() < l2.size() && std::includes(l2.begin(), l2.end(), l1.begin(), l1.end()) &&
           v2.structure.find("and(") != std::string::npos;
}

const std::vector<Deviation>& deviations() {
    static const std::vector<Deviation> list = {
        {"foreign-characters", nul_byte_applies, v2_rejects},
        {"whitespace", line_break_applies, v2_rejects},
        {"suspended-state", suspended_applies, v2_rejects},
        {"integer-glued-to-slash", integer_led_path_applies, v2_accepts},
        {"word-form-not", not_tab_applies, not_tab_conforms},
        {"word-form-not", not_group_applies, not_tab_conforms},
        {"word-form-not", node_named_not_applies, v2_accepts},
        {"name-characters", non_ascii_name_applies, v2_rejects},
        {"single-lexemes", interior_whitespace_applies, v2_rejects},
        {"foreign-characters", foreign_character_applies, v2_rejects},
        {"comparison-chains", chained_comparison_applies, v2_rejects},
        {"comparison-chains", doubled_equality_applies, v2_rejects},
        {"paths-and-doubled-words", doubled_word_applies, v2_rejects},
        {"paths-and-doubled-words", dotdot_path_applies, v2_accepts},
        {"paths-and-doubled-words", dot_path_applies, v2_accepts},
        {"longest-match", glued_word_operator_applies, v2_rejects},
        {"longest-match", state_word_attribute_applies, v2_accepts},
        {"digit-led-names", digit_led_name_applies, v2_accepts},
        {"and-chains", dropped_terms_applies, v2_accepts},
        {"and-chains", negated_arithmetic_term_applies, v2_accepts},
        {"and-chains", unchecked_dropped_term_applies, v2_rejects},
        {"and-chains", path_after_operand_applies, v2_rejects},
    };
    return list;
}

} // namespace

Classification
classify_against_specification(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2) {
    const std::string cause = difference_cause(v1, v2);
    const bool differs      = !cause.empty();

    for (const auto& deviation : deviations()) {
        if (!deviation.applies(input, v1, v2)) {
            continue;
        }
        if (!differs) {
            return {Verdict::MissingDeviation, std::string("missing deviation ") + deviation.item};
        }
        if (deviation.conforms(input, v1, v2)) {
            return {Verdict::ExpectedDeviation, std::string("expected deviation ") + deviation.item};
        }
        return {Verdict::Unexplained, std::string("unexplained: ") + deviation.item + " with V2 " + to_string(v2.kind)};
    }

    if (differs) {
        return {Verdict::Unexplained, "unexplained: " + cause};
    }
    return {};
}

} // namespace ecf::test::expressions
