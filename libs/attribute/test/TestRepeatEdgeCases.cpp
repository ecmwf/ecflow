// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Pins the behaviour of Repeats at the edges: construction limits, serialisation, the value reported
///        at expiry, and the Repeat wrapper.
///

namespace {

///
/// @brief Saves the Repeat with cereal, and restores it into a new object.
///
Repeat cereal_round_trip(const Repeat& rep) {
    std::string text;
    ecf::save_as_string(text, rep);
    Repeat restored;
    ecf::restore_from_string(text, restored);
    return restored;
}

///
/// @brief Retrieves the message of the exception thrown by the given function, or an empty string.
///
template <typename F>
std::string error_of(F&& f) {
    try {
        f();
    }
    catch (const std::exception& e) {
        return e.what();
    }
    return std::string{};
}

} // namespace

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_RepeatEdgeCases)

/*
 * Test Suite: ::serialisation
 * ************************************************************ */

ECF_TEST_SUITE(serialisation)

///
/// @brief Verifies that date-time, date-time list, integer and day repeats keep their value after being saved and
///        restored, even when it lies outside the range.
///
ECF_TEST_CASE(round_trip_keeps_the_value_of_every_kind) {
    std::vector<Repeat> repeats;

    {
        Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00"));
        rep.set_value(rep.end() + 6 * 3600); // past the end
        repeats.push_back(rep);
    }
    {
        Repeat rep(RepeatDateTime("DT", "20240102T000000", "20240101T000000", "00:-30:00"));
        rep.change("20240101T120000");
        repeats.push_back(rep);
    }
    {
        Repeat rep(RepeatDateTimeList(
            "DTL", {ecf::repeat::parse_instant("20240101T000000"), ecf::repeat::parse_instant("20240102T000000")}));
        rep.set_value(-1); // before the first
        repeats.push_back(rep);
    }
    {
        Repeat rep(RepeatDateTimeList(
            "DTL", {ecf::repeat::parse_instant("20240101T000000"), ecf::repeat::parse_instant("20240102T000000")}));
        rep.set_value(2); // past the last
        repeats.push_back(rep);
    }
    {
        Repeat rep(RepeatInteger("N", 10, 0, -2));
        rep.set_value(-2); // past the end of a descending Repeat
        repeats.push_back(rep);
    }
    repeats.emplace_back(RepeatDay(3));

    for (const auto& rep : repeats) {
        Repeat restored = cereal_round_trip(rep);
        ECF_CHECKM(restored == rep, {"expected a round trip of ", rep.dump(), " but found ", restored.dump()});
        ECF_CHECK_EQUAL(restored.index_or_value(), rep.index_or_value());
    }
}

///
/// @brief Verifies that DT_DATE cannot be found by name after restoring a date-time or date-time list repeat but has
///        the expected value after copying and refreshing the restored repeat.
///
ECF_TEST_CASE(round_trip_of_datetime_loses_the_names_of_the_generated_variables) {
    // The generated variables of a datetime Repeat are named when constructed, from the name of the Repeat, which
    // is still empty in the default constructor used by the deserialisation; a copy names them again
    for (const Repeat& rep : {Repeat(RepeatDateTime("DT", "20240101T000000", "20240102T000000", "06:00:00")),
                              Repeat(RepeatDateTimeList("DT", {ecf::repeat::parse_instant("20240101T000000")}))}) {
        Repeat restored = cereal_round_trip(rep);
        restored.update_repeat_genvar();
        ECF_CHECK(restored.find_gen_variable("DT_DATE").empty());
        ECF_CHECK_EQUAL(restored.find_gen_variable("DT").value(), "20240101T000000");

        Repeat copy(restored);
        copy.update_repeat_genvar();
        ECF_CHECK_EQUAL(copy.find_gen_variable("DT_DATE").value(), "20240101");
    }
}

ECF_TEST_SUITE_END() // serialisation

/*
 * Test Suite: ::expiry
 * ************************************************************ */

ECF_TEST_SUITE(expiry)

