// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "MockServer.hpp"
#include "ecflow/attribute/Variable.hpp"
#include "ecflow/base/ClientToServerRequest.hpp"
#include "ecflow/base/cts/task/LabelCmd.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/QueryCmd.hpp"
#include "ecflow/base/stc/ServerToClientCmd.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using ecf::test::scaffold::TestLog;

// ---------------------------------------------------------------------------------------------------------
// Test fixture and helpers
//
// Every test below starts from its own, freshly-built Defs (see make_test_defs()), and submits a single
// QueryCmd to it via invoke_query(). Tests are organised into one ECF_TEST_SUITE per query type
// (state, dstate, repeat, event, meter, limit/limit_max, label, trigger, variable, and variables attached
// to the server itself), so that a failure immediately identifies which attribute kind is affected.
// ---------------------------------------------------------------------------------------------------------

namespace {

// Names of the attributes attached to the fixture built by make_test_defs(), kept as named constants so
// that tests refer to them without repeating (and risking a typo in) the literal names used during setup.
const std::string k_meter_name = "m";
const std::string k_event_name = "event";
const std::string k_label_name = "name";
const std::string k_limit_name = "limit_x";

///
/// @brief Builds the Defs fixture shared by all tests in this file.
///
///  suite suite
///     limit limit_x 12
///     repeat date YMD 20090916 20200916
///     family f
///           edit var2 var2
///           task t1
///               edit var1 var1
///               meter m 0 100 100
///               event event
///           task t2
///               label name value new_value
///     endfamily
///     task task
///  endsuite
///
/// Each test calls this to obtain its own copy of the fixture, so that a test that mutates state (e.g.
/// suspending a node, updating a label) cannot affect any other test.
///
static Defs make_test_defs() {
    Defs defs;

    task_ptr t1 = Task::create("t1");
    t1->addMeter(Meter(k_meter_name, 0, 100, 100));
    t1->addEvent(Event(k_event_name));
    t1->add_variable("var1", "var1");

    suite_ptr s = defs.add_suite("suite");
    s->addLimit(Limit(k_limit_name, 12));
    s->addRepeat(RepeatDate("YMD", 20090916, 20200916, 1));

    family_ptr f = s->add_family("f");
    f->add_variable("var2", "var2");
    f->addTask(t1);

    task_ptr t2 = f->add_task("t2");
    t2->add_label(k_label_name, "value", "");

    s->addTask(Task::create("task"));

    defs.beginAll(); // clears label 'new_value', computes generated variables, etc.
    return defs;
}

///
/// @brief Submits `cmd` to a MockServer wrapping `defs`
///
/// Any failure is reported by `cmd` throwing (typically std::runtime_error),
/// which is propagated so that tests can assert on it directly, e.g. via ECF_CHECK_THROW.
///
/// @param defs the suite definition being used
/// @param cmd the command being invoked/handled
/// @return the text-based reply.
/// @throws std::runtime_error or whatever the command handling throws when the command fails
///
static std::string invoke(Defs& defs, const Cmd_ptr& cmd) {
    ClientToServerRequest request;
    request.set_cmd(cmd);
    MockServer server(&defs);
    STC_Cmd_ptr result = request.handleRequest(&server);
    return result ? result->get_string() : std::string();
}

///
/// @brief Invokes a QueryCmd on the given `defs`
///
/// This is a convenience wrapper over `invoke()`, for the common case of submitting a QueryCmd.
/// `path_to_task`
/// defaults to the task used throughout these tests as the (fictitious) caller of the query; it is only
/// relevant for logging and has no bearing on the query result.
///
/// @param defs the suite definition being used
/// @param query_type the query type, one of [state, dstate, event, meter, limit, limit_max, label, variable, trigger]
/// @param path_to_attribute the path to the node whose attribute is being queried
/// @param attribute the name of the attribute being queried (empty for state and dstate)
/// @param path_to_task the path to the task that is invoking the query (for logging only)
/// @param evaluate only valid with query type 'variable': resolve variable references in the value
/// @return the text-based reply, when command handling is successful; otherwise, empty string.
/// @throws std::runtime_error or whatever the command handling throws when the command fails
///
static std::string invoke_query(Defs& defs,
                                const std::string& query_type,
                                const std::string& path_to_attribute,
                                const std::string& attribute    = "",
                                const std::string& path_to_task = "/suite/f/t1",
                                bool evaluate                   = false) {
    return invoke(defs, Cmd_ptr(new QueryCmd(query_type, path_to_attribute, attribute, path_to_task, evaluate)));
}

///
/// @brief Invokes a `--query variable <path>:<name> --evaluate` on the given `defs`
///
/// This is a convenience wrapper over `invoke_query()`, for the evaluated variable queries.
///
/// @param defs the suite definition being used
/// @param path_to_attribute the path to the node whose variable is being queried ('/' for the server)
/// @param attribute the name of the variable being queried
/// @return the text-based reply, when command handling is successful; otherwise, empty string.
/// @throws std::runtime_error or whatever the command handling throws when the command fails
///
static std::string
invoke_evaluated_variable_query(Defs& defs, const std::string& path_to_attribute, const std::string& attribute) {
    return invoke_query(defs, "variable", path_to_attribute, attribute, "/suite/f/t1", true);
}

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_QueryCmd)

ECF_TEST_SUITE(T_State)

//
// Scope: --query state
//

///
/// @brief Verifies that querying the state of a node that does not exist fails.
///
ECF_TEST_CASE(test_query_state_fails_for_unknown_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the state of a node that does not exist in the definition fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "state", "/suite/f/t11"), std::runtime_error);
}

///
/// @brief Verifies that the state query returns queued for a suite that has begun but has no active task.
///
ECF_TEST_CASE(test_query_state_returns_current_state) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the state of an existing node returns its current state.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "state", "/suite");
    ECF_CHECKM(res == "queued", {"expected query state to return queued but found: ", res});
}

