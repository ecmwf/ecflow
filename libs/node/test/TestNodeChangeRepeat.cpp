// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>

#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Pins the behaviour of Node::changeRepeat, used by `--alter change repeat`.
///

namespace {

///
/// @brief Enables the server-side change numbers for the lifetime of the object.
///
struct ServerScope
{
    ServerScope() { Ecf::set_server(true); }
    ~ServerScope() { Ecf::set_server(false); }
    ServerScope(const ServerScope&)            = delete;
    ServerScope& operator=(const ServerScope&) = delete;
};

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_NodeChangeRepeat)

///
/// @brief Verifies that changing the current value of a repeat keeps its range and step, and increases the change
///        number of the repeat but not that of the node.
///
ECF_TEST_CASE(change_repeat_updates_the_value_only) {
    Defs defs;
    suite_ptr s  = defs.add_suite("s");
    family_ptr f = s->add_family("f");
    f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));

    ServerScope server;
    auto node_change_no   = f->state_change_no();
    auto repeat_change_no = f->repeat().state_change_no();

    f->changeRepeat("20260315");

    ECF_CHECK_EQUAL(f->repeat().value(), 20260315);
    ECF_CHECK_EQUAL(f->repeat().start(), 20260101);
    ECF_CHECK_EQUAL(f->repeat().end(), 20261231);
    ECF_CHECK_EQUAL(f->repeat().step(), 1);
    ECF_CHECK_GT(f->repeat().state_change_no(), repeat_change_no);
    // Only the Repeat records the change; the node change number, which triggers a resend of all the node
    // attributes during an incremental sync, is left unchanged
    ECF_CHECK_EQUAL(f->state_change_no(), node_change_no);
}

///
/// @brief Verifies that changing the value of a repeat leaves a queued task queued and a complete task complete, even
///        when the repeat becomes valid again.
///
ECF_TEST_CASE(change_repeat_leaves_the_node_state_unchanged) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 1, 1));

    ServerScope server;
    defs.beginAll();

    // A queued node stays queued
    ECF_REQUIRE_EQUAL(t->state(), NState::QUEUED);
    t->changeRepeat("1");
    ECF_CHECK_EQUAL(t->repeat().value(), 1);
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);

    // Completing the task increments the Repeat; once past its end, the task stays complete
    t->set_state(NState::COMPLETE);
    ECF_REQUIRE_EQUAL(t->state(), NState::COMPLETE);
    ECF_REQUIRE(!t->repeat().valid());
    ECF_REQUIRE_EQUAL(t->repeat().value(), 2);

    // A complete node stays complete, even though its Repeat becomes valid again
    t->changeRepeat("0");
    ECF_CHECK_EQUAL(t->repeat().value(), 0);
    ECF_CHECK(t->repeat().valid());
    ECF_CHECK_EQUAL(t->state(), NState::COMPLETE);
}

///
/// @brief Verifies that variable lookup, substitution and triggers see a changed repeat value at once, although the
///        generated variable named after the repeat keeps its old value.
///
ECF_TEST_CASE(change_repeat_is_seen_at_once_by_variables_and_triggers) {
    Defs defs;
    suite_ptr s  = defs.add_suite("s");
    family_ptr f = s->add_family("f");
    f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
    task_ptr t  = f->add_task("t");
    task_ptr t2 = s->add_task("t2");
    t2->add_trigger("f:YMD eq 20260315 and f:YMD_DD eq 15");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));
    defs.beginAll();

    ECF_REQUIRE(!t2->triggerAst()->evaluate());
    // the generated variables of a task are created on first use
    ECF_REQUIRE_EQUAL(t->findGenVariable("N").value(), "0");

    f->changeRepeat("20260315");
    t->changeRepeat("4");

    // Once created, the generated variable named after the Repeat is refreshed only on requeue or job submission
    ECF_CHECK_EQUAL(f->findGenVariable("YMD").value(), "20260101");
    ECF_CHECK_EQUAL(f->findGenVariable("YMD_DD").value(), "15");
    ECF_CHECK_EQUAL(t->findGenVariable("N").value(), "0");

    // Variable lookup, substitution and triggers read the Repeat itself
    std::string value;
    ECF_REQUIRE(t->findParentVariableValue("YMD", value));
    ECF_CHECK_EQUAL(value, "20260315");
    std::string cmd = "%YMD% %YMD_DD% %YMD_JULIAN% %N%";
    ECF_REQUIRE(t->variableSubstitution(cmd));
    ECF_CHECK_EQUAL(cmd, "20260315 15 " + std::to_string(ecf::CalendarDate(20260315).as_julian_day().value()) + " 4");
    ECF_CHECK(t2->triggerAst()->evaluate());
}