///
/// @brief Verifies that the last valid value of an expired integer or date repeat is its end, even when the step never
///        reaches the end.
///
ECF_TEST_CASE(last_valid_value_is_the_end_even_when_off_the_step_grid) {
    {
        Repeat rep(RepeatInteger("N", 1, 6, 2));
        std::vector<long> visited;
        while (rep.valid()) {
            visited.push_back(rep.value());
            rep.increment();
        }
        const std::vector<long> expected{1, 3, 5};
        ECF_CHECK_EQUAL_COLLECTIONS(visited.begin(), visited.end(), expected.begin(), expected.end());
        ECF_CHECK_EQUAL(rep.value(), 7);
        // the last valid value is 6, a value that never ran
        ECF_CHECK_EQUAL(rep.last_valid_value(), 6);
        ECF_CHECK_EQUAL(rep.valueAsString(), "6");
    }
    {
        Repeat rep(RepeatDate("YMD", 20260101, 20260110, 4));
        std::vector<long> visited;
        while (rep.valid()) {
            visited.push_back(rep.value());
            rep.increment();
        }
        const std::vector<long> expected{20260101, 20260105, 20260109};
        ECF_CHECK_EQUAL_COLLECTIONS(visited.begin(), visited.end(), expected.begin(), expected.end());
        ECF_CHECK_EQUAL(rep.value(), 20260113);
        ECF_CHECK_EQUAL(rep.last_valid_value(), 20260110);
    }
}

///
/// @brief Verifies that setting an integer or date repeat to its last value gives its end, still valid, even when the
///        step never reaches the end.
///
ECF_TEST_CASE(set_to_last_value_is_the_end_even_when_off_the_step_grid) {
    {
        Repeat rep(RepeatInteger("N", 0, 10, 3));
        rep.setToLastValue();
        ECF_CHECK_EQUAL(rep.value(), 10);
        ECF_CHECK(rep.valid());
        ECF_CHECK_EQUAL(rep.current_index(), 3);
    }
    {
        Repeat rep(RepeatDate("YMD", 20200101, 20200110, 7));
        rep.setToLastValue();
        ECF_CHECK_EQUAL(rep.value(), 20200110);
        ECF_CHECK(rep.valid());
        ECF_CHECK_EQUAL(rep.current_index(), 1);
    }
}

///
/// @brief Verifies that the generated year, month, day, day of the week and Julian day are marked as invalid when a
///        date or date list repeat expires.
///
ECF_TEST_CASE(generated_variables_of_an_expired_date_repeat_are_invalid) {
    for (Repeat rep : {Repeat(RepeatDate("YMD", 20260101, 20260101, 1)), Repeat(RepeatDateList("YMD", {20260101}))}) {
        rep.update_repeat_genvar();
        ECF_REQUIRE_EQUAL(rep.find_gen_variable("YMD_DOW").value(), "4"); // Thursday

        rep.increment();
        ECF_REQUIRE(!rep.valid());
        rep.update_repeat_genvar();

        for (const std::string name : {"YMD_YYYY", "YMD_MM", "YMD_DD", "YMD_DOW", "YMD_JULIAN"}) {
            ECF_CHECKM(rep.find_gen_variable(name).value() == "<invalid>",
                       {name, " of ", rep.toString(), " is ", rep.find_gen_variable(name).value()});
        }
    }
}

ECF_TEST_SUITE_END() // expiry

/*
 * Test Suite: ::construction
 * ************************************************************ */

ECF_TEST_SUITE(construction)

///
/// @brief Verifies that a date-time repeat with an empty name, an invalid instant or duration, a zero step or a step of
///        the wrong sign cannot be constructed.
///
ECF_TEST_CASE(datetime_construction_errors) {
    const std::string start = "20240101T000000";
    const std::string end   = "20240102T000000";

    ECF_CHECK_THROW(RepeatDateTime("DT", start, end, "00:00:00"), std::runtime_error); // zero step
    ECF_CHECK_THROW(RepeatDateTime("DT", start, end, ""), std::runtime_error);         // not a duration
    ECF_CHECK_THROW(RepeatDateTime("DT", start, end, "abc"), std::runtime_error);
    ECF_CHECK_THROW(RepeatDateTime("", start, end, "01:00:00"), std::runtime_error); // no name
    ECF_CHECK_THROW(RepeatDateTime("DT", "garbage", end, "01:00:00"), std::runtime_error);

    auto ordering = error_of([&]() { RepeatDateTime("DT", end, start, "01:00:00"); });
    ECF_CHECKM(ordering.find("The end must be greater than the start") != std::string::npos, ordering);
    ordering = error_of([&]() { RepeatDateTime("DT", start, end, "-01:00:00"); });
    ECF_CHECKM(ordering.find("The start must be greater than the end") != std::string::npos, ordering);
}