///
/// @brief Verifies that the state query returns the name of the state of a task, for every possible node state.
///
ECF_TEST_CASE(test_query_state_reflects_all_possible_states) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the state of a node correctly reflects every possible NState value.
    //

    Defs defs = make_test_defs();

    // Note: a task out of the repeat on `suite` is selected, because setting a task to complete inside a repeat would
    //       immediately cause it to requeue. The node is mutated directly (bypassing commands) purely to set up the
    //       pre-condition for each query.

    node_ptr task = defs.findAbsNode("/suite/task");

    for (const auto& state : NState::allStates()) {
        task->setStateOnly(NState::toState(state));
        std::string res = invoke_query(defs, "state", task->absNodePath());
        ECF_CHECKM(res == state, {"expected query state to return ", state, " but found: ", res});
    }
}

///
/// @brief Verifies that the state query on the path / returns the state of the whole definition.
///
ECF_TEST_CASE(test_query_state_returns_server_state) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying state at path '/' returns the server's own state, not a node's.
    //

    Defs defs = make_test_defs();
    defs.set_state_only(NState::State::UNKNOWN);
    std::string res = invoke_query(defs, "state", "/");
    ECF_CHECKM(res == "unknown", {"expected query state to return unknown but found: ", res});
}

ECF_TEST_SUITE_END() // T_State

ECF_TEST_SUITE(T_DState)

//
// Scope: --query dstate
//

///
/// @brief Verifies that querying the dstate of a node that does not exist fails.
///
ECF_TEST_CASE(test_query_dstate_fails_for_unknown_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the dstate of a node that does not exist in the definition fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "dstate", "/suite/f/t11"), std::runtime_error);
}

///
/// @brief Verifies that the dstate query returns the state of a node that is not suspended.
///
ECF_TEST_CASE(test_query_dstate_returns_current_state) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the dstate of an existing, non-suspended node returns its current state.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "dstate", "/suite/f");
    ECF_CHECKM(res == "queued", {"expected query dstate to return queued but found: ", res});
}

///
/// @brief Verifies that the dstate query returns suspended for a suspended task.
///
ECF_TEST_CASE(test_query_dstate_returns_suspended) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: unlike 'state', 'dstate' distinguishes the 'suspended' state.
    //

    Defs defs = make_test_defs();
    invoke(defs, Cmd_ptr(new PathsCmd(PathsCmd::SUSPEND, "/suite/task")));

    std::string res = invoke_query(defs, "dstate", "/suite/task", "", "/suite/task");
    ECF_CHECKM(res == "suspended", {"expected query dstate to return suspended but found: ", res});
}

ECF_TEST_SUITE_END() // T_DState

ECF_TEST_SUITE(T_Repeat)

//
// Scope: --query repeat
//

///
/// @brief Verifies that the repeat query fails on a task without a repeat of its own, although its suite has one.
///
ECF_TEST_CASE(test_query_repeat_fails_when_node_has_no_repeat) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the repeat on a node that has no such attribute fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "repeat", "/suite/f/t1", ""), std::runtime_error);
}

///
/// @brief Verifies that the repeat query fails when its attribute is neither empty, prev nor next.
///
ECF_TEST_CASE(test_query_repeat_fails_for_invalid_attribute) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the repeat with an attribute other than 'prev'/'next' fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "repeat", "/suite", "fred", "/suite"), std::runtime_error);
}

///
/// @brief Verifies that the repeat query without an attribute returns the current date of the repeat.
///
ECF_TEST_CASE(test_query_repeat_returns_current_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the repeat with no attribute returns its current value.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "repeat", "/suite", "", "/suite");
    ECF_CHECKM(res == "20090916", {"expected query repeat to return '20090916' but found: ", res});
}

///
/// @brief Verifies that the repeat query with prev returns the first date when the repeat is already at its first date.
///
ECF_TEST_CASE(test_query_repeat_returns_previous_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the repeat with attribute 'prev' returns the previous value, without modifying the real
    // repeat.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "repeat", "/suite", "prev", "/suite");
    ECF_CHECKM(res == "20090916", {"expected query repeat to return '20090916' but found: ", res});
}

///
/// @brief Verifies that the repeat query with next returns the date that follows the current one.
///
ECF_TEST_CASE(test_query_repeat_returns_next_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying the repeat with attribute 'next' returns the next value, without modifying the real
    // repeat.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "repeat", "/suite", "next", "/suite");
    ECF_CHECKM(res == "20090917", {"expected query repeat to return '20090917' but found: ", res});
}

ECF_TEST_SUITE_END() // T_Repeat

ECF_TEST_SUITE(T_Event)

//
// Scope: --query event
//

///
/// @brief Verifies that the event query fails for an event name that the task does not have.
///
ECF_TEST_CASE(test_query_event_fails_for_unknown_event_name) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an unknown event name fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "event", "/suite/f/t1", "eventxx"), std::runtime_error);
}

///
/// @brief Verifies that the event query fails on a suite without events, although a task below it has the event.
///
ECF_TEST_CASE(test_query_event_fails_when_node_has_no_event) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an event on a node that has no such attribute fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "event", "/suite", k_event_name), std::runtime_error);
}

///
/// @brief Verifies that the event query fails when the path names no node.
///
ECF_TEST_CASE(test_query_event_fails_for_unknown_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an event on an unknown node path fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "event", "xxxx/f/t1", k_event_name), std::runtime_error);
}

///
/// @brief Verifies that the event query returns clear for an event that has not been set.
///
ECF_TEST_CASE(test_query_event_returns_current_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an event returns its current value ('clear', since it has not been set).
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "event", "/suite/f/t1", k_event_name);
    ECF_CHECKM(res == "clear", {"expected query event to return clear but found: ", res});
}

///
/// @brief Verifies that the event query returns set once the event is set.
///
ECF_TEST_CASE(test_query_event_returns_set_when_event_is_set) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: once an event is set, querying it returns 'set' rather than the default 'clear'.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->set_event(k_event_name);

    std::string res = invoke_query(defs, "event", "/suite/f/t1", k_event_name);
    ECF_CHECKM(res == "set", {"expected query event to return set but found: ", res});
}

