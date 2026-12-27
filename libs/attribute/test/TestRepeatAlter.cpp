// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Tests the change of the begin, end, step and current value of a Repeat, given as options in the value of
///        `--alter change repeat` (e.g. "--begin 20260101 --end 20261231").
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

///
/// @brief Describes the definition and the value of a Repeat, to compare a Repeat before and after a change.
///
std::string state_of(const Repeat& rep) {
    return rep.toString() + " value " + std::to_string(rep.index_or_value());
}

///
/// @brief Checks that the change is accepted, and gives the expected definition and value.
///
/// @param[in,out] rep the Repeat to change
/// @param[in] value the value given to the change
/// @param[in] definition the expected definition, as written in a definition file
/// @param[in] expected_value the expected index_or_value()
///
void check_changed(Repeat& rep, const std::string& value, const std::string& definition, long expected_value) {
    ServerScope server;
    auto before = rep.state_change_no();

    ECF_REQUIREM(
        [&]() {
            try {
                rep.change(value);
                return true;
            }
            catch (const std::exception& e) {
                ECF_TEST_MESSAGE("change(" << value << ") refused: " << e.what());
                return false;
            }
        }(),
        {"expected change(", value, ") to be accepted"});

    ECF_CHECK_EQUAL(rep.toString(), "  repeat " + definition + "\n");
    ECF_CHECK_EQUAL(rep.index_or_value(), expected_value);
    ECF_CHECKM(rep.state_change_no() > before, {"expected the change number to increase for ", value});
}

///
/// @brief Checks that the change is refused with the expected error, and leaves the Repeat unchanged.
///
void check_refused(Repeat& rep, const std::string& value, const std::string& fragment) {
    ServerScope server;
    auto before_change_no = rep.state_change_no();
    auto before           = state_of(rep);

    std::string error;
    try {
        rep.change(value);
    }
    catch (const std::runtime_error& e) {
        error = e.what();
    }

    ECF_CHECKM(!error.empty(), {"expected change(", value, ") to be refused for ", before});
    ECF_CHECKM(error.find(fragment) != std::string::npos,
               {"expected '", fragment, "' in the error for change(", value, "), but found: ", error});
    ECF_CHECK_EQUAL(state_of(rep), before);
    ECF_CHECK_EQUAL(rep.state_change_no(), before_change_no);
}

long seconds(const char* instant) {
    return ecf::repeat::to_seconds(ecf::repeat::parse_instant(instant));
}

} // namespace

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_RepeatAlter)

/*
 * Test Suite: ::options
 * ************************************************************ */

ECF_TEST_SUITE(options)

///
/// @brief Verifies that an unknown option, a repeated option, an option without a value or an extra value is refused
///        with a clear error, and leaves the repeat unchanged.
///
ECF_TEST_CASE(malformed_option_strings_are_refused) {
    Repeat rep(RepeatInteger("N", 0, 10, 1));
    check_refused(rep, "--", "unknown option '--'");
    check_refused(rep, "--foo 1", "unknown option '--foo'");
    check_refused(rep, "--begin 1 --foo 2", "unknown option '--foo'");
    check_refused(rep, "--begin", "the option --begin expects a value");
    check_refused(rep, "--begin 1 --end", "the option --end expects a value");
    // an option name is never the value of another option
    check_refused(rep, "--end --begin 5", "the option --end expects a value");
    check_refused(rep, "--begin --end 5", "the option --begin expects a value");
    check_refused(rep, "--begin --step 1", "the option --begin expects a value");
    check_refused(rep, "--begin --current 5", "the option --begin expects a value");
    check_refused(rep, "--begin 1 --begin 2", "the option --begin is given more than once");
    check_refused(rep, "--current 1 --current 2", "the option --current is given more than once");
    check_refused(rep, "--begin 1 2", "unknown option '2'"); // one value per option
}

///
/// @brief Verifies that four different orders of --begin, --end and --current give the same integer repeat and current
///        value, including with extra spaces or tabs.
///
ECF_TEST_CASE(options_may_be_given_in_any_order_with_any_spacing) {
    for (const std::string value : {"--begin 2 --end 8 --current 4",
                                    "--current 4 --end 8 --begin 2",
                                    "--end   8  --begin 2\t--current 4  ",
                                    "--end 8 --current 4 --begin 2"}) {
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        check_changed(rep, value, "integer N 2 8", 4);
    }
}