///
/// @brief Verifies that a date-time repeat runs only once when its start equals its end, for either sign of the step,
///        or when the step is larger than the range.
///
ECF_TEST_CASE(datetime_construction_limits) {
    // start equal to end, with either sign of the step
    for (const std::string step : {"01:00:00", "-01:00:00"}) {
        Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240101T000000", step));
        ECF_CHECK(rep.valid());
        rep.increment();
        ECF_CHECK(!rep.valid());
    }

    // a step larger than the range runs once
    Repeat rep(RepeatDateTime("DT", "20240101T000000", "20240101T060000", "24:00:00"));
    ECF_CHECK(rep.valid());
    rep.increment();
    ECF_CHECK(!rep.valid());
    ECF_CHECK_EQUAL(rep.valueAsString(), "20240101T060000");
}

///
/// @brief Verifies that a date-time repeat after the year 2038 is printed and incremented correctly.
///
ECF_TEST_CASE(datetime_beyond_2038) {
    Repeat rep(RepeatDateTime("DT", "20400101T000000", "20400102T000000", "24:00:00"));
    ECF_CHECKM(rep.toString().find("repeat datetime DT 20400101T000000 20400102T000000 24:00:00") != std::string::npos,
               rep.toString());
    ECF_CHECK_EQUAL(rep.valueAsString(), "20400101T000000");
    rep.increment();
    ECF_CHECK(rep.valid());
    ECF_CHECK_EQUAL(rep.valueAsString(), "20400102T000000");
}