ECF_TEST_SUITE_END() // T_Event

ECF_TEST_SUITE(T_Meter)

//
// Scope: --query meter
//

///
/// @brief Verifies that the meter query fails for a meter name that the task does not have.
///
ECF_TEST_CASE(test_query_meter_fails_for_unknown_meter_name) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an unknown meter name fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "meter", "/suite/f/t1", "meterxx"), std::runtime_error);
}

///
/// @brief Verifies that the meter query fails on a suite without meters, although a task below it has the meter.
///
ECF_TEST_CASE(test_query_meter_fails_when_node_has_no_meter) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a meter on a node that has no such attribute fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "meter", "/suite", k_meter_name), std::runtime_error);
}

///
/// @brief Verifies that the meter query returns the minimum of a meter that has not been changed.
///
ECF_TEST_CASE(test_query_meter_returns_current_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a meter returns its current value.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "meter", "/suite/f/t1", k_meter_name);
    ECF_CHECKM(res == "0", {"expected query meter to return 0 but found: ", res});
}

///
/// @brief Verifies that the meter query returns the new value after the meter is changed.
///
ECF_TEST_CASE(test_query_meter_returns_updated_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: after the meter's value is changed, querying it returns the new value, not just 0.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->set_meter(k_meter_name, 42);

    std::string res = invoke_query(defs, "meter", "/suite/f/t1", k_meter_name);
    ECF_CHECKM(res == "42", {"expected query meter to return 42 but found: ", res});
}

ECF_TEST_SUITE_END() // T_Meter

ECF_TEST_SUITE(T_Limit)

//
// Scope: --query limit / --query limit_max
//

///
/// @brief Verifies that the limit query fails when the path names no node.
///
ECF_TEST_CASE(test_query_limit_fails_for_unknown_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a limit on an unknown node path fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "limit", "xxxx/f/t1", k_limit_name, "/suite"), std::runtime_error);
}

///
/// @brief Verifies that the limit_max query fails when the path names no node.
///
ECF_TEST_CASE(test_query_limit_max_fails_for_unknown_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a limit's maximum value on an unknown node path fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "limit_max", "xxxx/f/t1", k_limit_name, "/suite"), std::runtime_error);
}

///
/// @brief Verifies that the limit query returns 0 for a limit without consumed tokens.
///
ECF_TEST_CASE(test_query_limit_returns_current_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a limit returns its current value.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "limit", "/suite", k_limit_name);
    ECF_CHECKM(res == "0", {"expected query limit to return 0 but found: ", res});
}

///
/// @brief Verifies that the limit_max query returns the maximum of the limit, not its current value.
///
ECF_TEST_CASE(test_query_limit_max_returns_maximum_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a limit's maximum value returns the configured maximum.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "limit_max", "/suite", k_limit_name);
    ECF_CHECKM(res == "12", {"expected query limit_max to return 12 but found: ", res});
}

///
/// @brief Verifies that the limit query returns the number of tokens consumed.
///
ECF_TEST_CASE(test_query_limit_returns_updated_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: after some of the limit's tokens have been consumed, querying it returns the updated
    // value, not the initial 0.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite")->find_limit(k_limit_name)->increment(5, "/suite/f/t1");

    std::string res = invoke_query(defs, "limit", "/suite", k_limit_name);
    ECF_CHECKM(res == "5", {"expected query limit to return 5 but found: ", res});
}

ECF_TEST_SUITE_END() // T_Limit

ECF_TEST_SUITE(T_Label)

//
// Scope: --query label
//

///
/// @brief Verifies that the label query fails on a task without labels.
///
ECF_TEST_CASE(test_query_label_fails_when_node_has_no_label) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a label on a node that has no such attribute fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "label", "/suite/f/t1", k_label_name), std::runtime_error);
}

///
/// @brief Verifies that the label query fails for a label name that the task does not have.
///
ECF_TEST_CASE(test_query_label_fails_for_unknown_label_name) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an unknown label name fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "label", "/suite/f/t2", "fred", "/suite/f/t2"), std::runtime_error);
}

///
/// @brief Verifies that the label query returns the original value of a label that has not been updated.
///
ECF_TEST_CASE(test_query_label_returns_initial_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying a label returns its initial value before any update.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "label", "/suite/f/t2", k_label_name, "/suite/f/t2");
    ECF_CHECKM(res == "value", {"expected query label to return 'value' but found: ", res});
}

///
/// @brief Verifies that the label query returns the new value set by a LabelCmd.
///
ECF_TEST_CASE(test_query_label_returns_new_value_after_update) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: after a LabelCmd updates the label's new value, querying the label returns that updated value.
    //

    Defs defs = make_test_defs();
    invoke(defs,
           Cmd_ptr(new LabelCmd("/suite/f/t2",
                                Submittable::DUMMY_JOBS_PASSWORD(),
                                Submittable::DUMMY_PROCESS_OR_REMOTE_ID(),
                                1,
                                k_label_name,
                                "new_value")));

    std::string res = invoke_query(defs, "label", "/suite/f/t2", k_label_name, "/suite/f/t2");
    ECF_CHECKM(res == "new_value", {"expected query label to return 'new_value' but found: ", res});
}

ECF_TEST_SUITE_END() // T_Label

ECF_TEST_SUITE(T_Trigger)

//
// Scope: --query trigger
//

///
/// @brief Verifies that the trigger query fails for an incomplete expression, whether evaluated on a suite or on a
///        task.
///
ECF_TEST_CASE(test_query_trigger_fails_to_parse) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression that fails to parse must be rejected, regardless of which node is used to
    // evaluate it.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "trigger", "/suite", "1 == "), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "trigger", "/suite/f/t1", "1 == "), std::runtime_error);
}

///
/// @brief Verifies that the trigger query fails for an expression that refers to a node that does not exist.
///
ECF_TEST_CASE(test_query_trigger_fails_for_reference_to_unknown_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression referencing a node that does not exist must be rejected.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "trigger", "/suite/f/t1", "t3 == complete"), std::runtime_error);
}