///
/// @brief Verifies that a plain value and the same value given with --current have the same effect on a repeat, or the
///        same error.
///
ECF_TEST_CASE(plain_value_and_current_option_are_equivalent) {
    Repeat plain(RepeatInteger("N", 0, 10, 2));
    Repeat option(RepeatInteger("N", 0, 10, 2));
    check_changed(plain, "6", "integer N 0 10 2", 6);
    check_changed(option, "--current 6", "integer N 0 10 2", 6);
    ECF_CHECK(plain == option);

    // ... including the errors
    check_refused(plain, "5", "is not in line with the delta/step");
    check_refused(option, "--current 5", "is not in line with the delta/step");
    check_refused(plain, "12", "should be in the range");
    check_refused(option, "--current 12", "should be in the range");
}

///
/// @brief Verifies that a negative number is read as a plain value and not as an option, and is accepted as the value
///        of an option.
///
ECF_TEST_CASE(negative_plain_values_are_not_options) {
    Repeat rep(RepeatInteger("N", 0, -10, -1));
    check_changed(rep, "-5", "integer N 0 -10 -1", -5);
    check_changed(rep, "--begin -2 --current -3", "integer N -2 -10 -1", -3);
}

///
/// @brief Verifies that options may be surrounded by white space or separated by new lines, and that --begin=5 and a
///        step too large for an integer are refused.
///
ECF_TEST_CASE(option_strings_at_the_edges_of_the_syntax) {
    Repeat rep(RepeatInteger("N", 0, 10, 1));
    check_refused(rep, "--begin --end 5", "the option --begin expects a value");
    check_refused(rep, "--begin=5", "unknown option '--begin=5'");
    check_refused(rep, "--step 99999999999999999999", "is out of the range of integers");
    check_changed(rep, " --begin 2 --end 8", "integer N 2 8", 2); // leading white space
    check_changed(rep, "--begin 1\n--end 9", "integer N 1 9", 2); // separated by a new line
    check_changed(rep, "\t--current 3\n", "integer N 1 9", 3);
}

///
/// @brief Verifies that --current alone changes an integer repeat with a zero step or an end at the maximum integer
///        without revalidating its range and step.
///
ECF_TEST_CASE(current_option_alone_behaves_as_a_plain_value) {
    // Even on a Repeat that could not be defined today (restored from a checkpoint), --current alone changes the
    // value exactly as the plain value does, without checking the rest of the definition
    {
        Repeat rep(RepeatInteger("N", 10, 0, 0)); // a zero step
        check_changed(rep, "--current 5", "integer N 10 0 0", 5);
        check_changed(rep, "6", "integer N 10 0 0", 6);
    }
    {
        Repeat rep(RepeatInteger("N", 0, std::numeric_limits<int>::max(), 1)); // a completion beyond an int
        check_changed(rep, "--current 5", "integer N 0 2147483647", 5);
    }
}

ECF_TEST_SUITE_END() // options

/*
 * Test Suite: ::repeat_integer
 * ************************************************************ */

ECF_TEST_SUITE(repeat_integer)

///
/// @brief Verifies that changing integer repeat limits preserves or clamps the current value, changing the step rounds
///        it towards the start, and --current sets it directly.
///
ECF_TEST_CASE(each_option_alone) {
    {
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        check_changed(rep, "--begin 3", "integer N 3 10", 3); // the value 0 is clamped to the new begin
    }
    {
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        rep.change("5");
        check_changed(rep, "--end 20", "integer N 0 20", 5); // the value stays
        check_changed(rep, "--end 4", "integer N 0 4", 4);   // the value 5 is clamped to the new end
    }
    {
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        rep.change("7");
        check_changed(rep, "--step 3", "integer N 0 10 3", 6); // the value 7 moves towards the begin, onto the grid
    }
    {
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        check_changed(rep, "--current 9", "integer N 0 10", 9);
    }
}

