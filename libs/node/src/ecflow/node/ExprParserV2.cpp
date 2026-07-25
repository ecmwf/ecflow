// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// @file ExprParserV2.cpp
/// @brief Handcrafted recursive-descent parser for trigger and complete expressions.
///
/// @details The parser follows, production by production, the grammar of
/// docs/ug/user_manual/expression_spec.rst and the ordered alternatives of the Boost.Spirit
/// grammar of ExprParserV1.cpp:
///
///   expression    : subexpression
///   subexpression : head [ (and | or) subexpression ]
///   head          : and_expr | [ not ] "(" subexpression ")"
///   and_expr      : [ not ] comparison { and [ not ] comparison }
///   comparison    : node_path eq_op node_state
///                 | attribute eq_op event_state
///                 | calc_expr [ cmp_op [ not ] calc_expr ]
///   calc_expr     : calc_factor { arith_op calc_factor }
///   calc_factor   : datetime | integer | attribute | "(" calc_expr ")" | flag_ref
///                 | parent_attribute | cal_function
///
/// The parser reads the characters directly. The lexical helpers return the extent of a word, a
/// node path, an attribute or a flag reference; they never classify a word as a keyword. Each
/// production decides, by its position in the grammar, whether a word is a node name, a state or
/// an operator, so that a node may be named after a keyword (complete == complete).
///
/// Alternatives are tried in order; a failed alternative restores the position and returns an
/// empty result, without throwing. The nodes of the abstract syntax tree are owned by
/// std::unique_ptr until the complete tree is handed over.
///

#include "ecflow/node/ExprParserV2.hpp"

#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/DState.hpp"
#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/ExprDuplicate.hpp"
#include "ecflow/node/Flag.hpp"

