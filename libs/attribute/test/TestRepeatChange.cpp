// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Pins the behaviour of changing the current value of each kind of Repeat
///        (Repeat::change and Repeat::changeValue), as used by `--alter change repeat`.
///

namespace {

///
/// @brief Enables the server-side change numbers for the lifetime of the object.
///
/// The change number of a Repeat is only incremented when running as a server.
///
struct ServerScope
{
    ServerScope() { Ecf::set_server(true); }
    ~ServerScope() { Ecf::set_server(false); }
    ServerScope(const ServerScope&)            = delete;
    ServerScope& operator=(const ServerScope&) = delete;
};

///
/// @brief Checks that changing the Repeat to the given value succeeds.
///
/// @param[in,out] rep the Repeat to change
/// @param[in] value the new value, as given to Repeat::change
/// @param[in] expected_index_or_value the expected index_or_value() after the change
/// @param[in] expected_as_string the expected valueAsString() after the change
///
void check_changed(Repeat& rep,
                   const std::string& value,
                   long expected_index_or_value,
                   const std::string& expected_as_string) {
    ServerScope server;
    auto before = rep.state_change_no();

    ECF_REQUIRE_NO_THROW(rep.change(value));

    ECF_CHECK_EQUAL(rep.index_or_value(), expected_index_or_value);
    ECF_CHECK_EQUAL(rep.valueAsString(), expected_as_string);
    ECF_CHECKM(rep.state_change_no() > before, {"expected the change number to increase for ", value});
}

///
/// @brief Checks that changing the Repeat to the given value is refused, and leaves the Repeat unchanged.
///
/// @param[in,out] rep the Repeat to change
/// @param[in] value the new value, as given to Repeat::change
/// @param[in] fragment a fragment expected in the error message
///
void check_refused(Repeat& rep, const std::string& value, const std::string& fragment) {
    ServerScope server;
    auto before_change_no = rep.state_change_no();
    auto before_value     = rep.index_or_value();
    auto before_repeat    = rep.toString();

    std::string error;
    try {
        rep.change(value);
    }
    catch (const std::runtime_error& e) {
        error = e.what();
    }

    ECF_CHECKM(!error.empty(), {"expected change(", value, ") to be refused for ", before_repeat});
    ECF_CHECKM(error.find(fragment) != std::string::npos,
               {"expected '", fragment, "' in the error for change(", value, "), but found: ", error});
    ECF_CHECK_EQUAL(rep.index_or_value(), before_value);
    ECF_CHECK_EQUAL(rep.toString(), before_repeat);
    ECF_CHECK_EQUAL(rep.state_change_no(), before_change_no);
}

///
/// @brief Retrieves the value of a generated variable of the Repeat.
///
std::string gen_value(const Repeat& rep, const std::string& name) {
    const Variable& var = rep.find_gen_variable(name);
    ECF_CHECKM(!var.empty(), {"expected generated variable ", name});
    return var.value();
}

} // namespace

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_RepeatChange)

/*
 * Test Suite: ::repeat_date
 * ************************************************************ */

ECF_TEST_SUITE(repeat_date)

///
/// @brief Verifies that a date repeat, ascending or descending, can be changed to its start, its end or a date on the
///        step in between.
///
ECF_TEST_CASE(change_within_range_and_on_grid_is_accepted) {
    Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
    check_changed(rep, "20150730", 20150730, "20150730"); // end
    check_changed(rep, "20150514", 20150514, "20150514"); // start
    check_changed(rep, "20150604", 20150604, "20150604"); // over a month boundary, 3 steps from start

    Repeat descending(RepeatDate("YMD", 20150730, 20150514, -7));
    check_changed(descending, "20150514", 20150514, "20150514"); // end
    check_changed(descending, "20150730", 20150730, "20150730"); // start
    check_changed(descending, "20150709", 20150709, "20150709"); // 3 steps from start
}

///
/// @brief Verifies that a date repeat with a single date accepts only that date, for either sign of the step, and
///        expires after one increment.
///
ECF_TEST_CASE(change_with_start_equal_to_end) {
    for (int step : {1, -1}) {
        Repeat rep(RepeatDate("YMD", 20200101, 20200101, step));
        check_changed(rep, "20200101", 20200101, "20200101");
        check_refused(rep, "20200102", "should be in the range");
        check_refused(rep, "20191231", "should be in the range");

        rep.increment();
        ECF_CHECK(!rep.valid());
    }
}