///
/// @brief Verifies that an explicit --current must lie in the new range and on the new step of an integer repeat, and
///        is refused rather than moved.
///
ECF_TEST_CASE(explicit_current_is_validated_against_the_new_range_and_never_clamped) {
    // The three examples of the task: begin 10 and current 12, with ends 15, 11 and 5
    {
        Repeat rep(RepeatInteger("N", 0, 15, 1));
        check_changed(rep, "--begin 10 --current 12", "integer N 10 15", 12);
    }
    {
        Repeat rep(RepeatInteger("N", 0, 11, 1));
        check_refused(rep, "--begin 10 --current 12", "should be in the range");
    }
    {
        Repeat rep(RepeatInteger("N", 0, 5, 1));
        check_refused(rep, "--begin 10 --current 12", "the end cannot be less than the start");
    }
    {
        // the explicit value must lie on the new grid
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        check_refused(rep, "--step 3 --current 7", "is not in line with the delta/step");
        check_changed(rep, "--step 3 --current 9", "integer N 0 10 3", 9);
    }
}

///
/// @brief Verifies that a change of an integer repeat with a zero step, limits in the wrong order, or a value that is
///        not an integer is refused as a whole.
///
ECF_TEST_CASE(invalid_results_are_refused_and_leave_the_repeat_unchanged) {
    Repeat rep(RepeatInteger("N", 0, 10, 2));
    rep.change("4");
    check_refused(rep, "--step 0", "the step cannot be zero");
    check_refused(rep, "--end -1", "the end cannot be less than the start, when the step is positive");
    check_refused(rep, "--step -1", "the start cannot be less than the end, when the step is negative");
    check_refused(rep, "--begin 20 --current 4", "the end cannot be less than the start");
    check_refused(rep, "--begin abc", "the value of --begin (abc) is not an integer");
    check_refused(rep, "--end 1.5", "the value of --end (1.5) is not an integer");
    check_refused(rep, "--step 2147483648", "the value of --step (2147483648) is out of the range of integers");
    check_refused(rep, "--begin -2147483649", "the value of --begin (-2147483649) is out of the range of integers");
    check_refused(rep,
                  "--begin -99999999999999999999",
                  "the value of --begin (-99999999999999999999) is out of the range of integers");
    check_refused(rep,
                  "--end +99999999999999999999",
                  "the value of --end (+99999999999999999999) is out of the range of integers");
    check_refused(rep, "--end 99999999999999999999x", "the value of --end (99999999999999999999x) is not an integer");
    check_refused(rep, "--current x", "the value of --current (x) is not an integer");
    // one valid option does not save the others
    check_refused(rep, "--end 20 --step 0", "the step cannot be zero");
}

///
/// @brief Verifies that a change of an integer repeat is refused when the value that completes it does not fit in an
///        int, and is accepted exactly at the limit.
///
ECF_TEST_CASE(completion_value_must_fit_an_int) {
    constexpr int max = std::numeric_limits<int>::max();
    constexpr int min = std::numeric_limits<int>::min();

    Repeat rep(RepeatInteger("N", 0, 10, 1));
    check_refused(rep, "--end " + std::to_string(max), "the value completing the Repeat (2147483648)");
    check_refused(
        rep, "--begin -5 --end " + std::to_string(min) + " --step -1", "the value completing the Repeat (-2147483649)");
    // with an end one short of the limit, a step of 1 completes on the limit
    check_changed(rep, "--end " + std::to_string(max - 1), "integer N 0 2147483646", 0);
    // the last value 0 (the only one), completed by a step to the limit
    check_changed(rep, "--step " + std::to_string(max), "integer N 0 2147483646 2147483647", 0);
}

///
/// @brief Verifies that changing the limits or the step of a descending integer repeat moves the current value into the
///        range or towards the new begin.
///
ECF_TEST_CASE(descending_repeat) {
    Repeat rep(RepeatInteger("N", 10, 0, -2));
    check_changed(rep, "--begin 8", "integer N 8 0 -2", 8); // the value 10 is clamped to the new begin
    rep.change("4");
    check_changed(rep, "--end 6", "integer N 8 6 -2", 6);           // the value 4 is clamped to the new end
    check_changed(rep, "--begin 9 --end 0", "integer N 9 0 -2", 7); // 6 lies off the grid of 9: moved to 7
    check_changed(rep, "--step -3", "integer N 9 0 -3", 9); // 7 lies off the grid (9, 6, ...): moved towards the begin
}