///
/// @brief Verifies that changing the begin, end or step of a repeat increases the change number of the node and
///        refreshes the generated variables, unlike a change of the current value.
///
ECF_TEST_CASE(change_of_the_range_marks_the_node_changed) {
    Defs defs;
    family_ptr f = defs.add_suite("s")->add_family("f");
    f->addRepeat(RepeatDate("YMD", 20260101, 20261231, 1));
    ECF_REQUIRE_EQUAL(f->findGenVariable("YMD").value(), "20260101");

    ServerScope server;
    {
        // a change of the current value only, as an option: the node change number stays
        auto node_change_no = f->state_change_no();
        f->changeRepeat("--current 20260110");
        ECF_CHECK_EQUAL(f->repeat().value(), 20260110);
        ECF_CHECK_EQUAL(f->state_change_no(), node_change_no);
    }
    {
        // a change of the range: the node change number moves, so that clients receive the whole Repeat, and the
        // generated variables, the one named after the Repeat included, are refreshed
        auto node_change_no = f->state_change_no();
        f->changeRepeat("--begin 20260201 --end 20260228");
        ECF_CHECK_EQUAL(f->repeat().start(), 20260201);
        ECF_CHECK_EQUAL(f->repeat().end(), 20260228);
        ECF_CHECK_EQUAL(f->repeat().value(), 20260201);
        ECF_CHECK_GT(f->state_change_no(), node_change_no);
        ECF_CHECK_EQUAL(f->findGenVariable("YMD").value(), "20260201");
        ECF_CHECK_EQUAL(f->findGenVariable("YMD_MM").value(), "02");
    }
    {
        // a change of the step of a repeat day is a change of the range too
        task_ptr t = defs.findAbsNode("/s")->suite()->add_task("t");
        t->addRepeat(RepeatDay(1));
        auto node_change_no = t->state_change_no();
        t->changeRepeat("--step 2");
        ECF_CHECK_EQUAL(t->repeat().step(), 2);
        ECF_CHECK_GT(t->state_change_no(), node_change_no);
    }
}

///
/// @brief Verifies that a change of the range refused for a zero step leaves the end, the step and the change numbers
///        of the task and its repeat unchanged.
///
ECF_TEST_CASE(refused_change_of_the_range_leaves_the_node_unchanged) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 2));

    ServerScope server;
    auto node_change_no   = t->state_change_no();
    auto repeat_change_no = t->repeat().state_change_no();
    ECF_CHECK_THROW(t->changeRepeat("--end 20 --step 0"), std::runtime_error);
    ECF_CHECK_EQUAL(t->repeat().end(), 10);
    ECF_CHECK_EQUAL(t->repeat().step(), 2);
    ECF_CHECK_EQUAL(t->state_change_no(), node_change_no);
    ECF_CHECK_EQUAL(t->repeat().state_change_no(), repeat_change_no);
}

///
/// @brief Verifies that changing the range of a repeat keeps an active task active and a complete task complete, while
///        the current value follows the new begin.
///
ECF_TEST_CASE(change_of_the_range_leaves_the_node_state_unchanged) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));

    ServerScope server;
    defs.beginAll();

    // a running task, whose value is clamped by a new begin
    t->changeRepeat("3");
    t->set_state(NState::ACTIVE);
    t->changeRepeat("--begin 5");
    ECF_CHECK_EQUAL(t->repeat().value(), 5);
    ECF_CHECK_EQUAL(t->state(), NState::ACTIVE);

    // its completion increments the clamped value: 5 is not run
    t->set_state(NState::COMPLETE);
    ECF_CHECK_EQUAL(t->repeat().value(), 6);
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);

    // a completed task stays complete when its range is extended
    t->changeRepeat("--end 6");
    t->set_state(NState::COMPLETE); // 6 -> 7, past the end
    ECF_REQUIRE_EQUAL(t->state(), NState::COMPLETE);
    ECF_REQUIRE(!t->repeat().valid());
    t->changeRepeat("--end 10");
    ECF_CHECK(t->repeat().valid());
    ECF_CHECK_EQUAL(t->repeat().value(), 7);
    ECF_CHECK_EQUAL(t->state(), NState::COMPLETE);
}

///
/// @brief Verifies that changing the repeat of a task without one throws an error naming the task, and adds no repeat.
///
ECF_TEST_CASE(change_repeat_without_repeat_is_refused) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");

    std::string error;
    try {
        t->changeRepeat("1");
    }
    catch (const std::runtime_error& e) {
        error = e.what();
    }
    ECF_CHECKM(error.find("Could not find repeat on /s/t") != std::string::npos, {"unexpected error: ", error});
    ECF_CHECK(t->repeat().empty());
}

///
/// @brief Verifies that a repeat value outside the range, or that is not a number, is refused and leaves the current
///        value unchanged.
///
ECF_TEST_CASE(change_repeat_with_invalid_value_is_refused) {
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    t->addRepeat(RepeatInteger("N", 0, 10, 1));

    ECF_CHECK_THROW(t->changeRepeat("11"), std::runtime_error);
    ECF_CHECK_THROW(t->changeRepeat("x"), std::runtime_error);
    ECF_CHECK_EQUAL(t->repeat().value(), 0);
}

ECF_TEST_SUITE_END() // T_NodeChangeRepeat

ECF_TEST_SUITE_END() // U_Node
