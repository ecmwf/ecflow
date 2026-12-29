// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/Family.hpp"
#include "ecflow/node/NodePathAlgorithms.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Path)

ECF_TEST_CASE(test_cannot_create_path_from_empty_string) {
    auto result = ecf::Path::make("");
    ECF_CHECK_MESSAGE(!result.ok(), "expected !ok");
}

ECF_TEST_CASE(test_can_create_path_from_root_only) {
    auto result = ecf::Path::make("/");
    ECF_CHECK(result.ok());
    auto path = result.value();
    ECF_CHECK(path.empty());
    ECF_CHECK_EQUAL(path.size(), 0ul);
    ECF_CHECK_EQUAL(path.to_string(), "/");
}

ECF_TEST_CASE(test_can_create_path_with_single_token) {
    auto result = ecf::Path::make("/suite");
    ECF_CHECK(result.ok());
    auto path = result.value();
    ECF_CHECK(!path.empty());
    ECF_CHECK_EQUAL(path.size(), 1ul);
    ECF_CHECK_EQUAL(path[0], "suite");
    ECF_CHECK_EQUAL(path.to_string(), "/suite");
}

ECF_TEST_CASE(test_can_create_path_with_multiple_tokens) {
    auto result = ecf::Path::make("/suite/family/task");
    ECF_CHECK(result.ok());
    auto path = result.value();
    ECF_CHECK(!path.empty());
    ECF_CHECK_EQUAL(path.size(), 3ul);
    ECF_CHECK_EQUAL(path[0], "suite");
    ECF_CHECK_EQUAL(path[1], "family");
    ECF_CHECK_EQUAL(path[2], "task");
    ECF_CHECK_EQUAL(path.to_string(), "/suite/family/task");
}

ECF_TEST_CASE(test_can_create_path_with_empty_tokens) {
    auto result = ecf::Path::make("///suite///family///task");
    ECF_CHECK(result.ok());
    auto path = result.value();
    ECF_CHECK(!path.empty());
    ECF_CHECK_EQUAL(path.size(), 3ul);
    ECF_CHECK_EQUAL(path[0], "suite");
    ECF_CHECK_EQUAL(path[1], "family");
    ECF_CHECK_EQUAL(path[2], "task");
    ECF_CHECK_EQUAL(path.to_string(), "/suite/family/task");
}

ECF_TEST_SUITE_END() // T_Path

ECF_TEST_SUITE(T_Algorithms)

ECF_TEST_CASE(test_can_visit_defs) {
    Defs defs;
    suite_ptr s  = defs.add_suite("suite");
    family_ptr f = s->add_family("family");
    task_ptr t   = f->add_task("task");

    struct Visitor
    {
        void handle(const Defs& defs) { collected.push_back("defs"); }
        void handle(const Node& s) { collected.push_back("node: " + s.name()); }
        void not_found() {}

        std::vector<std::string> collected;
    };

    auto path = ecf::Path::make("/suite/family/task").value();
    Visitor visitor;
    ecf::visit(defs, path, visitor);

    ECF_CHECK_EQUAL(visitor.collected.size(), 4ul);
    ECF_CHECK_EQUAL(visitor.collected[0], "defs");
    ECF_CHECK_EQUAL(visitor.collected[1], "node: suite");
    ECF_CHECK_EQUAL(visitor.collected[2], "node: family");
    ECF_CHECK_EQUAL(visitor.collected[3], "node: task");
}

ECF_TEST_CASE(test_visit_root_path_only_visits_defs) {
    Defs defs;
    defs.add_suite("suite");

    struct Visitor
    {
        void handle(const Defs& defs) { collected.push_back("defs"); }
        void handle(const Node& s) { collected.push_back("node: " + s.name()); }
        void not_found() { not_found_called = true; }

        std::vector<std::string> collected;
        bool not_found_called = false;
    };

    auto path = ecf::Path::make("/").value();
    Visitor visitor;
    ecf::visit(defs, path, visitor);

    // An empty (root) path visits only the definitions, and no node
    ECF_CHECK_EQUAL(visitor.collected.size(), 1ul);
    ECF_CHECK_EQUAL(visitor.collected[0], "defs");
    ECF_CHECK(!visitor.not_found_called);
}

ECF_TEST_CASE(test_visit_unresolved_token_calls_not_found) {
    Defs defs;
    defs.add_suite("suite");

    struct Visitor
    {
        void handle(const Defs& defs) { collected.push_back("defs"); }
        void handle(const Node& s) { collected.push_back("node: " + s.name()); }
        void not_found() { not_found_called = true; }

        std::vector<std::string> collected;
        bool not_found_called = false;
    };

    auto path = ecf::Path::make("/suite/missing").value();
    Visitor visitor;
    ecf::visit(defs, path, visitor);

    // Traversal stops at the first unresolved token, invoking not_found()
    ECF_CHECK(visitor.not_found_called);
    ECF_CHECK_EQUAL(visitor.collected.size(), 2ul);
    ECF_CHECK_EQUAL(visitor.collected[0], "defs");
    ECF_CHECK_EQUAL(visitor.collected[1], "node: suite");
}

ECF_TEST_SUITE_END() // T_Algorithms

ECF_TEST_SUITE_END()
