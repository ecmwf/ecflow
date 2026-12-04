// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <cstdint>

#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/attribute/LateAttr.hpp"
#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Base64.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/MiscAttrs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/Visibility.hpp"
#include "ecflow/node/formatter/Format.hpp"

namespace ecf {

/* ************************************************************************** */
/* *** FormatContext ******************************************************** */
/* ************************************************************************** */

struct Style
{
    Style(PrintStyle::Type_t s)
        : selected_(s) {}

    PrintStyle::Type_t selected() const { return selected_; }

    template <PrintStyle::Type_t... Args>
    bool is_one_of() const {
        return ((Args == selected_) || ...);
    }
    template <PrintStyle::Type_t... Args>
    bool is_not_one_of() const {
        return !is_one_of<Args...>();
    }

private:
    PrintStyle::Type_t selected_;
};

struct Format
{
    bool indenting        = true;
    int indentation_width = 2;
    int indentation_level = 0;

    bool is_indenting() const { return indenting; }
    void increase_indentation() { indentation_level++; }
    void decrease_indentation() { indentation_level = std::max(0, indentation_level - 1); }

    ///
    /// @brief Determines the number of spaces that make up the current indentation.
    ///
    /// The product is clamped to zero before the conversion to the unsigned result type, so that a
    /// negative indentation level can never be reinterpreted as a very large positive width.
    ///
    /// @return The number of spaces to emit as leading whitespace.
    ///
    uint32_t indentation_spaces() const {
        return static_cast<uint32_t>(std::max(0, indentation_width * indentation_level));
    }
};

struct FormatContext
{
    Style style;
    Format format;

    ///
    /// @brief The nodes to write, when only some are: a node the visibility rejects is skipped with its subtree.
    ///
    /// The node written first (e.g. the node of a request) is written whatever the visibility; only the nodes below
    /// it, and the suites of definitions, are checked. Every node is written when there is no visibility.
    ///
    const Visibility* visibility = nullptr;

    ///
    /// @brief Returns whether a node met below a node written is to be written.
    ///
    /// @param[in] node The node, whose parent (or whose definitions, for a suite) is written
    /// @return True when there is no visibility, or the visibility does not stop at the node.
    ///
    [[nodiscard]] bool writes(const Node& node) const { return visibility == nullptr || !visibility->stops_at(node); }

    static FormatContext make_for(PrintStyle::Type_t style) {
        switch (style) {
            case PrintStyle::DEFS:
                return FormatContext{Style{PrintStyle::DEFS}, Format{true, 2, 0}};
            case PrintStyle::STATE:
                return FormatContext{Style{PrintStyle::STATE}, Format{false, 0, 0}};
            case PrintStyle::NET:
                return FormatContext{Style{PrintStyle::NET}, Format{false, 0, 0}};
            case PrintStyle::MIGRATE:
                return FormatContext{Style{PrintStyle::MIGRATE}, Format{false, 0, 0}};
            default:
                return FormatContext{Style{PrintStyle::NOTHING}, Format{true, 2, 0}};
        }
    }
};

struct Indent
{
    Indent(FormatContext& ctx)
        : ctx_(ctx) {
        ctx_.format.increase_indentation();
    }
    ~Indent() { ctx_.format.decrease_indentation(); }

    template <typename Stream>
    void write(Stream& output) const {
        output << (ctx_.format.is_indenting() ? std::string(ctx_.format.indentation_spaces(), ' ') : std::string{});
    }