///
/// @brief Verifies that changing a date repeat to a text of the wrong length, with a letter, or that is not a calendar
///        date is refused.
///
ECF_TEST_CASE(change_with_malformed_value_is_refused) {
    Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
    check_refused(rep, "", "expected 8 characters");
    check_refused(rep, "2015051", "expected 8 characters");
    check_refused(rep, "201505140", "expected 8 characters");
    check_refused(rep, "2015051x", "is not convertible to an long");
    check_refused(rep, "20150230", "is not valid"); // no 30th of February
    check_refused(rep, "20151301", "is not valid"); // no 13th month
}

///
/// @brief Verifies that changing a date repeat to a date one step before its start or after its end is refused, in
///        either direction.
///
ECF_TEST_CASE(change_outside_range_is_refused) {
    Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
    check_refused(rep, "20150507", "should be in the range"); // one step before start
    check_refused(rep, "20150806", "should be in the range"); // one step after end

    Repeat descending(RepeatDate("YMD", 20150730, 20150514, -7));
    check_refused(descending, "20150806", "should be in the range");
    check_refused(descending, "20150507", "should be in the range");
}

///
/// @brief Verifies that changing a date repeat to a date in the range but off the step is refused, in either direction.
///
ECF_TEST_CASE(change_off_the_step_grid_is_refused) {
    Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
    check_refused(rep, "20150515", "is not in line with the delta/step");
    check_refused(rep, "20150729", "is not in line with the delta/step");

    Repeat descending(RepeatDate("YMD", 20150730, 20150514, -7));
    check_refused(descending, "20150729", "is not in line with the delta/step");
    check_refused(descending, "20150515", "is not in line with the delta/step");
}

///
/// @brief Verifies that set_value accepts dates off the step or beyond the end, and that a date beyond the end makes
///        the repeat invalid with the end as its last valid value.
///
ECF_TEST_CASE(set_value_bypasses_validation) {
    Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
    rep.set_value(20150515); // off the grid
    ECF_CHECK_EQUAL(rep.value(), 20150515);
    rep.set_value(20160101); // out of range
    ECF_CHECK_EQUAL(rep.value(), 20160101);
    ECF_CHECK(!rep.valid());
    ECF_CHECK_EQUAL(rep.last_valid_value(), 20150730);
}

///
/// @brief Verifies that changing a date repeat updates its derived variables at once, but the variable with its own
///        name only on update_repeat_genvar.
///
ECF_TEST_CASE(change_updates_generated_variables) {
    Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
    rep.update_repeat_genvar();
    ECF_CHECK_EQUAL(gen_value(rep, "YMD"), "20150514");

    rep.change("20150604");

    ECF_CHECK_EQUAL(gen_value(rep, "YMD_YYYY"), "2015");
    ECF_CHECK_EQUAL(gen_value(rep, "YMD_MM"), "06");
    ECF_CHECK_EQUAL(gen_value(rep, "YMD_DD"), "04");
    ECF_CHECK_EQUAL(gen_value(rep, "YMD_DOW"), "4"); // Thursday
    ECF_CHECK_EQUAL(gen_value(rep, "YMD_JULIAN"), std::to_string(ecf::CalendarDate(20150604).as_julian_day().value()));

    // The variable named after the Repeat is only refreshed by update_repeat_genvar()
    ECF_CHECK_EQUAL(gen_value(rep, "YMD"), "20150514");
    rep.update_repeat_genvar();
    ECF_CHECK_EQUAL(gen_value(rep, "YMD"), "20150604");
}

ECF_TEST_SUITE_END() // repeat_date

/*
 * Test Suite: ::repeat_datetime
 * ************************************************************ */

ECF_TEST_SUITE(repeat_datetime)

