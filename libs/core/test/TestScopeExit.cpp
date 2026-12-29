// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <memory>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "ecflow/test/scaffold/ScopeExit.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::test::scaffold::ScopeExit;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_ScopeExit)

ECF_TEST_CASE(test_action_runs_once_at_the_end_of_the_scope) {
    int runs = 0;
    {
        // The action can only be moved, thus the guard cannot copy it
        const ScopeExit guard([&runs, step = std::make_unique<int>(1)] { runs += *step; });
        ECF_CHECK_EQUAL(runs, 0);
    }
    ECF_CHECK_EQUAL(runs, 1);
}

ECF_TEST_CASE(test_action_runs_when_an_exception_leaves_the_scope) {
    int runs          = 0;
    const auto throws = [&] {
        const ScopeExit guard([&] { ++runs; });
        throw std::runtime_error("leaves the scope");
    };
    ECF_CHECK_THROW(throws(), std::runtime_error);
    ECF_CHECK_EQUAL(runs, 1);
}

ECF_TEST_CASE(test_action_runs_on_an_early_return) {
    int runs           = 0;
    const auto returns = [&](bool early) {
        const ScopeExit guard([&] { ++runs; });
        if (early) {
            return 1;
        }
        return 2;
    };
    ECF_CHECK_EQUAL(returns(true), 1);
    ECF_CHECK_EQUAL(runs, 1);
    ECF_CHECK_EQUAL(returns(false), 2);
    ECF_CHECK_EQUAL(runs, 2);
}

ECF_TEST_CASE(test_actions_run_in_reverse_order_of_creation) {
    std::vector<int> order;
    {
        const ScopeExit first([&] { order.push_back(1); });
        const ScopeExit second([&] { order.push_back(2); });
    }
    const std::vector<int> expected{2, 1};
    ECF_CHECK_EQUAL_COLLECTIONS(order.begin(), order.end(), expected.begin(), expected.end());
}

ECF_TEST_CASE(test_action_sees_the_values_at_the_end_of_the_scope) {
    int seen = 0;
    {
        int value = 1;
        const ScopeExit guard([&] { seen = value; });
        value = 2;
    }
    ECF_CHECK_EQUAL(seen, 2);
}

ECF_TEST_CASE(test_no_exception_leaves_the_guard) {
    // Without an explicit noexcept, the destructor of the guard would be as permissive as that of the action
    struct ActionWithThrowingDestructor
    {
        // NOLINTNEXTLINE(bugprone-unsafe-to-allow-exceptions, modernize-use-equals-default)
        ~ActionWithThrowingDestructor() noexcept(false) {}
        void operator()() const {}
    };
    ECF_CHECK(!std::is_nothrow_destructible_v<ActionWithThrowingDestructor>);
    ECF_CHECK(std::is_nothrow_destructible_v<ScopeExit<ActionWithThrowingDestructor>>);
    ECF_CHECK(std::is_nothrow_destructible_v<ScopeExit<void (*)()>>);
}

ECF_TEST_CASE(test_guard_can_be_neither_copied_nor_moved) {
    // A second object would run the action a second time
    using Guard = ScopeExit<void (*)()>;
    ECF_CHECK(!std::is_copy_constructible_v<Guard>);
    ECF_CHECK(!std::is_move_constructible_v<Guard>);
    ECF_CHECK(!std::is_copy_assignable_v<Guard>);
    ECF_CHECK(!std::is_move_assignable_v<Guard>);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