    template <typename Stream>
    friend Stream& operator<<(Stream& output, const Indent& indent) {
        indent.write(output);
        return output;
    }

private:
    FormatContext& ctx_;
};

/* ************************************************************************** */
/* *** Writers ************************************************************** */
/* ************************************************************************** */

namespace implementation {

template <typename T, typename Stream>
struct Writer
{
};

/* ************************************************************************** */
/* *** Writers : Expression/AST ********************************************* */
/* ************************************************************************** */

namespace detail {

template <typename Stream, typename T>
bool write_ast_derived_type(Stream& output, const Ast* root, FormatContext& ctx) {
    if (auto x = dynamic_cast<const T*>(root); x) {
        Writer<T, Stream>::write(output, *x, ctx);
        return true;
    }
    return false;
}

template <typename Stream, typename... T>
void write_ast_derived_types(Stream& output, const Ast* root, FormatContext& ctx) {
    (write_ast_derived_type<Stream, T>(output, root, ctx) || ...);
}

template <typename Stream>
void write_ast_type(Stream& output, const Ast* root, FormatContext& ctx) {
    write_ast_derived_types<Stream,
                            AstTop,
                            AstNot,
                            AstPlus,
                            AstMinus,
                            AstDivide,
                            AstMultiply,
                            AstModulo,
                            AstAnd,
                            AstOr,
                            AstEqual,
                            AstNotEqual,
                            AstLessEqual,
                            AstGreaterEqual,
                            AstGreaterThan,
                            AstLessThan,
                            AstFunction,
                            AstInteger,
                            AstInstant,
                            AstNodeState,
                            AstEventState,
                            AstNode,
                            AstFlag,
                            AstVariable,
                            AstParentVariable>(output, root, ctx);
}

} // namespace detail

template <typename Stream>
struct Writer<Ast, Stream>
{
    static void write(Stream& output, const Ast& item, FormatContext& ctx) {
        detail::write_ast_type(output, &item, ctx);
    }
};

template <typename Stream>
struct Writer<AstTop, Stream>
{
    static void write(Stream& output, const AstTop& item, FormatContext& ctx) {
        // taken from AstTop::print(std::string& os) const

        Indent l1(ctx);
        output << l1;
        output << "# Trigger Evaluation Tree\n";

        if (const auto* root = item.left(); root) {
            detail::write_ast_type<Stream>(output, root, ctx);
        }
    }
};

template <typename Stream>
struct Writer<AstRoot, Stream>
{
    static void write(Stream& output, const AstRoot& item, FormatContext& ctx) {
        // taken from AstRoot::print(std::string& os) const

        if (const auto* left = item.left(); left) {
            detail::write_ast_type(output, left, ctx);
        }

        if (const auto* right = item.right(); right) { // right_ is empty for Not
            detail::write_ast_type(output, right, ctx);
        }
    }
};

template <typename Stream>
struct Writer<AstNot, Stream>
{
    static void write(Stream& output, const AstNot& item, FormatContext& ctx) {
        // taken from AstNot::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstNot& item) {
        output << "# NOT (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* right = item.right(); right) {
            output << " # ERROR has right_";
        }
    }
};

template <typename Stream>
struct Writer<AstPlus, Stream>
{
    static void write(Stream& output, const AstPlus& item, FormatContext& ctx) {
        // taken from AstPlus::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstPlus& item) {
        output << "# PLUS value(";
        output << item.value();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstMinus, Stream>
{
    static void write(Stream& output, const AstMinus& item, FormatContext& ctx) {
        // taken from AstMinus::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstMinus& item) {
        output << "# MINUS value(";
        output << item.value();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstDivide, Stream>
{
    static void write(Stream& output, const AstDivide& item, FormatContext& ctx) {
        // taken from AstDivide::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstDivide& item) {
        output << "# DIVIDE value(";
        output << item.value();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstMultiply, Stream>
{
    static void write(Stream& output, const AstMultiply& item, FormatContext& ctx) {
        // taken from AstMultiply::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstMultiply& item) {
        output << "# MULTIPLY value(";
        output << item.value();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstModulo, Stream>
{
    static void write(Stream& output, const AstModulo& item, FormatContext& ctx) {
        // taken from AstModulo::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstModulo& item) {
        output << "# Modulo value(";
        output << item.value();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstAnd, Stream>
{
    static void write(Stream& output, const AstAnd& item, FormatContext& ctx) {
        // taken from AstAnd::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstAnd& item) {
        output << "# AND (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstOr, Stream>
{
    static void write(Stream& output, const AstOr& item, FormatContext& ctx) {
        // taken from AstOr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstOr& item) {
        output << "# OR (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left_ = item.left(); !left_) {
            output << " # ERROR has no left_";
        }
        if (const auto* right_ = item.right(); !right_) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstEqual, Stream>
{
    static void write(Stream& output, const AstEqual& item, FormatContext& ctx) {
        // taken from AstEqual::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstEqual& item) {
        output << "# EQUAL (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstNotEqual, Stream>
{
    static void write(Stream& output, const AstNotEqual& item, FormatContext& ctx) {
        // taken from AstNotEqual::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstNotEqual& item) {
        output << "# NOT_EQUAL (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstLessEqual, Stream>
{
    static void write(Stream& output, const AstLessEqual& item, FormatContext& ctx) {
        // taken from AstLessEqual::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstLessEqual& item) {
        output << "# LESS_EQUAL (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left_ = item.left(); !left_) {
            output << " # ERROR has no left_";
        }

        if (const auto* right_ = item.right(); !right_) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstGreaterEqual, Stream>
{
    static void write(Stream& output, const AstGreaterEqual& item, FormatContext& ctx) {
        // taken from AstGreaterEqual::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstGreaterEqual& item) {
        output << "# GREATER_EQUAL (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstGreaterThan, Stream>
{
    static void write(Stream& output, const AstGreaterThan& item, FormatContext& ctx) {
        // taken from AstGreaterThan::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstGreaterThan& item) {
        output << "# GREATER_THAN (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstLessThan, Stream>
{
    static void write(Stream& output, const AstLessThan& item, FormatContext& ctx) {
        // taken from AstLessThan::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";

        Writer<AstRoot, Stream>::write(output, item, ctx);
    }

    static void writeln(Stream& output, const AstLessThan& item) {
        output << "# LESS_THAN (";
        output << item.evaluate_str();
        output << ")";
        if (const auto* left = item.left(); !left) {
            output << " # ERROR has no left_";
        }
        if (const auto* right = item.right(); !right) {
            output << " # ERROR has no right_";
        }
    }
};

template <typename Stream>
struct Writer<AstFunction, Stream>
{
    static void write(Stream& output, const AstFunction& item, FormatContext& ctx) {
        // taken from AstFunction::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstFunction& item) {
        switch (item.ft()) {
            case AstFunction::DATE_TO_JULIAN:
                output << "# DATE_TO_JULIAN ";
                output << item.value();
                break;
            case AstFunction::JULIAN_TO_DATE:
                output << "# JULIAN_TO_DATE ";
                output << item.value();
                break;
            default:
                assert(false);
        }
    }
};

template <typename Stream>
struct Writer<AstInteger, Stream>
{
    static void write(Stream& output, const AstInteger& item, FormatContext& ctx) {
        // taken from AstInteger::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstInteger& item) {
        output << "# INTEGER ";
        output << item.value();
    }
};

template <typename Stream>
struct Writer<AstInstant, Stream>
{
    static void write(Stream& output, const AstInstant& item, FormatContext& ctx) {
        // taken from AstInstant::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstInstant& item) {
        output << "# Instant ";
        output << item.value();
    }
};

template <typename Stream>
struct Writer<AstNodeState, Stream>
{
    static void write(Stream& output, const AstNodeState& item, FormatContext& ctx) {
        // taken from AstNodeState::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstNodeState& item) {
        output << "# NODE_STATE ";
        output << DState::toString(item.state());
        output << "(";
        output << item.value();
        output << ")";
    }
};

template <typename Stream>
struct Writer<AstEventState, Stream>
{
    static void write(Stream& output, const AstEventState& item, FormatContext& ctx) {
        // taken from AstEventState::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstEventState& item) {
        output << "# EVENT_STATE ";
        output << item.value();
    }
};

template <typename Stream>
struct Writer<AstNode, Stream>
{
    static void write(Stream& output, const AstNode& item, FormatContext& ctx) {
        // taken from AstNode::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstNode& item) {
        if (const Node* refNode = item.referencedNode(); refNode) {
            output << "# NODE ";
            output << item.nodePath();
            output << " ";
            output << DState::toString(refNode->dstate());
            output << "(";
            output << static_cast<int>(refNode->dstate());
            output << ")";
        }
        else {
            output << "# NODE node(?not-found?) ";
            output << item.nodePath();
            output << " ";
            output << DState::toString(DState::UNKNOWN);
            output << "(";
            output << static_cast<int>(DState::UNKNOWN);
            output << ") # check suite filter";
        }
    }
};

template <typename Stream>
struct Writer<AstFlag, Stream>
{
    static void write(Stream& output, const AstFlag& item, FormatContext& ctx) {
        // taken from AstFlag::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstFlag& item) {
        if (const Node* refNode = item.referencedNode(); refNode) {
            output << "# FLAG_NODE ";
            output << item.nodePath();
            output << " ";
            output << ecf::Flag::enum_to_string(item.flag());
            output << "(";
            output << static_cast<int>(refNode->get_flag().is_set(item.flag()));
            output << ")";
        }
        else {
            output << "# FLAG_NODE node(?not-found?) ";
            output << item.nodePath();
            output << " ";
            output << ecf::Flag::enum_to_string(item.flag());
            output << "(0) # check suite filter";
        }
    }
};

template <typename Stream>
struct Writer<AstVariable, Stream>
{
    static void write(Stream& output, const AstVariable& item, FormatContext& ctx) {
        // taken from AstVariable::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstVariable& item) {
        output << "# ";
        output << item.nodePath();
        output << ecf::string_constants::colon;
        output << item.name();

        std::string error;
        if (const auto* refNode = item.referencedNode(error); refNode) {
            output << " node(";
            output << refNode->name();
            output << ") ";
            std::ostringstream ss;
            refNode->findExprVariableAndPrint(item.name(), ss);
            output << ss.str();
        }
        else {
            output << " node(?not-found?) ";
            output << item.nodePath();
            output << " value(0) # check suite filter";
        }
    }
};

template <typename Stream>
struct Writer<AstParentVariable, Stream>
{
    static void write(Stream& output, const AstParentVariable& item, FormatContext& ctx) {
        // taken from AstParentVariable::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AstParentVariable& item) {
        output << "# ";
        output << ecf::string_constants::colon;
        output << item.name();

        if (const auto* ref_node = item.find_node_which_references_variable(); ref_node) {
            output << " node(";
            output << ref_node->name();
            output << ") ";
            std::ostringstream ss;
            ref_node->findExprVariableAndPrint(item.name(), ss);
            output << ss.str();
            return;
        }
        output << " node(?not-found?) value(0)";
        output << " # check suite filter";
    }
};

template <typename Stream>
struct Writer<PartExpression, Stream>
{
    static void write(Stream& output,
                      const PartExpression& item,
                      FormatContext& ctx,
                      const std::string& expression_type,
                      bool is_free) {
        // taken from PartExpression::print(std::string& os, const std::string& exprType, bool isFree) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx, expression_type, is_free);

        output << "\n";
    }

    static void writeln(Stream& output,
                        const PartExpression& item,
                        FormatContext& ctx,
                        const std::string& expression_type,
                        bool is_free) {
        output << expression_type;
        switch (item.expr_type()) {
            case PartExpression::FIRST:
                output << " ";
                break;
            case PartExpression::AND:
                output << " -a ";
                break;
            case PartExpression::OR:
                output << " -o ";
                break;
            default:
                assert(false);
                break;
        }
        output << item.expression();

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (item.expr_type() == PartExpression::FIRST) {
                if (is_free) {
                    output << " # free";
                }
            }
        }
    }
};

template <typename Stream>
struct Writer<Expression, Stream>
{
    static void write(Stream& output, const Expression& item, FormatContext& ctx, const std::string& expression_type) {
        // taken from Expression::print(std::string& os, const std::string& exprType) const

        for (const auto& part : item.expr()) {
            Writer<PartExpression, Stream>::write(output, part, ctx, expression_type, item.isFree());
        }
    }
};

/* ************************************************************************** */
/* *** Writer : Attributes ************************************************** */
/* ************************************************************************** */

template <typename Stream>
struct Writer<AutoArchiveAttr, Stream>
{
    static void write(Stream& output, const AutoArchiveAttr& item, FormatContext& ctx) {
        // taken from AutoArchiveAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AutoArchiveAttr& item) { item.write(output.buf); }
};

template <typename Stream>
struct Writer<Permissions, Stream>
{
    static void write(Stream& output, const Permissions& item, FormatContext& ctx) {
        Indent l1(ctx);
        output << l1;
        output << "permissions ";
        output << item.to_json();
        output << "\n";
    }
};

template <typename Stream>
struct Writer<AutoCancelAttr, Stream>
{
    static void write(Stream& output, const AutoCancelAttr& item, FormatContext& ctx) {
        // taken from AutoCancelAttr::print(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AutoCancelAttr& item) { item.write(output.buf); }
};

template <typename Stream>
struct Writer<AutoRestoreAttr, Stream>
{
    static void write(Stream& output, const AutoRestoreAttr& item, FormatContext& ctx) {
        // taken from AutoRestoreAttr::print(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const AutoRestoreAttr& item) { item.write(output.buf); }
};

template <typename Stream>
struct Writer<AvisoAttr, Stream>
{
    static void write(Stream& output, const AvisoAttr& item, FormatContext& ctx) {
        // taken from AvisoAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        ecf::format_as_defs(item, output);

        // The notification that released the node is state: it is written in checkpoints, not in definitions
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && !item.event().empty()) {
            output << " --event ";
            output << item.event().to_option();
        }
        // Whether the attribute is free since it released the node is state too
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && item.isSetFree()) {
            output << " --free";
        }

        output << "\n";
    }

    static void writeln(Stream& output, const AvisoAttr& item) { ecf::format_as_defs(item, output); }
};

template <typename Stream>
struct Writer<ClockAttr, Stream>
{
    static void write(Stream& output, const ClockAttr& item, FormatContext& ctx) {
        // taken from ClockAttr::print(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const ClockAttr& item) { item.write(output.buf); }
};

template <typename Stream>
struct Writer<CronAttr, Stream>
{
    static void write(Stream& output, const CronAttr& item, FormatContext& ctx) {
        // taken from CronAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const CronAttr& item, FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            item.time_series().write_state(output.buf, item.isSetFree());
        }
    }
};

template <typename Stream>
struct Writer<DateAttr, Stream>
{
    static void write(Stream& output, const DateAttr& item, FormatContext& ctx) {
        // taken from DayAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const DateAttr& item, FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (item.isSetFree()) {
                output << " # free";
            }
        }
    }
};

template <typename Stream>
struct Writer<DayAttr, Stream>
{
    static void write(Stream& output, const DayAttr& item, FormatContext& ctx) {
        // taken from DayAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const DayAttr& item, FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            bool added_hash = false;
            if (item.isSetFree()) {
                output << " # free";
                added_hash = true;
            }
            if (item.expired()) {
                if (added_hash) {
                    output << " expired";
                }
                else {
                    output << " # expired";
                }
                added_hash = true;
            }

            if (!added_hash) {
                output << " #";
            }
            output << " date:";
            output << item.as_simple_string();
        }
    }
};

template <typename Stream>
struct Writer<DState::State, Stream>
{
    static void write(Stream& output, const DState::State& item, FormatContext& ctx) {

        if (item != DState::default_state()) {
            Indent l1(ctx);

            output << l1;

            writeln(output, item);

            output << "\n";
        }
    }

    static void writeln(Stream& output, const DState::State& item) {
        output << "defstatus ";
        output << DState::toString(item);
    }
};

template <typename Stream>
struct Writer<Event, Stream>
{
    static void write(Stream& output, const Event& item, FormatContext& ctx) {
        // taken from Event::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const Event& item, FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (item.initial_value() != item.value()) { // initial value and value differ
                output << " # ";
                if (item.value()) {
                    output << Event::SET();
                }
                else {
                    output << Event::CLEAR();
                }
            }
        }
    }
};

///
/// @brief Writes the Persona of a node as its definition line, `persona <user>`, in every print style.
///
/// @tparam Stream The output stream, holding the text written in its member buf.
///
template <typename Stream>
struct Writer<PersonaAttr, Stream>
{
    static void write(Stream& output, const PersonaAttr& item, FormatContext& ctx) {
        Indent l1(ctx);
        output << l1;
        item.write(output.buf);
        output << "\n";
    }
};

template <typename Stream>
struct Writer<GenericAttr, Stream>
{
    static void write(Stream& output, const GenericAttr& item, FormatContext& ctx) {
        // taken from GenericAttr::print(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const GenericAttr& item) { item.write(output.buf); }
};

template <typename Stream>
struct Writer<InLimit, Stream>
{
    static void write(Stream& output, const InLimit& item, FormatContext& ctx) {
        // taken from InLimit::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const InLimit& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {

            // write state; See InlimitParser::doParse for read state part
            if (item.incremented()) {
                output << " # incremented:1";
            }

            if (ctx.style.is_one_of<PrintStyle::STATE>()) {
                Limit* the_limit = item.limit();
                if (the_limit) {
                    output << " # referenced limit(value) ";
                    output << ecf::convert_to<std::string>(the_limit->theLimit());
                    output << "(";
                    output << ecf::convert_to<std::string>(the_limit->value());
                    output << ")";
                }
            }
        }
    }
};

template <typename Stream>
struct Writer<Label, Stream>
{
    static void write(Stream& output, const Label& item, FormatContext& ctx) {
        // taken from Meter::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const Label& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (!item.new_value().empty()) {
                if (item.new_value().find("\n") == std::string::npos) {
                    output << " # \"";
                    output << item.new_value();
                    output << "\"";
                }
                else {
                    std::string value = item.new_value();
                    ecf::algorithm::replace_all(value, "\n", "\\n");
                    output << " # \"";
                    output << value;
                    output << "\"";
                }
            }
        }
    }
};

template <typename Stream>
struct Writer<LateAttr, Stream>
{
    static void write(Stream& output, const LateAttr& item, FormatContext& ctx) {
        // taken from LateAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const LateAttr& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (item.isLate()) {
                output << " # late";
            }
        }
    }
};

template <typename Stream>
struct Writer<Limit, Stream>
{
    static void write(Stream& output, const Limit& item, FormatContext& ctx) {
        // taken from Limit::print(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const Limit& item, const FormatContext& ctx) {
        item.write(output.buf);

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (item.value() != 0) {
                output << " # ";
                output << ecf::convert_to<std::string>(item.value());
                for (const auto& path : item.paths()) {
                    output << " ";
                    output << path;
                }
            }
        }
    }
};

template <typename Stream>
struct Writer<Meter, Stream>
{
    static void write(Stream& output, const Meter& item, FormatContext& ctx) {
        // taken from Meter::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const Meter& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (item.value() != item.min()) {
                output << " # ";
                output << ecf::convert_to<std::string>(item.value());
            }
        }
    }
};

template <typename Stream>
struct Writer<MirrorAttr, Stream>
{
    static void write(Stream& output, const MirrorAttr& item, FormatContext& ctx) {
        // taken from MirrorAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const MirrorAttr& item) { ecf::format_as_defs(item, output); }
};

template <typename Stream>
struct Writer<QueueAttr, Stream>
{
    static void write(Stream& output, const QueueAttr& item, FormatContext& ctx) {
        // taken from QueueAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const QueueAttr& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.index());
            for (auto i : item.state_vec()) {
                output << " ";
                output << NState::toString(i);
            }
        }
    }
};

template <typename Stream>
struct Writer<RepeatInteger, Stream>
{
    static void write(Stream& output, const RepeatInteger& item, FormatContext& ctx) {
        // taken from RepeatInteger::write(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatInteger& item, const FormatContext& ctx) {
        output << "repeat integer ";
        output << item.name();
        output << " ";
        output << ecf::convert_to<std::string>(item.start());
        output << " ";
        output << ecf::convert_to<std::string>(item.end());
        if (auto dt = item.delta(); dt != 1) {
            output << " ";
            output << ecf::convert_to<std::string>(dt);
        }

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && (item.value() != item.start())) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.value());
        }
    }
};

template <typename Stream>
struct Writer<RepeatDate, Stream>
{
    static void write(Stream& output, const RepeatDate& item, FormatContext& ctx) {
        // taken from RepeatDate::write(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatDate& item, const FormatContext& ctx) {
        output << "repeat date ";
        output << item.name();
        output << " ";
        output << ecf::convert_to<std::string>(item.start());
        output << " ";
        output << ecf::convert_to<std::string>(item.end());
        output << " ";
        output << ecf::convert_to<std::string>(item.delta());

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && (item.value() != item.start())) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.value());
        }
    }
};

template <typename Stream>
struct Writer<RepeatDateList, Stream>
{
    static void write(Stream& output, const RepeatDateList& item, FormatContext& ctx) {
        // taken from RepeatDateList::write(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatDateList& item, const FormatContext& ctx) {
        output << "repeat datelist ";
        output << item.name();
        for (auto date : item.values()) {
            output << " \"";
            output << ecf::convert_to<std::string>(date);
            output << "\"";
        }
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && (item.index_or_value() != 0)) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.index_or_value());
        }
    }
};

template <typename Stream>
struct Writer<RepeatDateTimeList, Stream>
{
    static void write(Stream& output, const RepeatDateTimeList& item, FormatContext& ctx) {
        Indent l1(ctx);
        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatDateTimeList& item, const FormatContext& ctx) {
        output << "repeat datetimelist ";
        output << item.name();
        for (const auto& instant : item.values()) {
            output << " \"";
            output << ecf::convert_to<std::string>(instant);
            output << "\"";
        }
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && (item.index_or_value() != 0)) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.index_or_value());
        }
    }
};