///
/// @brief Verifies that the datetime repeats refuse, at creation and when changed, a time or a step outside the range
///        of the saved form, and accept and restore the values at its limits.
///
ECF_TEST_CASE(datetime_that_cannot_be_saved_is_refused) {
    const std::string first = "16770921T001244";
    const std::string last  = "22620411T234716";

    // The value moves one step past the end when the repeat completes, and is saved as well
    const auto check_completes = [](const std::string& start, const std::string& end, const std::string& step) {
        Repeat rep(RepeatDateTime("DT", start, end, step));
        rep.setToLastValue();
        rep.increment();
        ECF_CHECK(!rep.valid());
        const Repeat restored = cereal_round_trip(rep);
        ECF_CHECK(!restored.valid());
        ECF_CHECK_EQUAL(restored.value(), rep.value());
    };
    check_completes("22620410T234716", "22620410T234716", "24:00:00");
    check_completes("16770922T001244", "16770922T001244", "-24:00:00");

    auto error = error_of([&]() { RepeatDateTime("DT", "22620410T234717", "22620410T234717", "24:00:00"); });
    ECF_CHECKM(error.find("the value one step after the end is outside the range") != std::string::npos, error);
    error = error_of([&]() { RepeatDateTime("DT", "16770922T001243", "16770922T001243", "-24:00:00"); });
    ECF_CHECKM(error.find("the value one step after the end is outside the range") != std::string::npos, error);

    ECF_CHECK_THROW(RepeatDateTime("DT", first, last, "00:00:01"), std::runtime_error);
    ECF_CHECK_THROW(RepeatDateTime("DT", last, first, "-00:00:01"), std::runtime_error);
    ECF_CHECK_THROW(RepeatDateTime("DT", "20260101T000000", "99991231T000000", "24:00:00"), std::runtime_error);
    ECF_CHECK_THROW(RepeatDateTime("DT", "20260101T000000", "20260102T000000", "2562048:00:00"), std::runtime_error);

    error = error_of([&]() { RepeatDateTime("DT", "20260101T000000", "20260102T000000", "2562047:47:17"); });
    ECF_CHECKM(error.find("the step is longer than 2562047:47:16") != std::string::npos, error);
    error = error_of([&]() { RepeatDateTimeList("DTL", {ecf::repeat::parse_instant("22620411T234717")}); });
    ECF_CHECKM(error.find("22620411T234717 is outside the range") != std::string::npos, error);

    error = error_of([&]() { RepeatDateTimeList("DTL", {ecf::repeat::parse_instant("16770921T001243")}); });
    ECF_CHECKM(error.find("16770921T001243 is outside the range") != std::string::npos, error);
    ECF_CHECK_NO_THROW(
        RepeatDateTimeList("DTL", {ecf::repeat::parse_instant(first), ecf::repeat::parse_instant(last)}));

    // The start, the end and a negative step, each one a second beyond its limit
    error = error_of([&]() { RepeatDateTime("DT", "16770921T001243", "20260101T000000", "24:00:00"); });
    ECF_CHECKM(error.find("the start is outside the range") != std::string::npos, error);
    error = error_of([&]() { RepeatDateTime("DT", "20260101T000000", "16770921T001243", "-24:00:00"); });
    ECF_CHECKM(error.find("the end is outside the range") != std::string::npos, error);
    error = error_of([&]() { RepeatDateTime("DT", "20260102T000000", "20260101T000000", "-2562047:47:17"); });
    ECF_CHECKM(error.find("the step is longer than 2562047:47:16") != std::string::npos, error);

    // A refused change leaves the repeat as it was
    Repeat rep(RepeatDateTime("DT", "20260101T000000", "20260103T000000", "24:00:00"));
    const std::string before = rep.toString();
    for (const std::string change :
         {"23000101T000000", "--end 23000101T000000", "--end 22620411T234716", "--step 2562047:47:16"}) {
        ECF_CHECK_THROW(rep.change(change), std::runtime_error);
        ECF_CHECK_EQUAL(rep.toString(), before);
    }

    error = error_of([&]() { rep.change("--end 23000101T000000"); });
    ECF_CHECKM(error.find("the end is outside the range") != std::string::npos, error);

    Repeat seconds(RepeatDateTime("DT", "20260101T000000", "20260103T000000", "00:00:01"));
    for (const long value :
         {ecf::repeat::largest_saved_seconds.count() + 1, -ecf::repeat::largest_saved_seconds.count() - 1}) {
        error = error_of([&]() { seconds.changeValue(value); });
        ECF_CHECKM(error.find(std::to_string(value) + " (seconds since 1970) is outside the range") !=
                       std::string::npos,
                   error);
    }
    ECF_CHECK_EQUAL(seconds.valueAsString(), "20260101T000000");
}

///
/// @brief Verifies that the datetime repeats drop the fraction of a second of their times and step, and refuse a step
///        of less than one second.
///
ECF_TEST_CASE(datetime_is_cut_to_whole_seconds) {
    using ecf::Duration;
    const auto start    = ecf::repeat::parse_instant("20260101T000000");
    const auto end      = ecf::repeat::parse_instant("20260103T000000");
    const auto fraction = Duration(std::chrono::microseconds(500000));

    // A step of less than one second is a step of zero
    ECF_CHECK_THROW(RepeatDateTime("DT", start, end, fraction), std::runtime_error);

    const RepeatDateTime rep("DT", start + fraction, end + fraction, Duration(24, 0, 0) + fraction);
    ECF_CHECK(rep == RepeatDateTime("DT", start, end, Duration(24, 0, 0)));

    RepeatDateTime changed("DT", start, end, Duration(24, 0, 0));
    changed.delta(Duration(12, 0, 0) + fraction);
    ECF_CHECK_EQUAL(changed.step_duration(), Duration(12, 0, 0));

    RepeatDateTimeList list("DTL", {start + fraction, end + fraction});
    list.change("20260103T000000");
    ECF_CHECK_EQUAL(list.current_index(), 1);
}