///
/// @brief Verifies that a date-time repeat, ascending or descending, can be changed to its start, its end or an instant
///        on the step in between.
///
ECF_TEST_CASE(change_within_range_and_on_grid_is_accepted) {
    auto seconds = [](const char* s) { return ecf::repeat::to_seconds(ecf::repeat::parse_instant(s)); };

    Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));
    check_changed(rep, "20240102T000000", seconds("20240102T000000"), "20240102T000000"); // end
    check_changed(rep, "20240101T000000", seconds("20240101T000000"), "20240101T000000"); // start
    check_changed(rep, "20240101T180000", seconds("20240101T180000"), "20240101T180000");

    Repeat descending(RepeatDateTime("DT", "20240102T000000", "20240101T000000", "-06:00:00"));
    check_changed(descending, "20240101T000000", seconds("20240101T000000"), "20240101T000000"); // end
    check_changed(descending, "20240102T000000", seconds("20240102T000000"), "20240102T000000"); // start
    check_changed(descending, "20240101T060000", seconds("20240101T060000"), "20240101T060000");
}

///
/// @brief Verifies that a date-time repeat with a single instant accepts that instant and refuses the next step.
///
ECF_TEST_CASE(change_with_start_equal_to_end) {
    Repeat rep(RepeatDateTime("DT", "20240101T120000", "20240101T120000", "01:00:00"));
    check_changed(rep,
                  "20240101T120000",
                  ecf::repeat::to_seconds(ecf::repeat::parse_instant("20240101T120000")),
                  "20240101T120000");
    check_refused(rep, "20240101T130000", "should be in the range");
}

///
/// @brief Verifies that changing a date-time repeat to an empty or malformed instant is refused.
///
ECF_TEST_CASE(change_with_malformed_value_is_refused) {
    Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));
    check_refused(rep, "", "is not valid");
    check_refused(rep, "garbage", "is not valid");
}

///
/// @brief Verifies that changing a date-time repeat to an instant one step before its start or after its end is
///        refused, in either direction.
///
ECF_TEST_CASE(change_outside_range_is_refused) {
    Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));
    check_refused(rep, "20231231T180000", "should be in the range");
    check_refused(rep, "20240102T060000", "should be in the range");

    Repeat descending(RepeatDateTime("DT", "20240102T000000", "20240101T000000", "-06:00:00"));
    check_refused(descending, "20240102T060000", "should be in the range");
    check_refused(descending, "20231231T180000", "should be in the range");
}

///
/// @brief Verifies that changing a date-time repeat to an instant in the range but off the step is refused, in either
///        direction.
///
ECF_TEST_CASE(change_off_the_step_grid_is_refused) {
    Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));
    check_refused(rep, "20240101T030000", "is not in line with the delta/step");
    check_refused(rep, "20240101T000001", "is not in line with the delta/step");

    Repeat descending(RepeatDateTime("DT", "20240102T000000", "20240101T000000", "-06:00:00"));
    check_refused(descending, "20240101T210000", "is not in line with the delta/step");
}

///
/// @brief Verifies that changing a date-time repeat updates its derived variables at once, but the variable with its
///        own name only on update_repeat_genvar.
///
ECF_TEST_CASE(change_updates_generated_variables) {
    Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));
    rep.update_repeat_genvar();

    rep.change("20240101T180000");

    ECF_CHECK_EQUAL(gen_value(rep, "DT_DATE"), "20240101");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_YYYY"), "2024");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_MM"), "01");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_DD"), "01");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_JULIAN"), std::to_string(ecf::CalendarDate(20240101).as_julian_day().value()));
    ECF_CHECK_EQUAL(gen_value(rep, "DT_TIME"), "180000");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_HOURS"), "18");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_MINUTES"), "00");
    ECF_CHECK_EQUAL(gen_value(rep, "DT_SECONDS"), "00");

    // The variable named after the Repeat is only refreshed by update_repeat_genvar()
    ECF_CHECK_EQUAL(gen_value(rep, "DT"), "20240101T000000");
    rep.update_repeat_genvar();
    ECF_CHECK_EQUAL(gen_value(rep, "DT"), "20240101T180000");
}

ECF_TEST_SUITE_END() // repeat_datetime

/*
 * Test Suite: ::repeat_datelist
 * ************************************************************ */

ECF_TEST_SUITE(repeat_datelist)

///
/// @brief Verifies that a date list repeat can be changed to any of its dates, and then has the index of that date.
///
ECF_TEST_CASE(change_to_a_member_is_accepted) {
    Repeat rep(RepeatDateList("DL", {20240101, 20240215, 20240301}));
    check_changed(rep, "20240301", 2, "20240301"); // last
    check_changed(rep, "20240101", 0, "20240101"); // first
    check_changed(rep, "20240215", 1, "20240215");
}