template <typename Stream>
struct Writer<RepeatDateTime, Stream>
{
    static void write(Stream& output, const RepeatDateTime& item, FormatContext& ctx) {
        // taken from RepeatDateTime::write(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatDateTime& item, FormatContext& ctx) {
        output << "repeat datetime ";
        output << item.name();
        output << " ";
        output << ecf::convert_to<std::string>(item.start_instant());
        output << " ";
        output << ecf::convert_to<std::string>(item.end_instant());
        output << " ";
        output << ecf::convert_to<std::string>(item.step_duration());

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() &&
            (item.value_instant() != item.start_instant())) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.value_instant());
        }
    }
};

template <typename Stream>
struct Writer<RepeatEnumerated, Stream>
{
    /* RepeatEnumerated */
    static void write(Stream& output, const RepeatEnumerated& item, FormatContext& ctx) {
        // taken from RepeatEnumerated::write(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatEnumerated& item, const FormatContext& ctx) {
        output << "repeat enumerated ";
        output << item.name();
        for (const auto& value : item.values()) {
            output << " \"";
            output << value;
            output << "\"";
        }

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && (item.index_or_value() != 0)) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.index_or_value());
        }
    }
};

template <typename Stream>
struct Writer<RepeatString, Stream>
{
    static void write(Stream& output, const RepeatString& item, FormatContext& ctx) {
        // taken from RepeatString::write(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatString& item, const FormatContext& ctx) {
        output << "repeat string ";
        output << item.name();
        for (const std::string& s : item.values()) {
            output << " \"";
            output << s;
            output << "\"";
        }

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>() && (item.value() != item.start())) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.value());
        }
    }
};