///
/// @brief Verifies that a datetime repeat longer than a count of nanoseconds can hold moves to its last values, and
///        that the value before the first one is the first one.
///
ECF_TEST_CASE(datetime_over_more_than_292_years) {
    // The range is longer than a difference in nanoseconds can hold
    Repeat rep(RepeatDateTime("DT", "17000101T000000", "22000101T000000", "24:00:00"));
    rep.change("21991231T000000");
    ECF_CHECK_EQUAL(rep.valueAsString(), "21991231T000000");
    ECF_CHECK_EQUAL(rep.next_value_as_string(), "22000101T000000");
    rep.change("--step 48:00:00");
    ECF_CHECK_EQUAL(rep.valueAsString(), "21991231T000000");

    // The value before the first one is the first one, also when it is outside the range that can be saved
    const Repeat first(RepeatDateTime("DT", "16770921T001244", "16780101T000000", "24:00:00"));
    ECF_CHECK_EQUAL(first.prev_value_as_string(), "16770921T001244");
}

///
/// @brief Verifies that date and date list repeats enforce leap-day rules and reject dates before 1400, and that date
///        repeats accept dates in 1400 and 9999.
///
ECF_TEST_CASE(date_calendar_limits) {
    // leap days
    ECF_CHECK_NO_THROW(RepeatDate("D", 20240229, 20240301, 1));
    ECF_CHECK_NO_THROW(RepeatDate("D", 20000229, 20000301, 1));
    ECF_CHECK_THROW(RepeatDate("D", 20230229, 20230301, 1), std::runtime_error);
    ECF_CHECK_THROW(RepeatDate("D", 21000229, 21000301, 1), std::runtime_error);

    // the range of years of the calendar
    ECF_CHECK_THROW(RepeatDate("D", 13991231, 14000101, 1), std::runtime_error);
    ECF_CHECK_NO_THROW(RepeatDate("D", 14000101, 14000102, 1));
    ECF_CHECK_NO_THROW(RepeatDate("D", 99991230, 99991231, 1));

    // the same rules apply to the members of a date list
    ECF_CHECK_NO_THROW(RepeatDateList("D", {20240229}));
    ECF_CHECK_THROW(RepeatDateList("D", {20230229}), std::runtime_error);
    ECF_CHECK_THROW(RepeatDateList("D", {13991231}), std::runtime_error);

    // ... and to a change of the value
    Repeat rep(RepeatDate("D", 20230101, 20231231, 1));
    ECF_CHECK_THROW(rep.change("20230229"), std::runtime_error);
    Repeat leap(RepeatDate("D", 20240101, 20241231, 1));
    ECF_CHECK_NO_THROW(leap.change("20240229"));
}

///
/// @brief Verifies that an integer repeat at the limits of int iterates and completes without wrapping around.
///
ECF_TEST_CASE(integer_extremes) {
    constexpr int max = std::numeric_limits<int>::max();
    constexpr int min = std::numeric_limits<int>::min();

    {
        Repeat rep(RepeatInteger("N", 0, max, 1));
        rep.setToLastValue();
        ECF_CHECK_EQUAL(rep.value(), max);
        rep.increment();
        // the value is held as a long, so the increment past the end does not wrap
        ECF_CHECK_EQUAL(rep.value(), static_cast<long>(max) + 1);
        ECF_CHECK(!rep.valid());
        ECF_CHECK_EQUAL(rep.last_valid_value(), max);
    }
    {
        Repeat rep(RepeatInteger("N", min, max, max));
        std::vector<long> visited;
        while (rep.valid()) {
            visited.push_back(rep.value());
            rep.increment();
        }
        const std::vector<long> expected{min, -1, max - 1};
        ECF_CHECK_EQUAL_COLLECTIONS(visited.begin(), visited.end(), expected.begin(), expected.end());
        ECF_CHECK_EQUAL(rep.current_index(), 3);
        ECF_CHECK_EQUAL(rep.next_value_as_string(), std::to_string(max));
    }
}

