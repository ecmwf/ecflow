// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/ExprDuplicate.hpp"

#include <iostream>
#include <mutex>
#include <unordered_map>

#include "ecflow/core/Ecf.hpp"
#include "ecflow/node/ExprAst.hpp"

using expression_cache_t = std::unordered_map<std::string, std::unique_ptr<AstTop>>;

static expression_cache_t duplicate_expr;
// The cache is shared by the threads of the process that parse expressions (the requests of the REST API, for one)
static std::mutex duplicate_expr_mutex;

ExprDuplicate::~ExprDuplicate() {
    std::scoped_lock lock(duplicate_expr_mutex);
    duplicate_expr.clear();
}

void ExprDuplicate::dump(const std::string& msg) {
    std::scoped_lock lock(duplicate_expr_mutex);
    std::cout << "ExprDuplicate::dump server(" << Ecf::server() << ") " << msg << "\n";
    for (const auto& i : duplicate_expr) {
        std::cout << "   " << i.first << " :" << i.second.get() << "\n";
    }
}

std::unique_ptr<AstTop> ExprDuplicate::find(const std::string& expr) {
    std::scoped_lock lock(duplicate_expr_mutex);
    if (auto it = duplicate_expr.find(expr); it != duplicate_expr.end()) {
        return std::unique_ptr<AstTop>((*it).second->clone());
    }
    return std::unique_ptr<AstTop>();
}

void ExprDuplicate::add(const std::string& expr, AstTop* ast) {
    assert(!expr.empty() && ast);
    auto clone = std::unique_ptr<AstTop>(ast->clone());
    std::scoped_lock lock(duplicate_expr_mutex);
    duplicate_expr.emplace(expr, std::move(clone));
}
