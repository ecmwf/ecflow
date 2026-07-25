// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <memory>
#include <string>

#include "ecflow/node/ExprAst.hpp"

namespace ecf::expression::v2 {

///
/// @brief Parses a trigger/complete expression and builds an abstract syntax tree (AST).
///
/// @details This is the handcrafted implementation that replaces the Boost.Spirit Classic grammar
/// used by ecf::expression::v1::ExprParser. It is a recursive-descent parser written production by
/// production from the grammar of docs/ug/user_manual/expression_spec.rst, and builds the same Ast*
/// classes as V1. Where V1 departs from the specification, V2 follows the specification.
///
/// The ExprDuplicate cache is consulted first, so that identical expressions incur the parse cost only
/// once per process lifetime; a clone of each accepted tree is stored under the expression text.
///
/// @invariant After a successful doParse(), getAst() returns a non-null pointer and the returned
///            ast() unique_ptr is non-null until moved.
///
class ExprParser {
public:
    ///
    /// @brief Constructs an ExprParser bound to the given expression string.
    ///
    /// @param[in] expression The trigger/complete expression text to parse.
    ///
    explicit ExprParser(const std::string& expression);

    ExprParser(const ExprParser&)                  = delete;
    const ExprParser& operator=(const ExprParser&) = delete;
    ExprParser(ExprParser&&)                       = delete;
    ExprParser& operator=(ExprParser&&)            = delete;

    ~ExprParser() = default;

    ///
    /// @brief Parses the bound expression and builds the AST.
    ///
    /// @param[out] errorMsg Diagnostic message populated when parsing fails, with the position and what was
    ///                      expected there; left unchanged on success.
    /// @return true when the expression is accepted and the AST is valid; false otherwise.
    /// @note A malformed expression, including an integer beyond the range of int or an invalid date/time
    ///       instant, never throws: it is reported through @p errorMsg.
    ///
    bool doParse(std::string& errorMsg);

    ///
    /// @brief Returns ownership of the AST, leaving this parser with a null AST.
    ///
    /// @return The abstract syntax tree produced by doParse(), or an empty unique_ptr when
    ///         doParse() has not been called or returned false.
    ///
    std::unique_ptr<AstTop> ast() { return std::move(ast_); }

    ///
    /// @brief Returns a non-owning pointer to the AST.
    ///
    /// @return Raw pointer to the AST, or nullptr when doParse() has not succeeded.
    ///
    AstTop* getAst() const { return ast_.get(); }

private:
    std::unique_ptr<AstTop> ast_;
    std::string expr_;
};

} // namespace ecf::expression::v2