///
/// @brief Verifies that the trigger query returns false when the state of the other node does not match the expression.
///
ECF_TEST_CASE(test_query_trigger_evaluates_to_false) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression referencing another node's state evaluates to 'false' when condition does not hold.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite/f/t1", "t2 == complete");
    ECF_CHECKM(res == "false", {"expected query trigger to return false but found: ", res});
}

///
/// @brief Verifies that the trigger query returns true for an expression that always holds.
///
ECF_TEST_CASE(test_query_trigger_evaluates_to_true) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a tautological trigger expression evaluates to 'true'.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite/f/t1", "1 == 1");
    ECF_CHECKM(res == "true", {"expected query trigger to return true but found: ", res});
}

///
/// @brief Verifies that a trigger query can refer to a variable of the node itself, whose text value counts as 0.
///
ECF_TEST_CASE(test_query_trigger_supports_node_scoped_variable_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression can reference a variable defined on the node itself.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite/f/t1", "/suite/f/t1:var1 == 0");
    ECF_CHECKM(res == "true", {"expected query trigger to return true but found: ", res});
}

///
/// @brief Verifies that a trigger query can refer to a variable of the parent family, whose text value counts as 0.
///
ECF_TEST_CASE(test_query_trigger_supports_parent_scoped_variable_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression can reference a variable defined on a parent family.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite/f/t1", "/suite/f:var2 == 0");
    ECF_CHECKM(res == "true", {"expected query trigger to return true but found: ", res});
}

///
/// @brief Verifies that a trigger query can compare the value of a meter.
///
ECF_TEST_CASE(test_query_trigger_supports_meter_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression can reference a meter's value.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite/f/t1", "/suite/f/t1:m == 0");
    ECF_CHECKM(res == "true", {"expected query trigger to return true but found: ", res});
}

///
/// @brief Verifies that a trigger query on an event alone returns false while the event is clear.
///
ECF_TEST_CASE(test_query_trigger_supports_event_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression can reference an event, evaluating to 'false' while the event is clear.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite/f/t1", "/suite/f/t1:event");
    ECF_CHECKM(res == "false", {"expected query trigger to return false but found: ", res});
}

///
/// @brief Verifies that a trigger query can compare the current value of a date repeat.
///
ECF_TEST_CASE(test_query_trigger_supports_repeat_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a trigger expression can reference a repeat's current value.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "trigger", "/suite", "/suite:YMD == 20090916");
    ECF_CHECKM(res == "true", {"expected query trigger to return true but found: ", res});
}

ECF_TEST_SUITE_END() // T_Trigger

ECF_TEST_SUITE(T_Variable)

//
// Scope: --query variable (node-scoped)
//

///
/// @brief Verifies that the variable query fails for a name found neither on the node nor above it.
///
ECF_TEST_CASE(test_query_variable_fails_for_unknown_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an unknown variable name fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "variable", "/suite/f/t1", "XXXX"), std::runtime_error);
}

///
/// @brief Verifies that the variable query returns the value of a variable defined on the node itself.
///
ECF_TEST_CASE(test_query_variable_returns_value_defined_on_node) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a variable defined directly on the queried node is found.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "variable", "/suite/f/t1", "var1");
    ECF_CHECKM(res == "var1", {"expected query variable to return var1 but found: ", res});
}

///
/// @brief Verifies that the variable query on a task returns the value of a variable defined on its family.
///
ECF_TEST_CASE(test_query_variable_returns_value_defined_on_parent_family) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the variable search walks up the node tree, so a variable defined on a parent family is found
    // even when queried via a child task's path.
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "variable", "/suite/f/t1", "var2");
    ECF_CHECKM(res == "var2", {"expected query variable to return var2 but found: ", res});
}

///
/// @brief Verifies that the variable query on a task returns the value of the repeat of its suite.
///
ECF_TEST_CASE(test_query_variable_returns_repeat_value_defined_on_parent_suite) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the variable search also finds repeat/generated variables defined further up the tree (here,
    // the YMD repeat defined on the parent suite).
    //

    Defs defs       = make_test_defs();
    std::string res = invoke_query(defs, "variable", "/suite/f/t1", "YMD");
    ECF_CHECKM(res == "20090916", {"expected query variable to return 20090916 but found: ", res});
}

ECF_TEST_SUITE_END() // T_Variable

ECF_TEST_SUITE(T_ServerVariable)

//
// Scope: --query variable /:name (path '/' represents the server itself)
//

///
/// @brief Verifies that the variable query on the path / returns a user variable of the server.
///
ECF_TEST_CASE(test_query_variable_returns_user_defined_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a user-defined variable attached to the server itself (path '/') can be queried via
    // `--query variable /:name`.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("SERVER_VAR", "server_var_value");

    std::string res = invoke_query(defs, "variable", "/", "SERVER_VAR");
    ECF_CHECKM(res == "server_var_value", {"expected query variable to return server_var_value but found: ", res});
}

///
/// @brief Verifies that the variable query on the path / returns a variable generated by the server, such as ECF_PORT.
///
ECF_TEST_CASE(test_query_variable_returns_generated_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a generated/server-defined variable (as opposed to a user-defined one) can also be queried via
    // path '/'.
    //

    Defs defs = make_test_defs();
    defs.server_state().set_server_variables({Variable("ECF_PORT", "3141")});

    std::string res = invoke_query(defs, "variable", "/", "ECF_PORT");
    ECF_CHECKM(res == "3141", {"expected query variable to return 3141 but found: ", res});
}

///
/// @brief Verifies that the variable query on the path / prefers a user variable to a generated one of the same name.
///
ECF_TEST_CASE(test_query_variable_prefers_user_defined_over_generated_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: when both a user-defined and a server-defined (generated) variable exist with the same name,
    // the user-defined variable's value takes precedence.
    //

    Defs defs = make_test_defs();
    defs.server_state().set_server_variables({Variable("ECF_PORT", "3141")});
    defs.server_state().add_or_update_user_variables("ECF_PORT", "user_override_value");

    std::string res = invoke_query(defs, "variable", "/", "ECF_PORT");
    ECF_CHECKM(res == "user_override_value",
               {"expected query variable to return user_override_value (user variable should take "
                "precedence) but found: ",
                res});
}