///
/// @brief Verifies that a date list repeat refuses an empty text, a text that is not a number, a date not in the list
///        and an index.
///
ECF_TEST_CASE(change_to_a_non_member_is_refused) {
    Repeat rep(RepeatDateList("DL", {20240101, 20240215, 20240301}));
    check_refused(rep, "", "must be convertible to integer");
    check_refused(rep, "abc", "must be convertible to integer");
    check_refused(rep, "20240102", "is not a valid member of the date list");
    check_refused(rep, "1", "is not a valid member of the date list"); // an index is not a member
}

///
/// @brief Verifies that changeValue selects a date of a date list repeat by index, and that an index out of range is
///        refused and leaves the value unchanged.
///
ECF_TEST_CASE(change_value_by_index) {
    Repeat rep(RepeatDateList("DL", {20240101, 20240215, 20240301}));
    rep.changeValue(2);
    ECF_CHECK_EQUAL(rep.index_or_value(), 2);
    ECF_CHECK_THROW(rep.changeValue(3), std::runtime_error);
    ECF_CHECK_THROW(rep.changeValue(-1), std::runtime_error);
    ECF_CHECK_EQUAL(rep.index_or_value(), 2);
}

///
/// @brief Verifies that changing a date list repeat updates its generated year, month, day, day of the week and Julian
///        day.
///
ECF_TEST_CASE(change_updates_generated_variables) {
    Repeat rep(RepeatDateList("DL", {20240101, 20240215, 20240301}));
    rep.update_repeat_genvar();

    rep.change("20240215");

    ECF_CHECK_EQUAL(gen_value(rep, "DL_YYYY"), "2024");
    ECF_CHECK_EQUAL(gen_value(rep, "DL_MM"), "02");
    ECF_CHECK_EQUAL(gen_value(rep, "DL_DD"), "15");
    ECF_CHECK_EQUAL(gen_value(rep, "DL_DOW"), "4"); // Thursday
    ECF_CHECK_EQUAL(gen_value(rep, "DL_JULIAN"), std::to_string(ecf::CalendarDate(20240215).as_julian_day().value()));
}

ECF_TEST_SUITE_END() // repeat_datelist

/*
 * Test Suite: ::repeat_datetimelist
 * ************************************************************ */

ECF_TEST_SUITE(repeat_datetimelist)

///
/// @brief Verifies that a date-time list repeat can be changed to its first and last members, and then has the index of
///        that member.
///
ECF_TEST_CASE(change_to_a_member_is_accepted) {
    Repeat rep(RepeatDateTimeList("DTL",
                                  {ecf::repeat::parse_instant("20240101T000000"),
                                   ecf::repeat::parse_instant("20240102T120000"),
                                   ecf::repeat::parse_instant("20240103T060000")}));
    check_changed(rep, "20240103T060000", 2, "20240103T060000"); // last
    check_changed(rep, "20240101T000000", 0, "20240101T000000"); // first
}

///
/// @brief Verifies that a date-time list repeat refuses a malformed instant, an index and an instant that is not in the
///        list.
///
ECF_TEST_CASE(change_to_a_non_member_is_refused) {
    Repeat rep(RepeatDateTimeList(
        "DTL", {ecf::repeat::parse_instant("20240101T000000"), ecf::repeat::parse_instant("20240102T120000")}));
    check_refused(rep, "garbage", "is not a valid datetime");
    check_refused(rep, "1", "is not a valid datetime"); // an index is not a member
    check_refused(rep, "20240101T000001", "is not a valid member of the datetimelist");
}

ECF_TEST_SUITE_END() // repeat_datetimelist

/*
 * Test Suite: ::repeat_integer
 * ************************************************************ */

ECF_TEST_SUITE(repeat_integer)

///
/// @brief Verifies that an integer repeat, ascending or descending, can be changed to its start, its end or a value on
///        the step in between.
///
ECF_TEST_CASE(change_within_range_is_accepted) {
    Repeat rep(RepeatInteger("N", 0, 10, 2));
    check_changed(rep, "10", 10, "10"); // end
    check_changed(rep, "0", 0, "0");    // start
    check_changed(rep, "4", 4, "4");

    Repeat descending(RepeatInteger("N", 10, 0, -2));
    check_changed(descending, "0", 0, "0");    // end
    check_changed(descending, "10", 10, "10"); // start
    check_changed(descending, "6", 6, "6");
}