///
/// @brief Verifies that an integer repeat with a zero step always has the index zero, whatever its value.
///
ECF_TEST_CASE(integer_with_a_zero_step_is_at_index_zero) {
    // A zero step is refused by definition files, --alter and Python, but is still restored from checkpoints
    {
        RepeatInteger rep("N", 0, 10, 0);
        ECF_CHECK_EQUAL(rep.current_index(), 0);
        rep.set_value(4); // as restored from a checkpoint
        ECF_CHECK_EQUAL(rep.value(), 4);
        ECF_CHECK_EQUAL(rep.current_index(), 0);
    }
    {
        Repeat rep(RepeatInteger("N", 10, 0, 0));
        ECF_CHECK_EQUAL(rep.current_index(), 0);
        rep.change("7");
        ECF_CHECK_EQUAL(rep.value(), 7);
        ECF_CHECK_EQUAL(rep.current_index(), 0);
    }
}

///
/// @brief Verifies that date list, enumerated and string repeats select the first matching duplicate, and that a
///        date-time list retains the order of unsorted members.
///
ECF_TEST_CASE(duplicate_and_unsorted_members_are_accepted) {
    {
        Repeat rep(RepeatDateList("D", {20200101, 20200102, 20200101}));
        rep.set_value(1);
        rep.change("20200101");
        ECF_CHECK_EQUAL(rep.index_or_value(), 0); // the first match
    }
    {
        Repeat rep(RepeatEnumerated("E", {"a", "b", "a"}));
        rep.set_value(1);
        rep.change("a");
        ECF_CHECK_EQUAL(rep.index_or_value(), 0);
    }
    {
        Repeat rep(RepeatString("S", {"a", "b", "a"}));
        rep.set_value(1);
        rep.change("a");
        ECF_CHECK_EQUAL(rep.index_or_value(), 0);
    }
    {
        auto later   = ecf::repeat::parse_instant("20240102T000000");
        auto earlier = ecf::repeat::parse_instant("20240101T000000");
        Repeat rep(RepeatDateTimeList("DTL", {later, earlier}));
        // start and end are the first and the last members, in the order given
        ECF_CHECK_EQUAL(rep.start(), ecf::repeat::to_seconds(later));
        ECF_CHECK_EQUAL(rep.end(), ecf::repeat::to_seconds(earlier));
    }
}

///
/// @brief Verifies that repeats of different kinds are never equal, and that a copy equals the original but has neither
///        its change number nor its generated variables.
///
ECF_TEST_CASE(repeat_wrapper_copies_and_compares) {
    {
        Repeat rep(RepeatInteger("N", 0, 10, 1));
        Repeat& alias = rep;
        rep           = alias; // self-assignment
        ECF_CHECK(rep == Repeat(RepeatInteger("N", 0, 10, 1)));
    }
    {
        // the same name and values, but another kind
        ECF_CHECK(!(Repeat(RepeatInteger("X", 0, 1, 1)) == Repeat(RepeatEnumerated("X", {"0", "1"}))));
        ECF_CHECK(!(Repeat(RepeatEnumerated("X", {"0", "1"})) == Repeat(RepeatString("X", {"0", "1"}))));
    }
    {
        Ecf::set_server(true);
        Repeat rep(RepeatDate("YMD", 20260101, 20261231, 1));
        rep.update_repeat_genvar();
        rep.change("20260102");
        Ecf::set_server(false);
        ECF_REQUIRE(rep.state_change_no() > 0);
        ECF_REQUIRE(!rep.find_gen_variable("YMD_YYYY").empty());

        // a copy holds the same Repeat, but neither its change number nor its generated variables
        Repeat copy(rep);
        ECF_CHECK(copy == rep);
        ECF_CHECK_EQUAL(copy.state_change_no(), 0u);
        ECF_CHECK(copy.find_gen_variable("YMD_YYYY").empty());
        copy.update_repeat_genvar();
        ECF_CHECK_EQUAL(copy.find_gen_variable("YMD_YYYY").value(), "2026");
    }
    {
        // a repeat day accepts any step
        ECF_CHECK_EQUAL(Repeat(RepeatDay(0)).step(), 0);
        ECF_CHECK_EQUAL(Repeat(RepeatDay(-1)).step(), -1);
    }
}

ECF_TEST_SUITE_END() // construction

ECF_TEST_SUITE_END() // T_RepeatEdgeCases

ECF_TEST_SUITE_END() // U_Attributes