///
/// @brief Verifies that the variable query returns an empty text for a server variable with an empty value, instead of
///        failing.
///
ECF_TEST_CASE(test_query_variable_returns_empty_value_for_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a server variable can legitimately hold an empty value; querying it must succeed and return an
    // empty string, rather than being (incorrectly) reported as "not found". Regression test for
    // ECFLOW-2108.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("EMPTY_SERVER_VAR", "");

    // If the query incorrectly throws, `res` is left at this sentinel (non-empty) value, so the
    // ECF_CHECKM below still fails instead of masking the regression as a false pass.
    std::string res = "<not set>";
    ECF_CHECK_NO_THROW(res = invoke_query(defs, "variable", "/", "EMPTY_SERVER_VAR"));
    ECF_CHECKM(res.empty(), {"expected query variable to return an empty string but found: ", res});
}

///
/// @brief Verifies that the variable query on the path / fails for a variable that the server does not have.
///
ECF_TEST_CASE(test_query_variable_fails_for_unknown_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an unknown server variable fails.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "variable", "/", "XXXX_SERVER_VAR"), std::runtime_error);
}

///
/// @brief Verifies that an event query on the path / fails.
///
ECF_TEST_CASE(test_query_fails_for_unsupported_query_type_against_server) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the server (path '/') only supports 'state' and 'variable' queries; any other query type must
    // fail.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "event", "/", "event"), std::runtime_error);
}

ECF_TEST_SUITE_END() // T_ServerVariable

ECF_TEST_SUITE(T_EvaluatedVariable)

//
// Scope: --query variable <path>:name --evaluate
//

///
/// @brief Verifies that a variable without references has the same value with and without --evaluate.
///
ECF_TEST_CASE(test_query_variable_evaluate_returns_value_without_references_unchanged) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a variable whose value holds no variable reference is returned as stored, with or without --evaluate.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_EQUAL(invoke_query(defs, "variable", "/suite/f/t1", "var1"), "var1");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "var1"), "var1");
}

///
/// @brief Verifies that --evaluate replaces the references to variables of the task, its family and its suite, and that
///        the raw value is returned without it.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_references_to_parent_variables) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the scenario from ECFLOW-1975, i.e. a task variable composed of the values of parent variables.
    // Without --evaluate the raw value is returned; with --evaluate the references are resolved.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite")->add_variable("YYYY", "2000");
    defs.findAbsNode("/suite/f")->add_variable("MM", "01");
    defs.findAbsNode("/suite/f/t1")->add_variable("DD", "02");
    defs.findAbsNode("/suite/f/t1")->add_variable("YMD", "%YYYY%%MM%%DD%");

    ECF_CHECK_EQUAL(invoke_query(defs, "variable", "/suite/f/t1", "YMD"), "%YYYY%%MM%%DD%");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "YMD"), "20000102");
}

///
/// @brief Verifies that --evaluate replaces a reference to the repeat of the suite with its current value.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_references_to_repeat) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a reference to the repeat defined on the suite (see make_test_defs()) is resolved to the current
    // repeat value.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("REF", "date=%YMD%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"), "date=20090916");
}

///
/// @brief Verifies that --evaluate follows a chain of references between variables of a task down to the final value.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_nested_references) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: references are resolved recursively, i.e. A -> %B% -> %C% -> value.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("A", "%B%");
    defs.findAbsNode("/suite/f/t1")->add_variable("B", "%C%");
    defs.findAbsNode("/suite/f/t1")->add_variable("C", "value");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "A"), "value");
}

///
/// @brief Verifies that --evaluate replaces a reference to the generated variable ECF_NAME with the path of the task.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_generated_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: references to generated variables (e.g. ECF_NAME) are resolved.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("ME", "%ECF_NAME%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "ME"), "/suite/f/t1");
}

///
/// @brief Verifies that --evaluate uses the character given by ECF_MICRO on the suite, and leaves references written
///        with the usual % unchanged.
///
ECF_TEST_CASE(test_query_variable_evaluate_honours_ecf_micro) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the micro character is taken from ECF_MICRO; references using the default '%' are then left as-is.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite")->add_variable("ECF_MICRO", "#");
    defs.findAbsNode("/suite/f/t1")->add_variable("REF", "#var2#-%var2%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"), "var2-%var2%");
}

///
/// @brief Verifies that --evaluate uses the default given within a reference when the variable is not defined.
///
ECF_TEST_CASE(test_query_variable_evaluate_uses_default_for_missing_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the %VAR:default% form uses the default value when VAR is not defined.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("REF", "%UNDEFINED:fallback%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"), "fallback");
}

///
/// @brief Verifies that --evaluate turns a double % in a node variable into a single one.
///
ECF_TEST_CASE(test_query_variable_evaluate_collapses_double_micro) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a double micro character (%%) is collapsed to a single one.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("REF", "100%%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"), "100%");
}

///
/// @brief Verifies that --evaluate resolves the references of a node variable, and leaves a final % without a partner
///        and the text after it unchanged.
///
ECF_TEST_CASE(test_query_variable_evaluate_leaves_trailing_unpaired_micro_untouched) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: micro characters are paired from left to right. A trailing micro character without a partner
    // does not form a reference: it, and the text after it, are returned untouched, while every reference
    // before it is resolved. This is the same behaviour as job generation, and is not an error.
    //

    Defs defs   = make_test_defs();
    node_ptr t1 = defs.findAbsNode("/suite/f/t1");
    t1->add_variable("ONLY_UNPAIRED", "%MALFORMED");
    t1->add_variable("AFTER_REFERENCE", "some %var1% then %MALFORMED");
    t1->add_variable("AFTER_NESTED", "%var2%/%var1%/%MALFORMED");
    t1->add_variable("UNPAIRED_AT_END", "value%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "ONLY_UNPAIRED"), "%MALFORMED");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "AFTER_REFERENCE"),
                    "some var1 then %MALFORMED");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "AFTER_NESTED"), "var2/var1/%MALFORMED");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "UNPAIRED_AT_END"), "value%");
}