///
/// @brief Verifies that a completed integer repeat resumes if its value lies on a step in the new range or --current
///        resets it, and otherwise remains one step past the last reachable value.
///
ECF_TEST_CASE(completed_repeat) {
    {
        // Extending the end brings the value past the end back into the range
        Repeat rep(RepeatInteger("N", 0, 4, 2));
        while (rep.valid()) {
            rep.increment();
        }
        ECF_REQUIRE_EQUAL(rep.value(), 6);
        check_changed(rep, "--end 10", "integer N 0 10 2", 6);
        ECF_CHECK(rep.valid());
    }
    {
        // A change that does not continue the range keeps the Repeat finished, one step past the new last value
        Repeat rep(RepeatInteger("N", 0, 6, 1));
        while (rep.valid()) {
            rep.increment();
        }
        ECF_REQUIRE_EQUAL(rep.value(), 7);
        check_changed(rep, "--begin 2", "integer N 2 6", 7); // 7 is still the completion value
        ECF_CHECK(!rep.valid());
        check_changed(rep, "--step 2", "integer N 2 6 2", 8);
        ECF_CHECK(!rep.valid());
        check_changed(rep, "--end 3", "integer N 2 3 2", 4);
        ECF_CHECK(!rep.valid());
        check_changed(rep, "--end 20 --step 3", "integer N 2 20 3", 23); // 4 lies off the new grid
        ECF_CHECK(!rep.valid());
        check_changed(rep, "--end 30", "integer N 2 30 3", 23); // 23 lies on the grid: the Repeat continues
        ECF_CHECK(rep.valid());
    }
    {
        // An explicit current value restarts a finished Repeat
        Repeat rep(RepeatInteger("N", 0, 4, 2));
        while (rep.valid()) {
            rep.increment();
        }
        check_changed(rep, "--step 1 --current 3", "integer N 0 4", 3);
        ECF_CHECK(rep.valid());
    }
    {
        // A descending Repeat stays finished below its new end
        Repeat rep(RepeatInteger("N", 10, 0, -2));
        while (rep.valid()) {
            rep.increment();
        }
        ECF_REQUIRE_EQUAL(rep.value(), -2);
        check_changed(rep, "--end 3", "integer N 10 3 -2", 2);
        ECF_CHECK(!rep.valid());
    }
}

///
/// @brief Verifies that an integer repeat accepts a step larger than its range, a begin equal to its end, and the
///        smallest integer as step.
///
ECF_TEST_CASE(limits_of_the_range) {
    {
        // a step larger than the range: only the begin runs
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        rep.change("7");
        check_changed(rep, "--step 20", "integer N 0 10 20", 0);
    }
    {
        // begin equal to end, with either sign of the step
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        check_changed(rep, "--begin 5 --end 5", "integer N 5 5", 5);
        check_changed(rep, "--step -1", "integer N 5 5 -1", 5);
    }
    {
        // the smallest step completes on the lower limit of the integers
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        check_changed(rep, "--end 0 --step -2147483648", "integer N 0 0 -2147483648", 0);
    }
}

ECF_TEST_SUITE_END() // repeat_integer

/*
 * Test Suite: ::repeat_date
 * ************************************************************ */

ECF_TEST_SUITE(repeat_date)

///
/// @brief Verifies the effect of each option alone on a date repeat, including the move of the current date back onto a
///        new step of 7 or 14 days.
///
ECF_TEST_CASE(each_option_alone) {
    {
        Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
        check_changed(rep, "--begin 20260201", "date YMD 20260201 20261231 1", 20260201);
    }
    {
        Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
        rep.change("20260315");
        check_changed(rep, "--end 20260630", "date YMD 20260101 20260630 1", 20260315);
        check_changed(rep, "--end 20260301", "date YMD 20260101 20260301 1", 20260301);
    }
    {
        // a change of step across a month: 20260105 is 4 days from the begin, moved back to 0 weeks
        Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
        rep.change("20260105");
        check_changed(rep, "--step 7", "date YMD 20260101 20261231 7", 20260101);
        rep.change("20260205");                                                     // 5 weeks from the begin
        check_changed(rep, "--step 14", "date YMD 20260101 20261231 14", 20260129); // 2 x 14 days
    }
    {
        Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
        check_changed(rep, "--current 20261012", "date YMD 20260101 20261231 1", 20261012);
    }
}

///
/// @brief Verifies that all options can be given together to a date repeat, and that the begin can move past the old
///        end when the end moves too.
///
ECF_TEST_CASE(all_options_together) {
    Repeat rep(RepeatDate("YMD", 20250101, 20251231, 1));
    check_changed(
        rep, "--begin 20260101 --end 20261231 --step 7 --current 20260115", "date YMD 20260101 20261231 7", 20260115);
    // a new begin after the old end is fine when the end moves too
    check_changed(rep, "--end 20271231 --begin 20270101", "date YMD 20270101 20271231 7", 20270101);
}

