// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <memory> // for unique_ptr

#include "ecflow/node/ExprAst.hpp"

class Node;

namespace cereal {
class access;
}

/// class PartExpression:
///  Hold a single expression, optional can specify whether it is to be And' or
///  'Ored' when used as a part of a larger expression.
///  Uses compiler , generated destructor, assignment,  copy constructor
class PartExpression {
public:
    enum ExprType { FIRST, AND, OR };

    PartExpression()
        : type_(default_expr_type()) {}
    explicit PartExpression(const std::string& expression)
        : exp_(expression),
          type_(default_expr_type()) {}
    explicit PartExpression(std::string&& expression)
        : exp_(std::move(expression)),
          type_(default_expr_type()) {}
    PartExpression(const std::string& expression, bool and_type)
        : exp_(expression),
          type_((and_type) ? AND : OR) {}
    PartExpression(std::string&& expression, bool and_type)
        : exp_(std::move(expression)),
          type_((and_type) ? AND : OR) {}

    static ExprType default_expr_type() { return FIRST; } // NEVER change

    const std::string& expression() const { return exp_; }
    bool andExpr() const { return (type_ == AND) ? true : false; }
    bool orExpr() const { return (type_ == OR) ? true : false; }

    std::string toString(const std::string& exprType) const;

    bool operator==(const PartExpression& rhs) const { return type_ == rhs.type_ && exp_ == rhs.exp_; }
    bool operator!=(const PartExpression& rhs) const { return !operator==(rhs); }

    /// Parse the expression and create the abstract syntax tree
    std::unique_ptr<AstTop> parseExpressions(std::string& errorMsg) const;

    void set_expr_type(ExprType t) { type_ = t; }
    ExprType expr_type() const { return type_; }

private:
    std::string exp_;
    ExprType type_;

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar);
};

////////////////////////////////////////////////////////////////////////////////////////
// Class Expression:
//       A Expression occur in a Trigger or Complete statement
//       This class hold a number of part expression.
//       It can also create a  single AST from the part expressions
// NOTE: Distinguish between parser errors, and node path resolution
//       Here we are only concerned with parser errors.
// Use compiler , generated destructor, assignment,  copy constructor
class Expression {
public:
    Expression();
    explicit Expression(const std::string& expression);
    explicit Expression(const PartExpression&);

    Expression(const Expression& rhs);
    // prevent assignment since we have an unique_ptr
    Expression& operator=(Expression const& f) = delete;

    bool operator==(const Expression& rhs) const {
        if (free_ != rhs.free_) {
            return false;
        }
        return vec_ == rhs.vec_;
    }
    bool operator!=(const Expression& rhs) const { return !operator==(rhs); }

    /// Helper function, will parse the expression and return the abstract syntax tree

    static std::unique_ptr<AstTop> parse(const std::string& expression_to_parse,
                                         const std::string& error_msg_context); // Will throw for parse errors
    static std::unique_ptr<AstTop> parse_no_throw(const std::string& expression_to_parse,
                                                  std::string& error_msg_context);

    /// User should add "trigger" or "complete" at the start.
    /// The part expression's are combined and returned as a single string
    std::string expression() const { return compose_expression(vec_); }
    static std::string compose_expression(const std::vector<PartExpression>& vec);

    /// Use when we want to compose a large expression from a set of smaller ones
    void add(const PartExpression& t);
    void add_expr(const std::vector<PartExpression>& vec);

    // ==============================================================================================
    // CREATE AST tree for each expression and COMBINE AST for each expression into a single AST.
    // ==============================================================================================
    void createAST(Node* parent_node, const std::string& exprType, std::string& errorMsg) const;
    AstTop* get_ast() const { return theCombinedAst_.get(); } // can return NULL

    ///
    /// @brief Marks the expression free, so that it is satisfied whatever its evaluation gives.
    ///
    /// The flag is kept here, rather than in the expression tree, as the tree is created on demand and not persisted.
    /// It is set through Node::freeTrigger() (by the FreeDep command, and when restoring the state) and
    /// Node::freeComplete() (when restoring the state), and is to be tested before the expression is evaluated. The
    /// state change number is updated on a change only.
    ///
    void setFree();

    ///
    /// @brief Clears the free flag, so that the expression is evaluated again (on begin, requeue and reset).
    ///
    /// The state change number is updated on a change only.
    ///
    void clearFree();

    ///
    /// @brief Tells whether the expression was marked free (see setFree()); the expression itself is not evaluated.
    ///
    /// @return true when the expression was marked free.
    ///
    bool isFree() const { return free_; }
    bool empty() const { return vec_.empty(); }
    const std::vector<PartExpression>& expr() const { return vec_; }

    // The state_change_no is never reset. Must be incremented if it can affect equality
    unsigned int state_change_no() const { return state_change_no_; }

private:
    // They are created on demand. reasons:
    // 1/ Help with AIX serialisation
    // 2/ Help to reduce network traffic
    mutable std::unique_ptr<AstTop> theCombinedAst_; // *not* persisted, demand created
    std::vector<PartExpression> vec_;
    unsigned int state_change_no_{0}; // *not* persisted, only used on server side
    bool free_{false};

private:
    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar);
};