///
/// @brief Verifies that an unpaired % in the middle of a value pairs with the next one, so that --evaluate fails,
///        unless it is doubled.
///
ECF_TEST_CASE(test_query_variable_evaluate_pairs_micro_characters_left_to_right) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: an unpaired micro character in the middle of the value is not skipped; it pairs with the next
    // one, so the text in between is taken as the reference name. Such a name is not defined, hence the
    // evaluation fails. A literal micro character must be doubled instead.
    //

    Defs defs   = make_test_defs();
    node_ptr t1 = defs.findAbsNode("/suite/f/t1");
    t1->add_variable("MID_UNPAIRED", "a %B c %var1% e"); // read as reference 'B c ' followed by literal 'var1'
    t1->add_variable("MID_DOUBLED", "a %% c %var1% e");  // literal '%' followed by reference 'var1'

    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/suite/f/t1", "MID_UNPAIRED"), std::runtime_error);
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "MID_DOUBLED"), "a % c var1 e");
}

///
/// @brief Verifies that --evaluate fails when one of the references of a node variable is undefined, whereas the raw
///        value can still be queried.
///
ECF_TEST_CASE(test_query_variable_evaluate_fails_for_unresolved_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a reference that cannot be resolved is an error; a partially substituted value is never returned.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("REF", "%var1%-%UNDEFINED%");

    ECF_CHECK_EQUAL(invoke_query(defs, "variable", "/suite/f/t1", "REF"), "%var1%-%UNDEFINED%");
    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"), std::runtime_error);
}

///
/// @brief Verifies that --evaluate fails for a node variable that refers to itself.
///
ECF_TEST_CASE(test_query_variable_evaluate_fails_for_self_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a self-referencing variable (infinite recursion) is an error, and does not hang.
    //

    Defs defs = make_test_defs();
    defs.findAbsNode("/suite/f/t1")->add_variable("LOOP", "%LOOP%");

    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/suite/f/t1", "LOOP"), std::runtime_error);
}

///
/// @brief Verifies that an empty node variable is returned as empty text, with and without --evaluate, and that a
///        reference to it is replaced by nothing.
///
ECF_TEST_CASE(test_query_variable_evaluate_returns_empty_value) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a node variable that exists with an empty value evaluates to an empty string, with and without
    // --evaluate; and a reference to such a variable is replaced by nothing.
    //

    Defs defs   = make_test_defs();
    node_ptr t1 = defs.findAbsNode("/suite/f/t1");
    t1->add_variable("EMPTY", "");
    t1->add_variable("REF", "[%EMPTY%]");

    std::string res = "<not set>";
    ECF_CHECK_NO_THROW(res = invoke_query(defs, "variable", "/suite/f/t1", "EMPTY"));
    ECF_CHECKM(res.empty(), {"expected an empty value but found: ", res});

    res = "<not set>";
    ECF_CHECK_NO_THROW(res = invoke_evaluated_variable_query(defs, "/suite/f/t1", "EMPTY"));
    ECF_CHECKM(res.empty(), {"expected an empty evaluated value but found: ", res});

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"), "[]");
}

///
/// @brief Verifies that a variable query with --evaluate fails for a name that does not exist.
///
ECF_TEST_CASE(test_query_variable_evaluate_fails_for_unknown_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: querying an unknown variable name fails, regardless of --evaluate.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/suite/f/t1", "XXXX"), std::runtime_error);
}

///
/// @brief Verifies that --evaluate replaces the references between server variables on the path /, and that the raw
///        value is returned without it.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_server_variable_references) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', references in a server variable are resolved against the server variables.
    //

    Defs defs = make_test_defs();
    defs.server_state().set_server_variables({Variable("ECF_PORT", "3141")});
    defs.server_state().add_or_update_user_variables("SERVER_REF", "port=%ECF_PORT%");

    ECF_CHECK_EQUAL(invoke_query(defs, "variable", "/", "SERVER_REF"), "port=%ECF_PORT%");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "SERVER_REF"), "port=3141");
}

///
/// @brief Verifies that --evaluate resolves the references of a server variable, and leaves a final % without a partner
///        and the text after it unchanged.
///
ECF_TEST_CASE(test_query_variable_evaluate_leaves_trailing_unpaired_micro_untouched_in_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', a trailing unpaired micro character is likewise returned untouched, after the
    // references before it are resolved.
    //

    Defs defs = make_test_defs();
    defs.server_state().set_server_variables({Variable("ECF_PORT", "3141")});
    defs.server_state().add_or_update_user_variables("ONLY_UNPAIRED", "%MALFORMED");
    defs.server_state().add_or_update_user_variables("AFTER_REFERENCE", "port %ECF_PORT% then %MALFORMED");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "ONLY_UNPAIRED"), "%MALFORMED");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "AFTER_REFERENCE"), "port 3141 then %MALFORMED");
}

///
/// @brief Verifies that --evaluate fails for a server variable that refers to an undefined variable.
///
ECF_TEST_CASE(test_query_variable_evaluate_fails_for_unresolved_server_variable_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', a reference that cannot be resolved is an error.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("SERVER_REF", "%UNDEFINED_SERVER_VAR%");

    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/", "SERVER_REF"), std::runtime_error);
}

///
/// @brief Verifies that an empty server variable can be queried through a task, and that a reference to it in a task
///        variable is replaced by nothing.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_reference_to_empty_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a node variable referencing a server variable that exists with an empty value is resolved (the
    // reference is replaced by the empty value), rather than reported as unresolved. The empty server variable
    // can also be queried directly through a node path.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("EMPTY_SERVER_VAR", "");
    defs.findAbsNode("/suite/f/t1")->add_variable("REF", "prefix%EMPTY_SERVER_VAR%suffix");

    std::string res = "<not set>";
    ECF_CHECK_NO_THROW(res = invoke_evaluated_variable_query(defs, "/suite/f/t1", "REF"));
    ECF_CHECKM(res == "prefixsuffix", {"expected 'prefixsuffix' but found: ", res});

    res = "<not set>";
    ECF_CHECK_NO_THROW(res = invoke_query(defs, "variable", "/suite/f/t1", "EMPTY_SERVER_VAR"));
    ECF_CHECKM(res.empty(), {"expected an empty value but found: ", res});
}