///
/// @brief Verifies that a change of a date repeat with an invalid date, a zero or wrongly signed step, or a current
///        date out of range or off the step is refused.
///
ECF_TEST_CASE(invalid_results_are_refused_and_leave_the_repeat_unchanged) {
    Repeat rep(RepeatDate("YMD", 20260101, 20261231, 7));
    rep.change("20260115");
    check_refused(rep, "--begin 2026010", "the value of --begin (2026010) is not a valid date");
    check_refused(rep, "--begin 2026010x", "is not an integer");
    check_refused(rep, "--end 20260230", "the value of --end (20260230) is not a valid date");
    check_refused(rep, "--end 20251231", "The end must be greater than the start date");
    check_refused(rep, "--step 0", "the delta cannot be zero");
    check_refused(rep, "--step -1", "The start must be greater than the end date");
    check_refused(rep, "--step x", "the value of --step (x) is not an integer");
    check_refused(rep, "--current 20260116", "is not in line with the delta/step");
    check_refused(rep, "--current 20270101", "should be in the range");
    check_refused(rep, "--current 2026", "is not a valid date");
}

///
/// @brief Verifies that changing the begin or the end of a descending date repeat moves the current date onto the new
///        steps, towards the begin.
///
ECF_TEST_CASE(descending_repeat) {
    Repeat rep(RepeatDate("YMD", 20260131, 20260101, -7)); // 31, 24, 17, 10, 3
    rep.change("20260117");
    check_changed(rep, "--begin 20260130", "date YMD 20260130 20260101 -7", 20260123); // 17 moves to 30 - 7
    // 23 is clamped to the end 25, which lies off the grid (30, 23, ...): moved towards the begin
    check_changed(rep, "--end 20260125", "date YMD 20260130 20260125 -7", 20260130);
}

///
/// @brief Verifies that the generated month, day, day of the week and Julian day of a date repeat are updated when
///        --begin moves the current date.
///
ECF_TEST_CASE(generated_variables_follow_the_change) {
    Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
    rep.update_repeat_genvar();
    rep.change("--begin 20260315");
    ECF_CHECK_EQUAL(rep.find_gen_variable("YMD_MM").value(), "03");
    ECF_CHECK_EQUAL(rep.find_gen_variable("YMD_DD").value(), "15");
    ECF_CHECK_EQUAL(rep.find_gen_variable("YMD_DOW").value(), "0"); // Sunday
    ECF_CHECK_EQUAL(rep.find_gen_variable("YMD_JULIAN").value(),
                    std::to_string(ecf::CalendarDate(20260315).as_julian_day().value()));
}

///
/// @brief Verifies that a date repeat accepts a step larger than its range, and that the current date then moves back
///        to the begin.
///
ECF_TEST_CASE(limits_of_the_range) {
    Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
    rep.change("20260704");
    check_changed(rep, "--step 400", "date YMD 20260101 20261231 400", 20260101); // a step larger than the range
}

///
/// @brief Verifies that a completed date repeat continues when a new end includes its value, and otherwise stays
///        completed one step past the last date.
///
ECF_TEST_CASE(completed_repeat) {
    {
        // extended: the value past the end lies on the grid of the new range, and the Repeat continues
        Repeat rep(RepeatDate("YMD", 20260101, 20260110, 7)); // 1, 8
        rep.update_repeat_genvar();
        while (rep.valid()) {
            rep.increment();
        }
        ECF_REQUIRE_EQUAL(rep.value(), 20260115);
        check_changed(rep, "--end 20260131", "date YMD 20260101 20260131 7", 20260115);
        ECF_CHECK(rep.valid());
        ECF_CHECK_EQUAL(rep.find_gen_variable("YMD_DD").value(), "15");
        ECF_CHECK_EQUAL(rep.find_gen_variable("YMD_DOW").value(), "4"); // Thursday
    }
    {
        // any other change keeps it finished, one step past the new last value
        Repeat rep(RepeatDate("YMD", 20260101, 20260110, 7));
        while (rep.valid()) {
            rep.increment();
        }
        check_changed(rep, "--step 2", "date YMD 20260101 20260110 2", 20260111); // 1, 3, 5, 7, 9
        ECF_CHECK(!rep.valid());
        check_changed(rep, "--end 20260105", "date YMD 20260101 20260105 2", 20260107);
        ECF_CHECK(!rep.valid());
    }
}

