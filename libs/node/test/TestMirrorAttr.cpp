// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/InLimit.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_MirrorAttr)

///
/// @brief Verifies that setStateOnly followed by set_most_significant_state_up_node_tree completes the parent family
///        without consuming a limit token, whereas set_state consumes one.
///
ECF_TEST_CASE(mirror_propagate_updates_parent_state) {
    using namespace ecf;

    //
    // This test does not exercise Mirror attribute itself.
    //
    // Instead it ensures that the `propagate` option on MirrorAttr correctly updates the
    // parent node state when the mirrored task transitions to COMPLETE.
    //
    // Since the mirrored task does not actually run locally,
    // this essentially exercises the following calling the sequence
    // to ensure that limits are not consumed/released.
    //
    //    task->setStateOnly(...)
    //    task->set_most_significant_state_up_node_tree(...)
    //

    std::string definition = R"(
        suite s1
          limit slot 3
          family f1
            task t1
              inlimit slot 1
          endfamily
        endsuite
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_CHECKM(parsedOK, {"Failed to parse definition: ", errorMsg});

    auto s = defs.findAbsNode("/s1");
    auto f = defs.findAbsNode("/s1/f1");
    auto t = defs.findAbsNode("/s1/f1/t1");

    defs.beginAll(); // all nodes → QUEUED

    auto l = s->find_limit("slot");
    ECF_REQUIRE(l);
    ECF_CHECK_EQUAL(l->value(), 0); // limit starts "empty"

    // --- Ensure setStateOnly() must NOT call update_limits()
    //
    t->setStateOnly(NState::SUBMITTED, true);
    ECF_CHECK_EQUAL(l->value(), 0);
    t->setStateOnly(NState::COMPLETE, true);
    ECF_CHECK_EQUAL(l->value(), 0);

    // --- Ensure set_most_significant_state_up_node_tree() propagates to parent
    //
    ECF_CHECK_NE(f->state(), NState::COMPLETE);
    t->set_most_significant_state_up_node_tree();
    ECF_CHECK_EQUAL(f->state(), NState::COMPLETE);

    // --- Ensure set_state() DOES call update_limits()
    //
    // This *negative* test proves WHY `set_state(...)` cannot be used (i.e. incorrectly updates limits),
    // and calling `setStateOnly(...)`+`set_most_significant_state_up_node_tree(...)` actually works
    f->setStateOnly(NState::QUEUED);
    t->setStateOnly(NState::QUEUED, true);
    l->reset();
    ECF_CHECK_EQUAL(l->value(), 0);

    t->set_state(NState::SUBMITTED);
    ECF_CHECK_EQUAL(l->value(), 1); // This represents the incorrect behaviour!
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