template <typename Stream>
struct Writer<RepeatDay, Stream>
{
    static void write(Stream& output, const RepeatDay& item, FormatContext& ctx) {
        // taken from RepeatDay::write(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const RepeatDay& item) {
        output << "repeat day ";
        output << ecf::convert_to<std::string>(item.step());
    }
};

template <typename Stream>
struct Writer<RepeatBase, Stream>
{
    static void write(Stream& output, const RepeatBase& item, FormatContext& ctx) {
        // taken from Repeat::print(std::string& os) const

        if (auto r = dynamic_cast<const RepeatInteger*>(&item)) {
            Writer<RepeatInteger, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatDate*>(&item)) {
            Writer<RepeatDate, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatDateList*>(&item)) {
            Writer<RepeatDateList, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatDateTimeList*>(&item)) {
            Writer<RepeatDateTimeList, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatDateTime*>(&item)) {
            Writer<RepeatDateTime, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatEnumerated*>(&item)) {
            Writer<RepeatEnumerated, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatString*>(&item)) {
            Writer<RepeatString, Stream>::write(output, *r, ctx);
        }
        else if (auto r = dynamic_cast<const RepeatDay*>(&item)) {
            Writer<RepeatDay, Stream>::write(output, *r, ctx);
        }
        else {
            assert(false);
        }
    }
};