ECF_TEST_SUITE_END() // repeat_date

/*
 * Test Suite: ::repeat_datetime
 * ************************************************************ */

ECF_TEST_SUITE(repeat_datetime)

///
/// @brief Verifies the effect of each option alone on a date-time repeat, with a step given as a duration or as a
///        number of hours.
///
ECF_TEST_CASE(each_option_alone) {
    {
        Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
        check_changed(rep,
                      "--begin 20260101T060000",
                      "datetime DT 20260101T060000 20260102T000000 06:00:00",
                      seconds("20260101T060000"));
    }
    {
        Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
        rep.change("20260101T180000");
        check_changed(rep,
                      "--end 20260101T120000",
                      "datetime DT 20260101T000000 20260101T120000 06:00:00",
                      seconds("20260101T120000"));
    }
    {
        Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
        rep.change("20260101T180000");
        check_changed(
            rep, "--step 04:00:00", "datetime DT 20260101T000000 20260102T000000 04:00:00", seconds("20260101T160000"));
        check_changed(rep,
                      "--step 1",
                      "datetime DT 20260101T000000 20260102T000000 01:00:00",
                      seconds("20260101T160000")); // a duration in hours
    }
    {
        Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
        check_changed(rep,
                      "--current 20260101T120000",
                      "datetime DT 20260101T000000 20260102T000000 06:00:00",
                      seconds("20260101T120000"));
    }
}

///
/// @brief Verifies that a change of a date-time repeat with an invalid instant or duration, a zero or wrongly signed
///        step, or a current value out of range or off the step is refused.
///
ECF_TEST_CASE(invalid_results_are_refused_and_leave_the_repeat_unchanged) {
    Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
    check_refused(rep, "--begin garbage", "the value of --begin (garbage) is not a valid date and time");
    check_refused(rep, "--end 20260132T000000", "the value of --end (20260132T000000) is not a valid date and time");
    check_refused(rep, "--step abc", "the value of --step (abc) is not a valid duration");
    check_refused(rep, "--step 00:00:00", "the delta cannot be zero");
    check_refused(rep, "--step -06:00:00", "The start must be greater than the end date+time");
    check_refused(rep, "--end 20251231T000000", "The end must be greater than the start date+time");
    check_refused(rep, "--current 20260101T030000", "is not in line with the delta/step");
    check_refused(rep, "--current 20260103T000000", "should be in the range");
}

///
/// @brief Verifies that changing the begin of a descending date-time repeat moves the current instant onto the new
///        steps, towards the begin.
///
ECF_TEST_CASE(descending_repeat) {
    Repeat rep(RepeatDateTime("DT", "20260102T000000", "20260101T000000", "-06:00:00"));
    rep.change("20260101T120000");
    check_changed(rep,
                  "--begin 20260101T200000",
                  "datetime DT 20260101T200000 20260101T000000 -6:00:00",
                  seconds("20260101T140000")); // 12:00 lies off the grid of 20:00: moved towards the begin
}

///
/// @brief Verifies that a completed date-time repeat stays completed after a change of step, and continues once a new
///        end includes its value.
///
ECF_TEST_CASE(completed_repeat) {
    Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260101T120000", "06:00:00"));
    while (rep.valid()) {
        rep.increment();
    }
    ECF_REQUIRE_EQUAL(rep.value(), seconds("20260101T180000"));
    check_changed(rep,
                  "--step 04:00:00",
                  "datetime DT 20260101T000000 20260101T120000 04:00:00",
                  seconds("20260101T160000")); // stays finished: one step past 12:00
    ECF_CHECK(!rep.valid());
    check_changed(rep,
                  "--end 20260102T000000",
                  "datetime DT 20260101T000000 20260102T000000 04:00:00",
                  seconds("20260101T160000")); // continues: 16:00 lies on the new grid
    ECF_CHECK(rep.valid());
}

///
/// @brief Verifies that the generated date, hour, minute and Julian day variables of a date-time repeat are updated
///        when --begin moves the current instant.
///
ECF_TEST_CASE(generated_variables_follow_the_change) {
    Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
    rep.update_repeat_genvar();
    rep.change("--begin 20260101T013000 --end 20260103T000000");
    ECF_CHECK_EQUAL(rep.find_gen_variable("DT_DATE").value(), "20260101");
    ECF_CHECK_EQUAL(rep.find_gen_variable("DT_HOURS").value(), "01");
    ECF_CHECK_EQUAL(rep.find_gen_variable("DT_MINUTES").value(), "30");
    ECF_CHECK_EQUAL(rep.find_gen_variable("DT_JULIAN").value(),
                    std::to_string(ecf::CalendarDate(20260101).as_julian_day().value()));
}