///
/// @brief Verifies that --evaluate returns empty text for an empty server variable, replaces a reference to it by
///        nothing, and fails for an unknown one.
///
ECF_TEST_CASE(test_query_variable_evaluate_returns_empty_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', a server variable that exists with an empty value evaluates to an empty string,
    // and a reference to it is replaced by nothing. An unknown server variable, by contrast, fails.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("EMPTY", "");
    defs.server_state().add_or_update_user_variables("REF", "[%EMPTY%]");

    std::string res = "<not set>";
    ECF_CHECK_NO_THROW(res = invoke_evaluated_variable_query(defs, "/", "EMPTY"));
    ECF_CHECKM(res.empty(), {"expected an empty evaluated value but found: ", res});

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "REF"), "[]");

    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/", "XXXX_SERVER_VAR"), std::runtime_error);
}

///
/// @brief Verifies that --evaluate follows a chain of references between server variables, both user and generated
///        ones.
///
ECF_TEST_CASE(test_query_variable_evaluate_resolves_nested_server_variable_references) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', references are resolved recursively (A -> %B% -> %C% -> value) through the server
    // variables, across user and generated server variables.
    //

    Defs defs = make_test_defs();
    defs.server_state().set_server_variables({Variable("ECF_PORT", "3141")});
    defs.server_state().add_or_update_user_variables("A", "%B%");
    defs.server_state().add_or_update_user_variables("B", "%C%:%ECF_PORT%");
    defs.server_state().add_or_update_user_variables("C", "value");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "A"), "value:3141");
}

///
/// @brief Verifies that a default within a reference of a server variable is used only when the variable referred to is
///        not defined.
///
ECF_TEST_CASE(test_query_variable_evaluate_uses_default_for_missing_server_variable_reference) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', the %VAR:default% form uses the default value when VAR is not defined, and the
    // variable value when it is.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("DEFINED", "defined");
    defs.server_state().add_or_update_user_variables("WITH_DEFAULT", "%UNDEFINED:fallback%");
    defs.server_state().add_or_update_user_variables("DEFINED_WINS", "%DEFINED:fallback%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "WITH_DEFAULT"), "fallback");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "DEFINED_WINS"), "defined");
}

///
/// @brief Verifies that --evaluate turns each double % in a server variable into a single one.
///
ECF_TEST_CASE(test_query_variable_evaluate_collapses_double_micro_in_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', a double micro character is collapsed into a single one.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("PERCENT", "100%%");
    defs.server_state().add_or_update_user_variables("FORMAT", "date +%%Y%%m%%d");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "PERCENT"), "100%");
    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "FORMAT"), "date +%Y%m%d");
}

///
/// @brief Verifies that --evaluate uses the character given by the server variable ECF_MICRO, and leaves references
///        written with the usual % unchanged.
///
ECF_TEST_CASE(test_query_variable_evaluate_honours_ecf_micro_in_server_variable) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', the micro character is taken from the ECF_MICRO server variable; references using
    // the default '%' are then left as-is.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("ECF_MICRO", "#");
    defs.server_state().add_or_update_user_variables("TARGET", "target");
    defs.server_state().add_or_update_user_variables("REF", "#TARGET#-%TARGET%");

    ECF_CHECK_EQUAL(invoke_evaluated_variable_query(defs, "/", "REF"), "target-%TARGET%");
}

///
/// @brief Verifies that --evaluate fails for a server variable that refers to itself, and for two that refer to each
///        other.
///
ECF_TEST_CASE(test_query_variable_evaluate_fails_for_server_variable_cycle) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: for path '/', a self-referencing variable and a mutually referencing pair are errors, and do not
    // hang.
    //

    Defs defs = make_test_defs();
    defs.server_state().add_or_update_user_variables("LOOP", "%LOOP%");
    defs.server_state().add_or_update_user_variables("PING", "%PONG%");
    defs.server_state().add_or_update_user_variables("PONG", "%PING%");

    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/", "LOOP"), std::runtime_error);
    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/", "PING"), std::runtime_error);
}

///
/// @brief Verifies that --evaluate fails for two node variables that refer to each other.
///
ECF_TEST_CASE(test_query_variable_evaluate_fails_for_node_variable_cycle) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: a mutually referencing pair of node variables is an error, and does not hang (the self-reference
    // case is covered by test_query_variable_evaluate_fails_for_self_reference).
    //

    Defs defs   = make_test_defs();
    node_ptr t1 = defs.findAbsNode("/suite/f/t1");
    t1->add_variable("PING", "%PONG%");
    t1->add_variable("PONG", "%PING%");

    ECF_CHECK_THROW(invoke_evaluated_variable_query(defs, "/suite/f/t1", "PING"), std::runtime_error);
}

///
/// @brief Verifies that --evaluate is rejected with every query type other than variable, even when the query is
///        otherwise valid.
///
ECF_TEST_CASE(test_query_evaluate_fails_for_non_variable_query_type) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: --evaluate is only valid with query type 'variable'; any other query type must fail, even when the
    // query would otherwise succeed.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "state", "/suite/f/t1", "", "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "dstate", "/suite/f/t1", "", "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "repeat", "/suite", "", "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "event", "/suite/f/t1", k_event_name, "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "meter", "/suite/f/t1", k_meter_name, "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "limit", "/suite", k_limit_name, "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "limit_max", "/suite", k_limit_name, "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "label", "/suite/f/t2", k_label_name, "/suite/f/t1", true), std::runtime_error);
    ECF_CHECK_THROW(invoke_query(defs, "trigger", "/suite/f/t1", "/suite/f/t2 == complete", "/suite/f/t1", true),
                    std::runtime_error);
}