template <typename Stream>
struct Writer<Repeat, Stream>
{
    static void write(Stream& output, const Repeat& item, FormatContext& ctx) {
        // taken from Repeat::print(std::string& os) const

        const RepeatBase* base = item.repeatBase();
        if (base) {
            Writer<RepeatBase, Stream>::write(output, *base, ctx);
        }
    }
};

template <typename Stream>
struct Writer<TimeAttr, Stream>
{
    static void write(Stream& output, const TimeAttr& item, FormatContext& ctx) {
        // taken from TimeAttr::print(std::string& os) const

        Indent l1(ctx);
        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const TimeAttr& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            item.time_series().write_state(output.buf, item.isSetFree());
        }
    }
};

template <typename Stream>
struct Writer<TodayAttr, Stream>
{
    static void write(Stream& output, const TodayAttr& item, FormatContext& ctx) {
        // taken from TodayAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const TodayAttr& item, const FormatContext& ctx) {
        item.write(output.buf);
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            item.time_series().write_state(output.buf, item.isSetFree());
        }
    }
};

template <typename Stream>
struct Writer<Variable, Stream>
{
    // The suffix is used to distinguish between:
    //  - a normal variable ( suffix = "" )
    //  - a generated variable ( suffix = "#" )
    //  - a server variable ( suffix = "# server" )

    inline static std::string empty                  = "";
    inline static std::string generated_prefix       = "# ";
    inline static std::string server_variable_suffix = " # server";

    static void write(Stream& output,
                      const Variable& item,
                      FormatContext& ctx,
                      const std::string& prefix = empty,
                      const std::string& suffix = empty) {
        // taken from Variable::print(std::string& os) const
        //   and from Variable::print_generated(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, prefix, suffix);

        output << "\n";
    }

    static void writeln(Stream& output,
                        const Variable& item,
                        const std::string& prefix = empty,
                        const std::string& suffix = empty) {
        output << prefix;
        item.write(output.buf);
        output << suffix;
    }
};

template <typename Stream>
struct Writer<VerifyAttr, Stream>
{
    static void write(Stream& output, const VerifyAttr& item, FormatContext& ctx) {
        // taken from VerifyAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item, ctx);

        output << "\n";
    }

    static void writeln(Stream& output, const VerifyAttr& item, const FormatContext& ctx) {
        output << item.toString();
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            output << " # ";
            output << ecf::convert_to<std::string>(item.actual());
        }
    }
};

template <typename Stream>
struct Writer<ZombieAttr, Stream>
{
    static void write(Stream& output, const ZombieAttr& item, FormatContext& ctx) {
        // taken from ZombieAttr::print(std::string& os) const

        Indent l1(ctx);

        output << l1;

        writeln(output, item);

        output << "\n";
    }

    static void writeln(Stream& output, const ZombieAttr& item) { item.write(output.buf); }
};

/* ************************************************************************** */
/* *** Writer : Nodes ******************************************************* */
/* ************************************************************************** */

template <typename Stream>
struct Writer<Alias, Stream>
{
    static void write(Stream& output, const Alias& item, FormatContext& ctx) {
        // taken from Alias::print(std::string& os) const

        Indent l1(ctx);

        // Write the alias header
        output << l1;

        output << "alias ";
        output << item.name();
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            bool added_comment_char = false;
            item.write_state(output.buf, added_comment_char);
        }