///
/// @brief Verifies that the sign of a date-time step such as -0:30 applies to the whole duration, so that it is refused
///        for an ascending repeat and accepted for a descending one.
///
ECF_TEST_CASE(sign_of_the_step_applies_to_the_whole_duration) {
    {
        Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
        check_refused(rep, "--step -0:30", "The start must be greater than the end date+time");
    }
    {
        Repeat rep(RepeatDateTime("DT", "20260102T000000", "20260101T000000", "-06:00:00"));
        rep.change("20260101T120000");
        check_changed(
            rep, "--step -0:30", "datetime DT 20260102T000000 20260101T000000 00:-30:00", seconds("20260101T120000"));
        check_changed(rep,
                      "--step 00:-45:00",
                      "datetime DT 20260102T000000 20260101T000000 00:-45:00",
                      seconds("20260101T120000"));
    }
}

///
/// @brief Verifies that a date-time step with excessive minutes, too many fields, a sign after a non-zero field or a
///        missing field is refused with an error giving the expected format.
///
ECF_TEST_CASE(malformed_steps_are_refused) {
    Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "06:00:00"));
    for (const std::string step : {"00:90:00", "01:02:03:04", "01:-30:00", "1:"}) {
        check_refused(
            rep, "--step " + step, "the value of --step (" + step + ") is not a valid duration, expected H[:MM[:SS]]");
    }
}

ECF_TEST_SUITE_END() // repeat_datetime

/*
 * Test Suite: ::repeat_day
 * ************************************************************ */

ECF_TEST_SUITE(repeat_day)

///
/// @brief Verifies that a day repeat accepts only --step, with any integer, refuses the other options, and ignores a
///        plain value.
///
ECF_TEST_CASE(only_the_step_applies) {
    Repeat rep(RepeatDay(1));
    check_changed(rep, "--step 2", "day 2", 2);
    check_refused(rep, "--begin 1", "the option --begin does not apply to repeat day");
    check_refused(rep, "--end 1", "the option --end does not apply to repeat day");
    check_refused(rep, "--current 1", "the option --current does not apply to repeat day");
    check_refused(rep, "--step 3 --current 1", "the option --current does not apply to repeat day");
    check_refused(rep, "--step x", "the value of --step (x) is not an integer");

    check_refused(rep, "--step 3 --step 4", "the option --step is given more than once");

    // any step is accepted, as in a definition file
    check_changed(rep, "--step 0", "day 0", 0);
    check_changed(rep, "--step -1", "day -1", -1);
    check_changed(rep, "--step 2", "day 2", 2);

    // a plain value, empty included, is still ignored
    ECF_CHECK_NO_THROW(rep.change(""));
    ECF_CHECK_NO_THROW(rep.change("5"));
    ECF_CHECK_EQUAL(rep.step(), 2);
}

ECF_TEST_SUITE_END() // repeat_day

/*
 * Test Suite: ::list_based_repeats
 * ************************************************************ */

ECF_TEST_SUITE(list_based_repeats)

///
/// @brief Verifies that a string repeat accepts --current with a member or an index, and that a member named like an
///        option is still selected as a plain value.
///
ECF_TEST_CASE(only_current_is_an_option) {
    Repeat rep(RepeatString("S", {"a", "b", "--begin", "x y", "--currently"}));
    check_changed(rep, "--current b", R"(string S "a" "b" "--begin" "x y" "--currently")", 1);
    check_changed(rep, "--current x y", R"(string S "a" "b" "--begin" "x y" "--currently")", 3); // with a space
    check_changed(rep, "--begin", R"(string S "a" "b" "--begin" "x y" "--currently")", 2);       // a member
    check_changed(rep, "--current a", R"(string S "a" "b" "--begin" "x y" "--currently")", 0);
    check_changed(rep, "--current --begin", R"(string S "a" "b" "--begin" "x y" "--currently")", 2);
    check_changed(rep, "--currently", R"(string S "a" "b" "--begin" "x y" "--currently")", 4);  // not the option
    check_changed(rep, "--current 1", R"(string S "a" "b" "--begin" "x y" "--currently")", 1);  // an index
    check_changed(rep, "--current\ta", R"(string S "a" "b" "--begin" "x y" "--currently")", 0); // after a tab
}