///
/// @brief Verifies that the printed form of a variable query includes --evaluate only when it was requested.
///
ECF_TEST_CASE(test_query_variable_evaluate_print_includes_evaluate_option) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the logged form of the command records that --evaluate was requested, and only then.
    //

    {
        std::string printed;
        QueryCmd cmd("variable", "/suite/f/t1", "var1", "/suite/f/t2", true);
        cmd.print_only(printed);
        ECF_CHECK_EQUAL(printed, "--query=variable /suite/f/t1:var1 --evaluate /suite/f/t2");
    }
    {
        std::string printed;
        QueryCmd cmd("variable", "/suite/f/t1", "var1", "/suite/f/t2", false);
        cmd.print_only(printed);
        ECF_CHECK_EQUAL(printed, "--query=variable /suite/f/t1:var1 /suite/f/t2");
    }
}

///
/// @brief Verifies that query commands that differ only in the evaluate flag are not equal, and that the flag is false
///        by default.
///
ECF_TEST_CASE(test_query_evaluate_equality) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: two query commands are equal only when the evaluate flag matches, in addition to every other
    // field; the comparison is symmetric.
    //

    QueryCmd raw("variable", "/suite/f/t1", "var1", "/suite/f/t2", false);
    QueryCmd raw_again("variable", "/suite/f/t1", "var1", "/suite/f/t2", false);
    QueryCmd evaluated("variable", "/suite/f/t1", "var1", "/suite/f/t2", true);
    QueryCmd evaluated_again("variable", "/suite/f/t1", "var1", "/suite/f/t2", true);

    ECF_CHECK(raw.equals(&raw_again));
    ECF_CHECK(evaluated.equals(&evaluated_again));
    ECF_CHECK(!raw.equals(&evaluated));
    ECF_CHECK(!evaluated.equals(&raw));

    // the default for the flag is false
    QueryCmd defaulted("variable", "/suite/f/t1", "var1", "/suite/f/t2");
    ECF_CHECK(defaulted.equals(&raw));
    ECF_CHECK(!defaulted.equals(&evaluated));
}

///
/// @brief Verifies that CtsApi::query adds --evaluate as a separate last argument only when requested, and not by
///        default.
///
ECF_TEST_CASE(test_query_evaluate_cts_api_argument_vector) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: the argument vector generated by CtsApi::query() carries --evaluate as a standalone trailing token
    // when requested, and nothing extra otherwise; this is the form used by the test interface and logging.
    //

    {
        std::vector<std::string> expected = {"--query=variable", "/suite/f/t1:var1", "--evaluate"};
        std::vector<std::string> actual   = CtsApi::query("variable", "/suite/f/t1", "var1", true);
        ECF_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
    }
    {
        std::vector<std::string> expected = {"--query=variable", "/suite/f/t1:var1"};
        std::vector<std::string> actual   = CtsApi::query("variable", "/suite/f/t1", "var1", false);
        ECF_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
    }
    {
        // the default for the flag is false
        std::vector<std::string> expected = {"--query=variable", "/:SERVER_VAR"};
        std::vector<std::string> actual   = CtsApi::query("variable", "/", "SERVER_VAR");
        ECF_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
    }
}

ECF_TEST_SUITE_END() // T_EvaluatedVariable

///
/// @brief Verifies that a printed query ends with the path of the calling task, and has no such path when there is no
///        calling task.
///
ECF_TEST_CASE(test_query_print_includes_calling_task_path) {
    //
    // Test: when a QueryCmd is constructed with a non-empty path_to_task (as when invoked from a
    // '.ecf' script), print() includes that path, distinct from path_to_attribute, so the log can be
    // traced back to the calling task.
    //

    QueryCmd cmd("state", "/suite/f/t1", "", "/suite/f/t2");
    std::string out;
    cmd.print(out);
    ECF_CHECKM(out.find("/suite/f/t2") != std::string::npos,
               {"expected print() output to include the calling task path but found: ", out});

    // The task path is a separate token, so that the logged command remains unambiguous
    std::string only;
    cmd.print_only(only);
    ECF_CHECK_EQUAL(only, "--query=state /suite/f/t1 /suite/f/t2");

    // ... and is omitted, without a trailing separator, when the command is invoked from the command line
    QueryCmd from_cli("state", "/suite/f/t1", "", "");
    only.clear();
    from_cli.print_only(only);
    ECF_CHECK_EQUAL(only, "--query=state /suite/f/t1");
}

///
/// @brief Verifies that handling one query increases the query counter of the server statistics from 0 to 1.
///
ECF_TEST_CASE(test_query_increments_server_query_stats_counter) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: handling a QueryCmd increments AbstractServer::update_stats().query_ by exactly one.
    // The MockServer is constructed directly here (rather than via invoke_query()), so that its
    // stats can be inspected after the request completes.
    //

    Defs defs = make_test_defs();
    MockServer server(&defs);
    ECF_REQUIRE_EQUAL(server.stats().query_, 0u);

    ClientToServerRequest request;
    request.set_cmd(Cmd_ptr(new QueryCmd("state", "/suite", "", "/suite/f/t1")));
    request.handleRequest(&server);

    ECF_CHECK_EQUAL(server.stats().query_, 1u);
}

///
/// @brief Verifies that a query with an unknown query type fails.
///
ECF_TEST_CASE(test_query_fails_for_unrecognised_query_type) {
    TestLog test_log("test_query_cmd.log");

    //
    // Test: an unrecognised query type (not one of state/dstate/repeat/event/meter/label/trigger/limit/
    // limit_max/variable) must fail.
    //

    Defs defs = make_test_defs();
    ECF_CHECK_THROW(invoke_query(defs, "xxxxx", "/suite/f/t1", k_event_name), std::runtime_error);

    /// Destroy System singleton to avoid valgrind from complaining
    System::destroy();
}

ECF_TEST_SUITE_END() // T_QueryCmd

ECF_TEST_SUITE_END() // U_Base