        output << "\n";

        // Write the node information
        Writer<Node, Stream>::write(output, item, ctx);
    }
};

template <typename Stream>
struct Writer<Family, Stream>
{
    static void write(Stream& output, const Family& item, FormatContext& ctx) {
        // taken from Family::print(std::string& os) const

        Indent l1(ctx);

        // Write the family header
        output << l1;

        output << "family ";
        output << item.name();
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            bool added_comment_char = false;
            item.write_state(output.buf, added_comment_char);
        }

        output << "\n";

        // Write the node information
        Writer<Node, Stream>::write(output, item, ctx);

        // Write the children
        Writer<NodeContainer, Stream>::write(output, item, ctx);

        // Write footer
        l1.write(output);
        output << "endfamily\n";
    }
};

template <typename Stream>
struct Writer<Task, Stream>
{
    static void write(Stream& output, const Task& item, FormatContext& ctx) {
        // taken from Task::print(std::string& os) const

        Indent l1(ctx);

        // Write the task header
        output << l1;

        output << "task ";
        output << item.name();
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            bool added_comment_char = false;
            item.write_state(output.buf, added_comment_char);
        }

        output << "\n";

        // Write the node information
        Writer<Node, Stream>::write(output, item, ctx);

        // Although Aliases are not printed, they can part of _checkpoint_ files.
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            Indent l2(ctx);
            bool written = false;
            for (auto alias : item.aliases()) {
                if (ctx.writes(*alias)) {
                    Writer<Alias, Stream>::write(output, *alias, ctx);
                    written = true;
                }
            }
            Indent l3(ctx);
            if (written) {
                l3.write(output);
                output << "endalias";
                output << "\n";
            }
        }
    }
};

template <typename Stream>
struct Writer<const Node*, Stream>
{
    static void write(Stream& output, const Node* item, FormatContext& ctx) {

        // Note: here we must use dynamic_cast to determine the type of the node
        // This is because we are using a templated Writer, and we need to call the correct
        // Writer specialisation based on the actual type of the node.

        if (auto n = dynamic_cast<const Alias*>(item)) {
            Writer<Alias, Stream>::write(output, *n, ctx);
        }
        else if (auto n = dynamic_cast<const Family*>(item)) {
            Writer<Family, Stream>::write(output, *n, ctx);
        }
        else if (auto n = dynamic_cast<const Task*>(item)) {
            Writer<Task, Stream>::write(output, *n, ctx);
        }
        else if (auto n = dynamic_cast<const Suite*>(item)) {
            Writer<Suite, Stream>::write(output, *n, ctx);
        }
        else {
            assert(false && "Unknown Node type");
        }
    }
};

template <typename Stream>
struct Writer<Node*, Stream>
{
    static void write(Stream& output, Node* item, FormatContext& ctx) {
        return Writer<const Node*, Stream>::write(output, item, ctx);
    }
};

template <typename Stream>
struct Writer<std::shared_ptr<Node>, Stream>
{
    static void write(Stream& output, const std::shared_ptr<Node>& item, FormatContext& ctx) {
        return Writer<const Node*, Stream>::write(output, item.get(), ctx);
    }
};

template <typename Stream>
struct Writer<Node, Stream>
{
    static void write(Stream& output, const Node& item, FormatContext& ctx) {
        // taken from Node::print(std::string& os) const

        Writer<DState::State, Stream>::write(output, item.defStatus(), ctx);
        // Notice: if item.defStatus() != DState::default_state(), the above does not generate any output line

        if (const auto* persona = item.get_persona(); persona) {
            Writer<PersonaAttr, Stream>::write(output, *persona, ctx);
        }

        if (auto late = item.get_late(); late) {
            Writer<LateAttr, Stream>::write(output, *late, ctx);
        }

        if (const auto* c_expr = item.get_complete(); c_expr) {
            Writer<Expression, Stream>::write(output, *c_expr, ctx, "complete");
            if (ctx.style.is_one_of<PrintStyle::STATE>()) {
                if (c_expr->isFree()) {
                    Indent l1(ctx);
                    l1.write(output);
                    output << "# (free)\n";
                }
                if (const auto* ast = item.completeAst(); ast) {
                    if (!item.defs()) {
                        // Full defs is required for extern checking, and finding absolute node paths
                        // Hence print will with no defs can give inaccurate information
                        Indent l2(ctx);
                        l2.write(output);
                        output << "# Warning: Full/correct AST evaluation requires the definition\n";
                    }
                    Writer<AstTop, Stream>::write(output, *ast, ctx);
                }
            }
        }
        if (const auto* t_expr_ = item.get_trigger(); t_expr_) {
            Writer<Expression, Stream>::write(output, *t_expr_, ctx, "trigger");
            if (ctx.style.is_one_of<PrintStyle::STATE>()) {
                if (t_expr_->isFree()) {
                    Indent l1(ctx);
                    l1.write(output);
                    output << "# (free)\n";
                }
                if (const auto* ast = item.triggerAst(); ast) {
                    if (!item.defs()) {
                        Indent l1(ctx);
                        l1.write(output);
                        output << "# Warning: Full/correct AST evaluation requires the definition\n";
                    }
                    Writer<AstTop, Stream>::write(output, *ast, ctx);
                }
            }
        }

        Writer<Repeat, Stream>::write(output, item.repeat(), ctx);
        // Notice: if repeat.empty(), the above does not generate any output line

        for (const auto& v : item.variables()) {
            Writer<Variable, Stream>::write(output, v, ctx);
        }

        if (ctx.style.is_one_of<PrintStyle::STATE>()) {
            std::vector<Variable> gvec;
            item.gen_variables(gvec);
            for (const auto& v : gvec) {
                using writer_t = Writer<Variable, Stream>;
                writer_t::write(output, v, ctx, writer_t::generated_prefix);
            }
        }

        for (const auto& l : item.limits()) {
            Writer<Limit, Stream>::write(output, *l, ctx);
        }

        for (const auto& l : item.inlimits()) {
            Writer<InLimit, Stream>::write(output, l, ctx);
        }

        for (const auto& l : item.labels()) {
            Writer<Label, Stream>::write(output, l, ctx);
        }
        for (const auto& m : item.meters()) {
            Writer<Meter, Stream>::write(output, m, ctx);
        }
        for (const auto& e : item.events()) {
            Writer<Event, Stream>::write(output, e, ctx);
        }

        for (const auto& t : item.timeVec()) {
            Writer<TimeAttr, Stream>::write(output, t, ctx);
        }
        for (const auto& t : item.todayVec()) {
            Writer<TodayAttr, Stream>::write(output, t, ctx);
        }
        for (const auto& d : item.dates()) {
            Writer<DateAttr, Stream>::write(output, d, ctx);
        }
        for (const auto& d : item.days()) {
            Writer<DayAttr, Stream>::write(output, d, ctx);
        }
        for (const auto& c : item.crons()) {
            Writer<CronAttr, Stream>::write(output, c, ctx);
        }
        for (const auto& a : item.avisos()) {
            Writer<AvisoAttr, Stream>::write(output, a, ctx);
        }
        for (const auto& m : item.mirrors()) {
            Writer<MirrorAttr, Stream>::write(output, m, ctx);
        }

        if (auto a = item.get_autocancel(); a) {
            Writer<AutoCancelAttr, Stream>::write(output, *a, ctx);
        }
        if (auto a = item.get_autoarchive(); a) {
            Writer<AutoArchiveAttr, Stream>::write(output, *a, ctx);
        }
        if (auto a = item.get_autorestore(); a) {
            Writer<AutoRestoreAttr, Stream>::write(output, *a, ctx);
        }
        if (auto a = item.permissions(); a) {
            Writer<Permissions, Stream>::write(output, *a, ctx);
        }

        if (auto a = item.get_misc_attrs(); a) {
            for (const auto& zombie : a->zombies()) {
                Writer<ZombieAttr, Stream>::write(output, zombie, ctx);
            }
            for (const auto& verify : a->verifys()) {
                Writer<VerifyAttr, Stream>::write(output, verify, ctx);
            }
            for (const auto& queue : a->queues()) {
                Writer<QueueAttr, Stream>::write(output, queue, ctx);
            }
            for (const auto& generic : a->generics()) {
                Writer<GenericAttr, Stream>::write(output, generic, ctx);
            }
        }
    }
};