namespace ecf::expression::v2 {

namespace {

//
// Character classes
//

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

// The name characters are ASCII only: bytes from 0x80 upwards are outside the grammar.
bool is_name_start(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_name_char(char c) {
    return is_name_start(c) || c == '.';
}

// Whitespace is a space or a tab; line breaks and other control characters are outside the grammar.
bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

bool is_arith_op(char c) {
    return c == '+' || c == '-' || c == '*' || c == '/' || c == '%';
}

///
/// @brief Holds the result of a production: a subtree, or nothing when the production does not match.
///
/// @details A subtree can be syntactically valid and still carry a deferred error, such as an
/// integer beyond the range of int or an invalid date/time instant. The error is reported only when
/// the subtree is part of the final tree, since an alternative that is later abandoned must not
/// reject the expression.
///
struct Parsed
{
    std::unique_ptr<Ast> ast;
    std::string deferred_error; ///< Empty, or the first semantic error found in the subtree.

    explicit operator bool() const noexcept { return static_cast<bool>(ast); }
};

Parsed leaf(std::unique_ptr<Ast> ast) {
    return Parsed{std::move(ast), {}};
}

// Builds a binary node; the deferred error of the left operand takes precedence.
Parsed binary(std::unique_ptr<AstRoot> root, Parsed left, Parsed right) {
    std::string error = left.deferred_error.empty() ? std::move(right.deferred_error) : std::move(left.deferred_error);
    root->addChild(left.ast.release());
    root->addChild(right.ast.release());
    return Parsed{std::move(root), std::move(error)};
}

// Wraps an operand in a negation, if there is one.
Parsed negated(std::unique_ptr<AstNot> negation, Parsed operand) {
    if (!negation) {
        return operand;
    }
    negation->addChild(operand.ast.release());
    return Parsed{std::move(negation), std::move(operand.deferred_error)};
}

///
/// @brief Parses one expression text into an AstTop.
///
/// @details Every production either matches, advancing the position and returning a subtree, or
/// does not match, leaving the position where it was and returning an empty Parsed. The furthest
/// position at which an alternative failed is recorded, with what was expected there, to build the
/// error message.
///
class Parser {
public:
    ///
    /// @brief Constructs a parser over the given text.
    ///
    /// @param[in] text The expression text; referenced, it must outlive the parser.
    ///
    explicit Parser(const std::string& text)
        : s_(text),
          n_(text.size()) {}

    ///
    /// @brief Parses the whole text.
    ///
    /// @param[out] error The reason of the rejection; untouched on success.
    /// @return The tree, or nullptr when the text is rejected.
    ///
    std::unique_ptr<AstTop> parse(std::string& error) {
        Parsed body = parse_subexpression();
        if (body) {
            skip_blanks();
            if (pos_ != n_) {
                expected(pos_, "'and', 'or' or the end of the expression");
                body = Parsed{};
            }
        }
        if (!body) {
            error = syntax_error();
            return nullptr;
        }
        if (!body.deferred_error.empty()) {
            error = "Parsing failed: " + body.deferred_error;
            return nullptr;
        }
        auto top = std::make_unique<AstTop>();
        top->addChild(body.ast.release());
        if (!top->is_valid_ast(error)) {
            return nullptr;
        }
        return top;
    }

private:
    //
    // Boolean structure
    //

    // subexpression : head [ (and | or) subexpression ]
    //
    // The tail is right-recursive: a run of heads joined by and/or groups to the right, whereas the
    // and-chain inside a head groups to the left.
    Parsed parse_subexpression() {
        Parsed head = parse_head();
        if (!head) {
            return head;
        }
        const std::size_t before = pos_;
        skip_blanks();
        std::unique_ptr<AstRoot> op = match_and();
        if (!op) {
            op = match_or();
        }
        if (!op) {
            pos_ = before;
            return head;
        }
        Parsed rest = parse_subexpression();
        if (!rest) {
            pos_ = before;
            return head;
        }
        return binary(std::move(op), std::move(head), std::move(rest));
    }

    // head : and_expr | [ not ] "(" subexpression ")"
    //
    // The and-chain is tried first, so that a parenthesised arithmetic operand, such as
    // (:X + 1) == 2, is read as part of a comparison.
    Parsed parse_head() {
        if (Parsed chain = parse_and_expr()) {
            return chain;
        }
        return parse_group();
    }

    // [ not ] "(" subexpression ")"
    Parsed parse_group() {
        const std::size_t start          = pos_;
        std::unique_ptr<AstNot> negation = match_not();
        skip_blanks();
        if (!at(pos_, '(')) {
            expected(pos_, "'('");
            pos_ = start;
            return {};
        }
        ++pos_;
        Parsed inner = parse_subexpression();
        if (inner) {
            skip_blanks();
            if (at(pos_, ')')) {
                ++pos_;
                return negated(std::move(negation), std::move(inner));
            }
            expected(pos_, "')'");
        }
        pos_ = start;
        return {};
    }

    // and_expr : [ not ] comparison { and [ not ] comparison }
    //
    // The chain groups to the left and keeps every term. An "and" that is not followed by a
    // comparison (for example, by a parenthesised boolean group) is left to parse_subexpression().
    Parsed parse_and_expr() {
        Parsed chain = parse_negatable_comparison();
        if (!chain) {
            return chain;
        }
        for (;;) {
            const std::size_t before = pos_;
            skip_blanks();
            std::unique_ptr<AstRoot> op = match_and();
            if (!op) {
                pos_ = before;
                break;
            }
            Parsed term = parse_negatable_comparison();
            if (!term) {
                pos_ = before;
                break;
            }
            chain = binary(std::move(op), std::move(chain), std::move(term));
        }
        return chain;
    }

    // [ not ] comparison
    //
    // When no comparison follows a negation, the negation is dropped and the comparison is tried from the start:
    // there is no reserved word, so in "not == complete" the word not is the name of a node.
    Parsed parse_negatable_comparison() {
        const std::size_t start          = pos_;
        std::unique_ptr<AstNot> negation = match_not();
        Parsed comparison                = parse_comparison();
        if (!comparison && negation) {
            pos_       = start;
            negation   = nullptr;
            comparison = parse_comparison();
        }
        if (!comparison) {
            pos_ = start;
            return comparison;
        }
        return negated(std::move(negation), std::move(comparison));
    }

    //
    // Comparisons
    //

    // comparison : node_path eq_op node_state | attribute eq_op event_state | calc_expr [ ... ]
    Parsed parse_comparison() {
        if (Parsed state = parse_node_state_comparison()) {
            return state;
        }
        if (Parsed event = parse_event_state_comparison()) {
            return event;
        }
        return parse_calc_comparison();
    }

    // node_path eq_op node_state
    //
    // This is the only position in which a bare node path is an operand.
    Parsed parse_node_state_comparison() {
        const std::size_t start = pos_;
        skip_blanks();
        const std::size_t path_start = pos_;
        const std::size_t path_end   = node_path_end(pos_);
        if (path_end == pos_) {
            pos_ = start;
            return {};
        }
        pos_ = path_end;
        skip_blanks();
        std::unique_ptr<AstRoot> op = match_equality_op();
        if (op) {
            skip_blanks();
            if (std::unique_ptr<Ast> state = match_node_state()) {
                return binary(std::move(op),
                              leaf(std::make_unique<AstNode>(s_.substr(path_start, path_end - path_start))),
                              leaf(std::move(state)));
            }
            expected(pos_, "a node state");
        }
        pos_ = start;
        return {};
    }

    // attribute eq_op event_state
    Parsed parse_event_state_comparison() {
        const std::size_t start = pos_;
        skip_blanks();
        Parsed attribute = parse_attribute();
        if (attribute) {
            skip_blanks();
            if (std::unique_ptr<AstRoot> op = match_equality_op()) {
                skip_blanks();
                if (std::unique_ptr<Ast> state = match_event_state()) {
                    return binary(std::move(op), std::move(attribute), leaf(std::move(state)));
                }
            }
        }
        pos_ = start;
        return {};
    }

    // calc_expr [ cmp_op [ not ] calc_expr ]
    //
    // A comparison does not chain: a second comparison operator is left unparsed, so that the
    // expression is rejected.
    Parsed parse_calc_comparison() {
        Parsed left = parse_calc_expr();
        if (!left) {
            return left;
        }
        const std::size_t before = pos_;
        skip_blanks();
        std::unique_ptr<AstRoot> op = match_comparison_op();
        if (!op) {
            pos_ = before;
            return left;
        }
        std::unique_ptr<AstNot> negation = match_not();
        Parsed right                     = parse_calc_expr();
        if (!right) {
            pos_ = before;
            return left;
        }
        return binary(std::move(op), std::move(left), negated(std::move(negation), std::move(right)));
    }

    //
    // Arithmetic
    //

    // calc_expr : calc_factor { arith_op calc_factor }, all operators of equal precedence, grouped to the left.
    Parsed parse_calc_expr() {
        Parsed left = parse_calc_factor();
        if (!left) {
            return left;
        }
        for (;;) {
            const std::size_t before = pos_;
            skip_blanks();
            if (absolute_path_follows(pos_)) {
                pos_ = before;
                break;
            }
            std::unique_ptr<AstRoot> op = match_arith_op();
            if (!op) {
                pos_ = before;
                break;
            }
            Parsed right = parse_calc_factor();
            if (!right) {
                pos_ = before;
                break;
            }
            left = binary(std::move(op), std::move(left), std::move(right));
        }
        return left;
    }

    // calc_factor : datetime | integer | attribute | "(" calc_expr ")" | flag_ref | parent_attribute | cal_function
    Parsed parse_calc_factor() {
        const std::size_t start = pos_;
        skip_blanks();
        if (digit_led_path_is_attribute()) {
            if (Parsed attribute = parse_attribute()) {
                return attribute;
            }
        }
        if (digit_led_path_is_flag_ref()) {
            if (Parsed flag = parse_flag_ref()) {
                return flag;
            }
        }
        if (Parsed datetime = parse_datetime()) {
            return datetime;
        }
        if (Parsed integer = parse_integer()) {
            return integer;
        }
        if (Parsed attribute = parse_attribute()) {
            return attribute;
        }
        if (Parsed group = parse_calc_group()) {
            return group;
        }
        if (Parsed flag = parse_flag_ref()) {
            return flag;
        }
        if (Parsed parent = parse_parent_attribute()) {
            return parent;
        }
        if (Parsed function = parse_cal_function()) {
            return function;
        }
        // There is no unary sign: a leading arithmetic operator never starts an operand.
        expected(pos_, "an operand");
        pos_ = start;
        return {};
    }

    // A name that starts with a digit is a name. By longest match, a path that starts with such a name and is
    // immediately followed by ":" and a name is an attribute (12:ev, 10/a:v, 10/2:v), and is not read as the
    // integer 10 followed by a division. Without ":" or "<flag>", an integer glued to "/" (10/2) remains an
    // integer followed by a division, since a bare node path is not an operand.
    bool digit_led_path_is_attribute() const {
        if (pos_ >= n_ || !is_digit(s_[pos_])) {
            return false;
        }
        const std::size_t end = node_path_end(pos_);
        return end > pos_ && at(end, ':') && end + 1 < n_ && is_name_start(s_[end + 1]);
    }

    // The same rule for a flag reference: 10/a<flag>late is the flag late of the node 10/a.
    bool digit_led_path_is_flag_ref() const {
        if (pos_ >= n_ || !is_digit(s_[pos_])) {
            return false;
        }
        const std::size_t end = node_path_end(pos_);
        return end > pos_ && literal_at(end, "<flag>");
    }

    // datetime : 8 digits "T" 6 digits, as a complete word
    Parsed parse_datetime() {
        if (pos_ + 15 > n_) {
            return {};
        }
        for (std::size_t i = 0; i < 15; ++i) {
            const char c = s_[pos_ + i];
            if (i == 8 ? c != 'T' : !is_digit(c)) {
                return {};
            }
        }
        if (pos_ + 15 < n_ && is_name_char(s_[pos_ + 15])) {
            return {};
        }
        const std::string text = s_.substr(pos_, 15);
        pos_ += 15;
        try {
            return leaf(std::make_unique<AstInstant>(ecf::Instant::parse(text)));
        }
        catch (const std::exception& e) {
            // Placeholder operand: the deferred error rejects the expression if the instant is kept.
            return Parsed{std::make_unique<AstInteger>(0), e.what()};
        }
    }

    // integer : digit { digit }, as a complete word whose value fits in 32 unsigned bits
    Parsed parse_integer() {
        std::size_t end     = pos_;
        std::uint64_t value = 0;
        while (end < n_ && is_digit(s_[end])) {
            value = value * 10 + static_cast<std::uint64_t>(s_[end] - '0');
            if (value > 0xFFFFFFFFULL) {
                return {};
            }
            ++end;
        }
        if (end == pos_ || (end < n_ && is_name_char(s_[end]))) {
            return {};
        }
        const std::size_t start = pos_;
        pos_                    = end;
        if (value > 0x7FFFFFFFULL) {
            return Parsed{std::make_unique<AstInteger>(0),
                          "the integer " + s_.substr(start, end - start) + " is beyond the range of int"};
        }
        return leaf(std::make_unique<AstInteger>(static_cast<int>(value)));
    }

    // attribute : node_path ":" name, without whitespace
    Parsed parse_attribute() {
        const std::size_t path_end = node_path_end(pos_);
        if (path_end == pos_ || !at(path_end, ':')) {
            return {};
        }
        const std::size_t name_start = path_end + 1;
        const std::size_t end        = name_end(name_start);
        if (end == name_start) {
            expected(name_start, "an attribute name");
            return {};
        }
        auto variable =
            std::make_unique<AstVariable>(s_.substr(pos_, path_end - pos_), s_.substr(name_start, end - name_start));
        pos_ = end;
        return leaf(std::move(variable));
    }

    // "(" calc_expr ")"
    //
    // A group that is not an arithmetic operand is a boolean group; such failures are remembered by
    // position, so that deeply nested boolean groups are not explored again at every level.
    Parsed parse_calc_group() {
        if (!at(pos_, '(')) {
            return {};
        }
        const std::size_t start = pos_;
        if (!failed_calc_groups_.empty() && failed_calc_groups_[start]) {
            return {};
        }
        ++pos_;
        Parsed inner = parse_calc_expr();
        if (inner) {
            skip_blanks();
            if (at(pos_, ')')) {
                ++pos_;
                return inner;
            }
        }
        if (failed_calc_groups_.empty()) {
            failed_calc_groups_.assign(n_, false);
        }
        failed_calc_groups_[start] = true;
        pos_                       = start;
        return {};
    }

    // flag_ref : ( node_path | "/" ) "<flag>" flag_name, without whitespace
    Parsed parse_flag_ref() {
        static constexpr std::string_view tag = "<flag>";
        std::size_t path_end                  = node_path_end(pos_);
        if (path_end == pos_) {
            if (!at(pos_, '/')) {
                return {};
            }
            path_end = pos_ + 1; // the root of the definition
        }
        if (!literal_at(path_end, tag)) {
            return {};
        }
        const std::size_t name_start = path_end + tag.size();
        for (const std::string_view name : {"late", "zombie", "archived"}) {
            if (word_at(name_start, name)) {
                auto flag = std::make_unique<AstFlag>(s_.substr(pos_, path_end - pos_),
                                                      ecf::Flag::string_to_flag_type(std::string(name)));
                pos_      = name_start + name.size();
                return leaf(std::move(flag));
            }
        }
        expected(name_start, "a flag name (late, zombie or archived)");
        return {};
    }

    // parent_attribute : ":" name, a single lexeme without interior whitespace.
    Parsed parse_parent_attribute() {
        if (!at(pos_, ':')) {
            return {};
        }
        const std::size_t start = pos_;
        ++pos_;
        const std::size_t end = name_end(pos_);
        if (end == pos_) {
            expected(pos_, "a variable name");
            pos_ = start;
            return {};
        }
        auto parent = std::make_unique<AstParentVariable>(s_.substr(pos_, end - pos_));
        pos_        = end;
        return leaf(std::move(parent));
    }

    // cal_function : ( "cal::date_to_julian" | "cal::julian_to_date" ) "(" ( attribute | integer ) ")"
    Parsed parse_cal_function() {
        static constexpr std::string_view to_julian = "cal::date_to_julian";
        static constexpr std::string_view to_date   = "cal::julian_to_date";
        AstFunction::FuncType type                  = AstFunction::DATE_TO_JULIAN;
        std::size_t length                          = 0;
        if (literal_at(pos_, to_julian)) {
            length = to_julian.size();
        }
        else if (literal_at(pos_, to_date)) {
            type   = AstFunction::JULIAN_TO_DATE;
            length = to_date.size();
        }
        else {
            return {};
        }
        const std::size_t start = pos_;
        pos_ += length;
        skip_blanks();
        if (at(pos_, '(')) {
            ++pos_;
            skip_blanks();
            Parsed argument = parse_attribute();
            if (!argument) {
                argument = parse_integer();
            }
            if (argument) {
                skip_blanks();
                if (at(pos_, ')')) {
                    ++pos_;
                    auto function = std::make_unique<AstFunction>(type, argument.ast.release());
                    return Parsed{std::move(function), std::move(argument.deferred_error)};
                }
                expected(pos_, "')'");
            }
            else {
                expected(pos_, "an attribute or an integer");
            }
        }
        else {
            expected(pos_, "'('");
        }
        pos_ = start;
        return {};
    }

    //
    // Operators and states, matched at the current position (after blanks), consumed on success
    //

    // not : "not" followed by a blank or by "(" | "!" | "~"
    //
    // Leading blanks are skipped; nothing is consumed when there is no negation.
    std::unique_ptr<AstNot> match_not() {
        const std::size_t start = pos_;
        skip_blanks();
        const char* name = nullptr;
        if (at(pos_, '!')) {
            name = "! ";
            ++pos_;
        }
        else if (at(pos_, '~')) {
            name = "~ ";
            ++pos_;
        }
        else if (literal_at(pos_, "not") && pos_ + 3 < n_ && (is_blank(s_[pos_ + 3]) || s_[pos_ + 3] == '(')) {
            name = "not ";
            pos_ += 3;
        }
        else {
            pos_ = start;
            return nullptr;
        }
        auto negation = std::make_unique<AstNot>();
        negation->set_root_name(name);
        return negation;
    }

    // and : "and" | "AND" | "&&"
    std::unique_ptr<AstRoot> match_and() {
        if (literal_at(pos_, "&&")) {
            pos_ += 2;
            return std::make_unique<AstAnd>();
        }
        if (word_operator_at(pos_, "and") || word_operator_at(pos_, "AND")) {
            pos_ += 3;
            return std::make_unique<AstAnd>();
        }
        return nullptr;
    }

    // or : "or" | "OR" | "||"
    std::unique_ptr<AstRoot> match_or() {
        if (literal_at(pos_, "||") || word_operator_at(pos_, "or") || word_operator_at(pos_, "OR")) {
            pos_ += 2;
            return std::make_unique<AstOr>();
        }
        return nullptr;
    }

    // eq_op : "==" | "eq" | "!=" | "ne"
    std::unique_ptr<AstRoot> match_equality_op() {
        if (literal_at(pos_, "==")) {
            pos_ += 2;
            return std::make_unique<AstEqual>();
        }
        if (literal_at(pos_, "!=")) {
            pos_ += 2;
            return std::make_unique<AstNotEqual>();
        }
        if (word_operator_at(pos_, "eq")) {
            pos_ += 2;
            return std::make_unique<AstEqual>();
        }
        if (word_operator_at(pos_, "ne")) {
            pos_ += 2;
            return std::make_unique<AstNotEqual>();
        }
        return nullptr;
    }

    // cmp_op : eq_op | "<" | "lt" | "<=" | "le" | ">" | "gt" | ">=" | "ge"
    std::unique_ptr<AstRoot> match_comparison_op() {
        if (std::unique_ptr<AstRoot> op = match_equality_op()) {
            return op;
        }
        if (literal_at(pos_, ">=") || word_operator_at(pos_, "ge")) {
            pos_ += 2;
            return std::make_unique<AstGreaterEqual>();
        }
        if (literal_at(pos_, "<=") || word_operator_at(pos_, "le")) {
            pos_ += 2;
            return std::make_unique<AstLessEqual>();
        }
        if (word_operator_at(pos_, "gt")) {
            pos_ += 2;
            return std::make_unique<AstGreaterThan>();
        }
        if (word_operator_at(pos_, "lt")) {
            pos_ += 2;
            return std::make_unique<AstLessThan>();
        }
        if (at(pos_, '>')) {
            ++pos_;
            return std::make_unique<AstGreaterThan>();
        }
        if (at(pos_, '<')) {
            ++pos_;
            return std::make_unique<AstLessThan>();
        }
        expected(pos_, "a comparison operator");
        return nullptr;
    }

    // Longest match: after an operand, with or without whitespace, a "/" directly followed by a name that is not all
    // digits starts an absolute path (for example "/suite/task:attr"), not a division, so two operands follow each
    // other without an operator. A name of digits only ("/2") stays a division, as in V1.
    bool absolute_path_follows(std::size_t p) const {
        if (!at(p, '/') || p + 1 >= n_ || !is_name_start(s_[p + 1])) {
            return false;
        }
        for (std::size_t q = p + 1; q < n_ && is_name_char(s_[q]); ++q) {
            if (!is_digit(s_[q])) {
                return true;
            }
        }
        return false;
    }

    // arith_op : "+" | "-" | "*" | "/" | "%"
    std::unique_ptr<AstRoot> match_arith_op() {
        if (pos_ >= n_ || !is_arith_op(s_[pos_])) {
            return nullptr;
        }
        const char op = s_[pos_++];
        switch (op) {
            case '+':
                return std::make_unique<AstPlus>();
            case '-':
                return std::make_unique<AstMinus>();
            case '*':
                return std::make_unique<AstMultiply>();
            case '/':
                return std::make_unique<AstDivide>();
            default:
                return std::make_unique<AstModulo>();
        }
    }

    // node_state : "complete" | "aborted" | "queued" | "submitted" | "active" | "unknown"
    std::unique_ptr<Ast> match_node_state() {
        static const std::pair<std::string_view, DState::State> states[] = {{"complete", DState::COMPLETE},
                                                                            {"aborted", DState::ABORTED},
                                                                            {"queued", DState::QUEUED},
                                                                            {"active", DState::ACTIVE},
                                                                            {"submitted", DState::SUBMITTED},
                                                                            {"unknown", DState::UNKNOWN}};
        for (const auto& [name, state] : states) {
            if (word_at(pos_, name)) {
                pos_ += name.size();
                return std::make_unique<AstNodeState>(state);
            }
        }
        return nullptr;
    }

    // event_state : "set" | "clear"
    std::unique_ptr<Ast> match_event_state() {
        if (word_operator_at(pos_, "set")) {
            pos_ += 3;
            return std::make_unique<AstEventState>(true);
        }
        if (word_operator_at(pos_, "clear")) {
            pos_ += 5;
            return std::make_unique<AstEventState>(false);
        }
        expected(pos_, "an event state (set or clear)");
        return nullptr;
    }

    //
    // Lexical helpers: extents of lexemes, without any classification of words
    //

    void skip_blanks() {
        while (pos_ < n_ && is_blank(s_[pos_])) {
            ++pos_;
        }
    }

    bool at(std::size_t p, char c) const { return p < n_ && s_[p] == c; }

    bool literal_at(std::size_t p, std::string_view text) const {
        return p <= n_ && s_.compare(p, text.size(), text) == 0;
    }

    // A complete word: the text, not followed by a name character.
    bool word_at(std::size_t p, std::string_view word) const {
        return literal_at(p, word) && !(p + word.size() < n_ && is_name_char(s_[p + word.size()]));
    }

    // A word-form operator or event state. By longest match, a word immediately followed by ":"
    // and a name is the node path of an attribute (eq:X, set:x), not an operator.
    bool word_operator_at(std::size_t p, std::string_view word) const {
        if (!word_at(p, word)) {
            return false;
        }
        const std::size_t end = p + word.size();
        return !(at(end, ':') && end + 1 < n_ && is_name_start(s_[end + 1]));
    }

    // name : (letter | digit | "_") { letter | digit | "_" | "." }; returns p when there is no name.
    std::size_t name_end(std::size_t p) const {
        if (p >= n_ || !is_name_start(s_[p])) {
            return p;
        }
        ++p;
        while (p < n_ && is_name_char(s_[p])) {
            ++p;
        }
        return p;
    }

    // node_path : absolute_path | dotdot_path | dot_path; returns p when there is no node path.
    std::size_t node_path_end(std::size_t p) const {
        std::size_t end = absolute_path_end(p);
        if (end == p) {
            end = dotdot_path_end(p);
        }
        if (end == p) {
            end = dot_path_end(p);
        }
        return end;
    }

    // absolute_path : [ "/" ] name { "/"+ name }
    std::size_t absolute_path_end(std::size_t p) const {
        const std::size_t first = at(p, '/') ? p + 1 : p;
        std::size_t end         = name_end(first);
        if (end == first) {
            return p;
        }
        for (;;) {
            std::size_t next = end;
            while (at(next, '/')) {
                ++next;
            }
            const std::size_t name = name_end(next);
            if (next == end || name == next) {
                return end;
            }
            end = name;
        }
    }

    // dotdot_path : ".." { "/"+ ".." } { "/"+ name }
    std::size_t dotdot_path_end(std::size_t p) const {
        if (!literal_at(p, "..")) {
            return p;
        }
        std::size_t end = p + 2;
        for (;;) {
            std::size_t next = end;
            while (at(next, '/')) {
                ++next;
            }
            if (next == end || !literal_at(next, "..")) {
                break;
            }
            end = next + 2;
        }
        for (;;) {
            std::size_t next = end;
            while (at(next, '/')) {
                ++next;
            }
            const std::size_t name = name_end(next);
            if (next == end || name == next) {
                break;
            }
            end = name;
        }
        // A bare ".." is the parent node.
        return end;
    }

    // dot_path : "." "/"+ name { "/"+ name }; repeated separators are accepted, as in the other path forms.
    std::size_t dot_path_end(std::size_t p) const {
        if (!at(p, '.') || !at(p + 1, '/')) {
            return p;
        }
        std::size_t start = p + 1;
        while (at(start, '/')) {
            ++start;
        }
        std::size_t end = name_end(start);
        if (end == start) {
            return p;
        }
        for (;;) {
            std::size_t next = end;
            while (at(next, '/')) {
                ++next;
            }
            const std::size_t name = name_end(next);
            if (next == end || name == next) {
                break;
            }
            end = name;
        }
        return end;
    }

    //
    // Error reporting
    //

    // Records what was expected at a position; only the furthest position is kept.
    void expected(std::size_t p, const char* what) {
        if (p < error_pos_) {
            return;
        }
        if (p > error_pos_) {
            error_pos_ = p;
            expected_.clear();
        }
        for (const char* known : expected_) {
            if (std::string_view(known) == what) {
                return;
            }
        }
        expected_.push_back(what);
    }

    std::string syntax_error() const {
        std::string message = "Parsing failed at column " + std::to_string(error_pos_ + 1) + ": expected ";
        if (expected_.empty()) {
            message += "an expression";
        }
        for (std::size_t i = 0; i < expected_.size(); ++i) {
            if (i > 0) {
                message += (i + 1 == expected_.size()) ? " or " : ", ";
            }
            message += expected_[i];
        }
        if (error_pos_ >= n_) {
            message += ", found the end of the expression";
        }
        else {
            message += ", found '" + s_.substr(error_pos_, 20) + (n_ - error_pos_ > 20 ? "...'" : "'");
        }
        message += " in '" + s_ + "'";
        return message;
    }

    const std::string& s_;
    const std::size_t n_;
    std::size_t pos_       = 0;
    std::size_t error_pos_ = 0;
    std::vector<const char*> expected_;
    std::vector<bool> failed_calc_groups_; ///< Indexed by position; allocated on the first failed group.
};

} // namespace

ExprParser::ExprParser(const std::string& expression)
    : expr_(expression) {
}

bool ExprParser::doParse(std::string& errorMsg) {
    if (expr_.empty()) {
        errorMsg = "Expression is empty";
        return false;
    }

    // Consult the process-wide deduplication cache first.
    ast_ = ExprDuplicate::find(expr_);
    if (ast_) {
        return true;
    }

    Parser parser(expr_);
    ast_ = parser.parse(errorMsg);
    if (ast_) {
        ExprDuplicate::add(expr_, ast_.get());
        return true;
    }
    return false;
}

} // namespace ecf::expression::v2