///
/// @brief Verifies that changing an integer repeat to a value off the step counted from its start is refused, even when
///        that value is the end.
///
ECF_TEST_CASE(change_off_the_step_grid_is_refused) {
    // As for date and datetime, the value must lie on the step grid anchored at the start
    Repeat rep(RepeatInteger("N", 0, 10, 3));
    check_refused(rep, "4", "is not in line with the delta/step");
    check_refused(rep, "10", "is not in line with the delta/step"); // the end, off the grid
    check_changed(rep, "9", 9, "9");

    Repeat descending(RepeatInteger("N", 10, 0, -2));
    check_refused(descending, "5", "is not in line with the delta/step");
    check_changed(descending, "4", 4, "4");
}

///
/// @brief Verifies that an integer repeat with a single value accepts only that value, for either sign of the step.
///
ECF_TEST_CASE(change_with_start_equal_to_end) {
    for (int step : {1, -1}) {
        Repeat rep(RepeatInteger("N", 5, 5, step));
        check_changed(rep, "5", 5, "5");
        check_refused(rep, "6", "should be in the range");
        check_refused(rep, "4", "should be in the range");
    }
}

///
/// @brief Verifies that changing an integer repeat to an empty text, a word or a decimal number is refused.
///
ECF_TEST_CASE(change_with_malformed_value_is_refused) {
    Repeat rep(RepeatInteger("N", 0, 10, 2));
    check_refused(rep, "", "is not convertible to an long");
    check_refused(rep, "abc", "is not convertible to an long");
    check_refused(rep, "1.5", "is not convertible to an long");
}

///
/// @brief Verifies that changing an integer repeat to a value one step before its start or after its end is refused, in
///        either direction.
///
ECF_TEST_CASE(change_outside_range_is_refused) {
    Repeat rep(RepeatInteger("N", 0, 10, 2));
    check_refused(rep, "-2", "should be in the range");
    check_refused(rep, "12", "should be in the range");

    Repeat descending(RepeatInteger("N", 10, 0, -2));
    check_refused(descending, "12", "should be in the range");
    check_refused(descending, "-2", "should be in the range");
}