template <typename Stream>
struct Writer<NodeContainer, Stream>
{
    static void write(Stream& output, const NodeContainer& item, FormatContext& ctx) {
        // taken from NodeContainer::print(std::string& os) const

        for (const auto& node : item.children()) {
            if (!ctx.writes(*node)) {
                continue;
            }

            // Note: here we must use dynamic_cast to determine the type of the node
            // This is because we are using a templated Writer, and we need to call the correct
            // Writer specialisation based on the actual type of the node.

            if (auto family = dynamic_cast<const Family*>(node.get()); family) {
                Writer<Family, Stream>::write(output, *family, ctx);
            }
            else if (auto task = dynamic_cast<const Task*>(node.get()); task) {
                Writer<Task, Stream>::write(output, *task, ctx);
            }
            else if (auto alias = dynamic_cast<const Alias*>(node.get()); alias) {
                Writer<Alias, Stream>::write(output, *alias, ctx);
            }
            else if (auto suite = dynamic_cast<const Suite*>(node.get()); suite) {
                Writer<Suite, Stream>::write(output, *suite, ctx);
            }
            else {
                assert(false); // Should never happen
            }
        }
    }
};

template <typename Stream>
struct Writer<Suite, Stream>
{
    static void write(Stream& output, const Suite& item, FormatContext& ctx) {
        // taken from Suite::print(std::string& os) const

        // Write the suite header
        output << "suite ";
        output << item.name();
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            bool added_comment_char = false;
            item.write_state(output.buf, added_comment_char);
        }

        output << "\n";

        // Write the node information
        Writer<Node, Stream>::write(output, item, ctx);

        // Write Clock attributes
        if (auto attr = item.clockAttr(); attr) {
            Writer<ClockAttr, Stream>::write(output, *attr, ctx);
        }
        if (auto attr = item.clock_end_attr(); attr) {
            Writer<ClockAttr, Stream>::write(output, *attr, ctx);
        }

        // Write Calendar attribute
        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            if (!item.calendar().is_special()) {
                Indent l2(ctx);
                l2.write(output);
                output << "calendar";
                item.calendar().write_state(output.buf);
                output << "\n";
            }
        }

        // Write the children
        Writer<NodeContainer, Stream>::write(output, item, ctx);

        // Write footer
        output << "endsuite";

        output << "\n";
    }
};

/* ************************************************************************** */
/* *** Writer : Defs ******************************************************** */
/* ************************************************************************** */