///
/// @brief Verifies that list-based repeats refuse unsupported range options and unknown members, and that string and
///        date list repeats refuse --current without a value.
///
ECF_TEST_CASE(range_options_that_match_no_member_are_refused_clearly) {
    {
        Repeat rep(RepeatString("S", {"a", "b"}));
        check_refused(rep, "--begin 2026", "the option --begin does not apply to repeat string");
        check_refused(rep, "--end", "the option --end does not apply to repeat string");
        check_refused(rep, "--step 1", "the option --step does not apply to repeat string");
        check_refused(rep, "--step\t1", "the option --step does not apply to repeat string");
        check_refused(rep, "--current", "the option --current expects a value");
        check_refused(rep, "--current c", "is not a valid index or member of the string list");
        // a value merely starting with the name of an option is a plain value
        check_refused(rep, "--beginning", "is not a valid index or member of the string list");
        check_refused(rep, "--currently", "is not a valid index or member of the string list");
    }
    {
        Repeat rep(RepeatEnumerated("E", {"a", "b"}));
        check_changed(rep, "--current b", R"(enumerated E "a" "b")", 1);
        check_refused(rep, "--begin 2026", "the option --begin does not apply to repeat enumerated");
        check_refused(rep, "--current c", "is not a valid index or a member of the enumerated list");
    }
    {
        Repeat rep(RepeatDateList("DL", {20260101, 20260102}));
        check_changed(rep, "--current 20260102", R"(datelist DL "20260101" "20260102")", 1);
        check_refused(rep, "--begin 20260101", "the option --begin does not apply to repeat datelist");
        check_refused(rep, "--current 20260103", "is not a valid member of the date list");
        check_refused(rep, "--current", "the option --current expects a value");
    }
    {
        Repeat rep(RepeatDateTimeList(
            "DTL", {ecf::repeat::parse_instant("20260101T000000"), ecf::repeat::parse_instant("20260102T000000")}));
        check_changed(rep, "--current 20260102T000000", R"(datetimelist DTL "20260101T000000" "20260102T000000")", 1);
        check_refused(rep, "--step 1", "the option --step does not apply to repeat datetimelist");
        check_refused(rep, "--current 20260103T000000", "is not a valid member of the datetimelist");
    }
}

///
/// @brief Verifies that white space around the value of --current is ignored for a string repeat, and that --current
///        followed only by white space is refused.
///
ECF_TEST_CASE(white_space_around_the_current_value) {
    Repeat rep(RepeatString("S", {"a", "b", "--current"}));
    check_changed(rep, "--current b ", R"(string S "a" "b" "--current")", 1); // trailing white space
    check_changed(rep, "--current\na", R"(string S "a" "b" "--current")", 0); // a new line
    check_changed(rep, "--current", R"(string S "a" "b" "--current")", 2);    // a member named --current
    check_changed(rep, "--current --current", R"(string S "a" "b" "--current")", 2);

    Repeat other(RepeatString("S", {"a", "b"}));
    check_refused(other, "--current ", "the option --current expects a value");
}

///
/// @brief Verifies that --current selects the enumerated member with the matching numeric text even when that number is
///        outside the index range.
///
ECF_TEST_CASE(members_win_over_indexes) {
    Repeat rep(RepeatEnumerated("E", {"0", "1", "5"}));
    check_changed(rep, "--current 5", R"(enumerated E "0" "1" "5")", 2); // the member 5, not the index
    check_changed(rep, "--current 1", R"(enumerated E "0" "1" "5")", 1);
}

///
/// @brief Verifies that a date list repeat refuses a value that is not one of its dates, and an unknown option as a
///        value that is not an integer.
///
ECF_TEST_CASE(date_lists_refuse_other_values) {
    Repeat rep(RepeatDateList("DL", {20260101, 20260102}));
    check_refused(rep, "--current 2026", "is not a valid member of the date list");
    check_refused(rep, "--foo", "must be convertible to integer");
}

ECF_TEST_SUITE_END() // list_based_repeats

ECF_TEST_SUITE_END() // T_RepeatAlter

ECF_TEST_SUITE_END() // U_Attributes