///
/// @brief Verifies that a descending integer repeat visits every value from start to end, completes one step past the
///        end, and returns to the start on reset.
///
ECF_TEST_CASE(descending_iterates_to_completion) {
    Repeat rep(RepeatInteger("N", 10, 1, -1));
    std::vector<long> visited;
    while (rep.valid()) {
        visited.push_back(rep.value());
        rep.increment();
    }

    const std::vector<long> expected{10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
    ECF_CHECK_EQUAL_COLLECTIONS(visited.begin(), visited.end(), expected.begin(), expected.end());
    ECF_CHECK_EQUAL(rep.value(), 0);
    ECF_CHECK_EQUAL(rep.last_valid_value(), 1);

    rep.reset();
    ECF_CHECK_EQUAL(rep.value(), 10);
}

///
/// @brief Verifies that an integer repeat whose step has the wrong sign for its limits can be constructed, but is
///        complete from the start and refuses any value.
///
ECF_TEST_CASE(inconsistent_ordering_is_accepted_at_construction) {
    // The sign of the step disagrees with the order of start and end:
    // the Repeat is complete from the start, and no value is accepted
    {
        Repeat rep(RepeatInteger("N", 0, 10, -1));
        ECF_CHECK(!rep.valid());
        check_refused(rep, "0", "should be in the range");
        check_refused(rep, "5", "should be in the range");
    }
    {
        Repeat rep(RepeatInteger("N", 10, 0, 1));
        ECF_CHECK(!rep.valid());
        check_refused(rep, "10", "should be in the range");
        check_refused(rep, "5", "should be in the range");
    }
}

///
/// @brief Verifies that a zero-step integer repeat is initially complete when the start is below the end, while a
///        descending repeat remains valid at its start through repeated increments.
///
ECF_TEST_CASE(zero_step_is_accepted_at_construction) {
    {
        // start < end: complete from the start
        Repeat rep(RepeatInteger("N", 0, 10, 0));
        ECF_CHECK(!rep.valid());
    }
    {
        // start >= end: never completes
        Repeat rep(RepeatInteger("N", 10, 0, 0));
        for (int i = 0; i < 5; ++i) {
            ECF_CHECK(rep.valid());
            rep.increment();
        }
        ECF_CHECK_EQUAL(rep.value(), 10);
    }
}

///
/// @brief Verifies that an integer repeat with a zero step accepts a value within its range and refuses one outside it.
///
ECF_TEST_CASE(zero_step_defines_no_step_grid) {
    // A Repeat with a zero step (only possible when restored from a checkpoint) accepts any value in its range
    Repeat rep(RepeatInteger("N", 10, 0, 0));
    check_changed(rep, "5", 5, "5");
    check_refused(rep, "11", "should be in the range");
}

///
/// @brief Verifies that validate refuses an integer repeat with a zero step or a step of the wrong sign, with a clear
///        error, and accepts consistent repeats.
///
ECF_TEST_CASE(validate_refuses_zero_step_and_inconsistent_ordering) {
    auto error_of = [](int start, int end, int delta) -> std::string {
        try {
            RepeatInteger::validate("N", start, end, delta);
        }
        catch (const std::runtime_error& e) {
            return e.what();
        }
        return std::string{};
    };

    ECF_CHECK_EQUAL(error_of(0, 10, 0), "Invalid Repeat integer: the step cannot be zero: repeat integer N 0 10 0");
    ECF_CHECK_EQUAL(error_of(5, 5, 0), "Invalid Repeat integer: the step cannot be zero: repeat integer N 5 5 0");
    ECF_CHECK_EQUAL(error_of(10, 0, 1),
                    "Invalid Repeat integer: the end cannot be less than the start, when the step is positive: "
                    "repeat integer N 10 0 1");
    ECF_CHECK_EQUAL(error_of(0, 10, -1),
                    "Invalid Repeat integer: the start cannot be less than the end, when the step is negative: "
                    "repeat integer N 0 10 -1");

    ECF_CHECK_EQUAL(error_of(0, 10, 2), "");
    ECF_CHECK_EQUAL(error_of(10, 0, -2), "");
    ECF_CHECK_EQUAL(error_of(5, 5, 1), "");
    ECF_CHECK_EQUAL(error_of(5, 5, -1), "");

    // The Repeat checks itself the same way; the other kinds, always consistent, have nothing to check
    ECF_CHECK_THROW(Repeat(RepeatInteger("N", 10, 0, 1)).validate(), std::runtime_error);
    ECF_CHECK_NO_THROW(Repeat(RepeatInteger("N", 0, 10, 1)).validate());
    ECF_CHECK_NO_THROW(Repeat(RepeatDate("YMD", 20260101, 20261231, 1)).validate());
    ECF_CHECK_NO_THROW(Repeat().validate());
}

///
/// @brief Verifies that set_value accepts an integer beyond the end, making the repeat invalid with the end as its last
///        valid value.
///
ECF_TEST_CASE(set_value_bypasses_validation) {
    Repeat rep(RepeatInteger("N", 0, 10, 2));
    rep.set_value(11);
    ECF_CHECK_EQUAL(rep.value(), 11);
    ECF_CHECK(!rep.valid());
    ECF_CHECK_EQUAL(rep.last_valid_value(), 10);
}

///
/// @brief Verifies that changing an integer repeat updates its generated variable only when update_repeat_genvar is
///        called.
///
ECF_TEST_CASE(change_does_not_refresh_the_generated_variable) {
    Repeat rep(RepeatInteger("N", 0, 10, 2));
    rep.update_repeat_genvar();
    rep.change("4");

    ECF_CHECK_EQUAL(gen_value(rep, "N"), "0");
    rep.update_repeat_genvar();
    ECF_CHECK_EQUAL(gen_value(rep, "N"), "4");
}

ECF_TEST_SUITE_END() // repeat_integer

/*
 * Test Suite: ::repeat_enumerated
 * ************************************************************ */

ECF_TEST_SUITE(repeat_enumerated)

///
/// @brief Verifies that an enumerated repeat can be changed to a member by its name or by its index.
///
ECF_TEST_CASE(change_by_name_or_index_is_accepted) {
    Repeat rep(RepeatEnumerated("E", {"a", "b", "c"}));
    check_changed(rep, "c", 2, "c"); // last, by name
    check_changed(rep, "a", 0, "a"); // first, by name
    check_changed(rep, "1", 1, "b"); // by index
    check_changed(rep, "2", 2, "c"); // last, by index
    check_changed(rep, "0", 0, "a"); // first, by index
}

///
/// @brief Verifies that a number given to an enumerated repeat selects the member with that text, and is used as an
///        index only when there is no such member.
///
ECF_TEST_CASE(change_prefers_a_member_over_an_index) {
    Repeat rep(RepeatEnumerated("E", {"10", "20", "1"}));
    check_changed(rep, "1", 2, "1"); // the member "1", not the index 1
    ECF_CHECK_EQUAL(rep.value(), 1);
    check_changed(rep, "0", 0, "10"); // no member "0": the index 0
    ECF_CHECK_EQUAL(rep.value(), 10);
}

///
/// @brief Verifies that an enumerated repeat refuses an unknown name, an empty text and an index out of range.
///
ECF_TEST_CASE(change_to_unknown_name_or_index_is_refused) {
    Repeat rep(RepeatEnumerated("E", {"a", "b", "c"}));
    check_refused(rep, "z", "is not a valid index or a member of the enumerated list");
    check_refused(rep, "", "is not a valid index or a member of the enumerated list");
    check_refused(rep, "3", "is not a valid index");
    check_refused(rep, "-1", "is not a valid index");
}

ECF_TEST_SUITE_END() // repeat_enumerated

/*
 * Test Suite: ::repeat_string
 * ************************************************************ */

ECF_TEST_SUITE(repeat_string)

///
/// @brief Verifies that a string repeat can be changed to a string by its text or by its index.
///
ECF_TEST_CASE(change_by_name_or_index_is_accepted) {
    Repeat rep(RepeatString("S", {"a", "b", "c"}));
    check_changed(rep, "c", 2, "c"); // last, by name
    check_changed(rep, "a", 0, "a"); // first, by name
    check_changed(rep, "1", 1, "b"); // by index
    check_changed(rep, "2", 2, "c"); // last, by index
    check_changed(rep, "0", 0, "a"); // first, by index
}

///
/// @brief Verifies that a number given to a string repeat selects the string with that text, and is used as an index
///        only when there is no such string.
///
ECF_TEST_CASE(change_prefers_a_member_over_an_index) {
    Repeat rep(RepeatString("S", {"x", "y", "0"}));
    check_changed(rep, "0", 2, "0"); // the member "0", not the index 0
    check_changed(rep, "1", 1, "y"); // no member "1": the index 1
}

///
/// @brief Verifies that a string repeat refuses an unknown string, an empty text and an index out of range.
///
ECF_TEST_CASE(change_to_unknown_name_or_index_is_refused) {
    Repeat rep(RepeatString("S", {"a", "b", "c"}));
    check_refused(rep, "z", "is not a valid index or member of the string list");
    check_refused(rep, "", "is not a valid index or member of the string list");
    check_refused(rep, "3", "is not a valid index");
    check_refused(rep, "-1", "is not a valid index");
}

ECF_TEST_SUITE_END() // repeat_string

/*
 * Test Suite: ::repeat_day
 * ************************************************************ */

ECF_TEST_SUITE(repeat_day)

///
/// @brief Verifies that a day repeat ignores plain text and numeric changes without an error and retains its step,
///        value, validity and change number.
///
ECF_TEST_CASE(change_is_ignored) {
    ServerScope server;
    Repeat rep(RepeatDay(2));
    auto before = rep.state_change_no();

    ECF_CHECK_NO_THROW(rep.change("5"));
    ECF_CHECK_NO_THROW(rep.change("garbage"));
    ECF_CHECK_NO_THROW(rep.changeValue(5));

    ECF_CHECK_EQUAL(rep.step(), 2);
    ECF_CHECK_EQUAL(rep.value(), 2);
    ECF_CHECK(rep.valid());
    ECF_CHECK_EQUAL(rep.state_change_no(), before);
}

ECF_TEST_SUITE_END() // repeat_day

ECF_TEST_SUITE_END() // T_RepeatChange

ECF_TEST_SUITE_END() // U_Attributes