template <typename Stream>
struct Writer<Defs, Stream>
{
    static void write(Stream& output, const Defs& item, FormatContext& ctx) {
        // taken from Defs::print(std::string& os) const

        output << "#";
        output << ecf::Version::full();
        output << "\n";

        if (ctx.style.is_not_one_of<PrintStyle::DEFS, PrintStyle::NOTHING>()) {
            Writer<Defs, Stream>::write_state(output, item, ctx);
        }

        // Write the server state
        if (ctx.style.is_one_of<PrintStyle::STATE>()) {
            output << "# server state: ";
            output << SState::to_string(item.server_state().get_state());
            output << "\n";
        }

        // Write externs
        if (ctx.style.is_not_one_of<PrintStyle::MIGRATE, PrintStyle::NET>()) {
            // We do NOT persist the externs in these cases (+matches boost serialisation)
            for (const auto& e : item.externs()) {
                output << "extern ";
                output << e;
                output << "\n";
            }
        }

        // Write the children (i.e. suites)
        for (const auto& s : item.suites()) {
            if (ctx.writes(*s)) {
                Writer<Suite, Stream>::write(output, *s, ctx);
            }
        }

        // Write footer
        output << "# enddef";
        output << "\n";
    }

private:
    static void write_state(Stream& output, const Defs& item, FormatContext& ctx) {
        // taken from Defs::write_state(std::string& os) const

        // *IMPORTANT* we *CANT* use ';' character, since is used in the parser, when we have
        //             multiple statement on a single line i.e.
        //                 task a; task b;
        // *IMPORTANT* make sure name are unique, i.e. cannot have state: and server_state:
        // Otherwise read_state() will mess up
        output << "defs_state ";
        output << PrintStyle::to_string(ctx.style.selected());

        // The state of the root, aggregated from the suites the requester can read
        if (const auto state = ctx.visibility ? ctx.visibility->root_state(item, item.suites()) : item.state();
            state != NState::UNKNOWN) {
            output << " state>:";
            output << NState::toString(state);
        } // make <state> is unique
        if (auto flag = item.get_flag(); flag.flag() != 0) {
            output << " flag:";
            flag.write(output.buf);
        }
        if (item.state_change_no() != 0) {
            output << " state_change:";
            output << ecf::convert_to<std::string>(item.state_change_no());
        }
        if (item.modify_change_no() != 0) {
            output << " modify_change:";
            output << ecf::convert_to<std::string>(item.modify_change_no());
        }
        if (item.server_state().get_state() != ServerState::default_state()) {
            output << " server_state:";
            output << SState::to_string(item.server_state().get_state());
        }

        // This only works when the full defs is requested, otherwise zero as defs is fabricated for handles
        output << " cal_count:";
        output << ecf::convert_to<std::string>(item.updateCalendarCount());
        if (ctx.style.is_one_of<PrintStyle::NET>()) {
            if (const auto& default_user = item.server_state().persona_default(); default_user) {
                output << " persona_default:";
                output << ecf::encode_base64(*default_user);
            }
        }
        output << "\n";

        // Write Server level variables, defined by the User
        for (const auto& variable : item.server_state().user_variables()) {
            using writer_t = Writer<Variable, Stream>;
            writer_t::write(output, variable, ctx);
        }

        // Write Server level variables
        for (const auto& variable : item.server_state().server_variables()) {
            using writer_t = Writer<Variable, Stream>;
            writer_t::write(output, variable, ctx, writer_t::empty, writer_t::server_variable_suffix);
        }

        // Write the server Permissions attribute; read back by PermissionsParser at the top level of a state file
        if (const auto* permissions = item.server_state().permissions(); permissions) {
            Writer<Permissions, Stream>::write(output, *permissions, ctx);
        }

        // READ by Defs::read_history()
        // We need to define a separator for the message, will to allow it to be re-read
        // This separator cannot be :
        // ' ' space, used in the messages
        // %  Used in job submission
        // :  Used in time, and name (:ma0)
        // [] Used in time
        // integers used in the time.
        // -  Used in commands
        if (item.get_save_edit_history()) {

            for (const auto& i : item.get_edit_history()) {
                Indent l(ctx);
                l.write(output);

                output << "history ";
                output << i.first;
                output << " ";                                  // node path
                const std::vector<std::string>& vec = i.second; // list of requests
                for (const auto& c : vec) {

                    // We expect to output a single newline.
                    // If there are additional new lines (e.g. during alter change label/value the user added new
                    // lines), any future parsing attempt will fail.
                    // To avoid this, we replace any '\n' with '\\n' and ensure we only output a single '\n' at the end.
                    if (c.find("\n") == std::string::npos) {
                        output << "\b";
                        output << c;
                    }
                    else {
                        std::string h = c;
                        ecf::algorithm::replace_all(h, "\n", "\\n");
                        output << "\b";
                        output << h;
                    }
                }
                output << "\n";
            }
            item.save_edit_history(false);
        }
    }
};

} // namespace implementation

/* ************************************************************************** */
/* *** Write entry point **************************************************** */
/* ************************************************************************** */

///
/// @brief Write an item to a buffer, using the specified context
///
/// @tparam T the type of item to write
/// @param buffer the buffer to write to
/// @param item the item to write
/// @param ctx the context for writing
///
template <typename T>
inline void write_t(std::string& buffer, const T& item, FormatContext& ctx) {
    buffer.reserve(1024 * 4); // Should be using a sensible default size for the buffer
    stringstreambuf output{buffer};
    implementation::Writer<T, stringstreambuf>::write(output, item, ctx);
}

///
/// @brief Write an item to a stream, using the specified context
///
/// @tparam Stream the type of the output stream
/// @tparam T the type of item to write
/// @param output the output stream to write to
/// @param item the item to write
/// @param ctx the context for writing
///
template <typename Stream, typename T>
inline void write_t(Stream& output, const T& item, FormatContext& ctx) {
    std::string buffer;
    write_t(buffer, item, ctx);
    output << buffer;
}

///
/// @brief Convert an item to a string, using the specified context
///
/// @tparam T the type of item to write
/// @param item the item to write
/// @param ctx the context for writing
/// @return the item as a string
///
template <typename T>
inline std::string as_string(const T& item, FormatContext& ctx) {
    std::string buffer;
    write_t(buffer, item, ctx);
    return buffer;
}

/* ************************************************************************** */
/* *** Write entry point (with PrintStyle) ********************************** */
/* ************************************************************************** */

///
/// @brief Write an expression to a buffer, using the specified PrintStyle and type of the expression
///
/// @param buffer the buffer to write to
/// @param item the expression to write
/// @param style the print style to use
/// @param type the type of expression (either "trigger" or "complete")
///
inline void write_t(std::string& buffer, const Expression& item, PrintStyle::Type_t style, const std::string& type) {
    buffer.reserve(1024 * 4); // Should be using a sensible default size for the buffer
    stringstreambuf output{buffer};
    auto ctx = FormatContext::make_for(style);
    implementation::Writer<Expression, stringstreambuf>::write(output, item, ctx, type);
}

///
/// @brief Write an item to a buffer, using the specified PrintStyle
///
/// @tparam T the type of item to write
/// @param buffer the buffer to write to
/// @param item the item to write
/// @param style the print style to use
///
template <typename T>
inline void write_t(std::string& buffer, const T& item, PrintStyle::Type_t style) {
    buffer.reserve(1024 * 4); // Should be using a sensible default size for the buffer
    stringstreambuf output{buffer};
    auto ctx = FormatContext::make_for(style);
    implementation::Writer<T, stringstreambuf>::write(output, item, ctx);
}

///
/// @brief Write an item to an output stream, using the specified PrintStyle
///
/// @tparam Stream the type of the output stream
/// @tparam T the type of item to write
/// @param output the output stream
/// @param item the item to write
/// @param style the print style to use
///
template <typename Stream, typename T>
inline void write_t(Stream& output, const T& item, PrintStyle::Type_t style) {
    std::string buffer;
    write_t(buffer, item, style);
    output << buffer;
}

///
/// @brief Convert an item to a string, using the specified PrintStyle
///
/// @tparam T the type of item to convert
/// @param item the item to convert
/// @param style the print style to use
/// @return the item as a string
///
template <typename T>
inline std::string as_string(const T& item, PrintStyle::Type_t style) {
    std::string buffer;
    write_t(buffer, item, style);
    return buffer;
}

} // namespace ecf
