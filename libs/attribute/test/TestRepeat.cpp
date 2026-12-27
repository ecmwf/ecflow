// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>

#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

static const std::vector<std::string> stringList = {std::string("a"), std::string("b"), std::string("c")};

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_Repeat)

/*
 * Test Suite: ::test_repeat
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat)

///
/// @brief Verifies that a default-constructed repeat is empty, has no name, and equals another default-constructed
///        repeat.
///
ECF_TEST_CASE(invariants) {
    // Test the invariant that non-empty repeat must have a name
    Repeat empty;
    Repeat empty2;
    ECF_CHECKM(empty.empty(), "Construction");
    ECF_CHECKM(empty.name().empty(), "Construction");
    ECF_CHECKM(empty == empty2, "Equality failed");
}

///
/// @brief Verifies that an empty repeat is invalid and has the value zero, and that incrementing, changing or resetting
///        it has no effect.
///
ECF_TEST_CASE(construction) {
    Repeat empty;

    Repeat another(empty);
    ECF_CHECKM(another == empty, "Copy construction failed");

    ECF_CHECKM(empty.name() == std::string(), " empty  failed");
    ECF_CHECKM(empty.valid() == false, " empty  failed");
    ECF_CHECKM(empty.value() == 0, " empty  failed");
    empty.setToLastValue();
    ECF_CHECKM(empty.valueAsString() == std::string(), " empty  failed");
    empty.reset();
    empty.increment();
    empty.change("fred");
    ECF_CHECKM(empty.valueAsString() == std::string(), " empty  failed");
    empty.changeValue(10);
    ECF_CHECKM(empty.valueAsString() == std::string(), " empty  failed");
    ECF_CHECKM(empty.isInfinite() == false, " empty  failed");
    ECF_CHECKM(empty.toString() == std::string(), " empty  failed");
    ECF_CHECKM(empty.state_change_no() == 0, " empty  failed");
}

///
/// @brief Verifies that the Repeat wrapper returns the index and typed value of the wrapped date, integer, string or
///        day repeat, and zero and empty text when empty.
///
ECF_TEST_CASE(current_index_current_value_delegates_to_concrete_type) {
    using namespace ecf::repeat;

    // Repeat is a type-erasing wrapper; current_index / current_value must
    // delegate correctly to each wrapped type.
    {
        // RepeatDate: index increments with Julian-day arithmetic
        Repeat r{RepeatDate("YMD", 20241129, 20241207, 3)};
        ECF_CHECK_EQUAL(r.current_index(), 0L);
        ECF_CHECK_EQUAL(r.current_value(), "20241129");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(value.has_value() && value.value() == 20241129);
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(!value.has_value());
        }
        r.increment();
        ECF_CHECK_EQUAL(r.current_index(), 1L);
        ECF_CHECK_EQUAL(r.current_value(), "20241202");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(value.has_value() && value.value() == 20241202);
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(!value.has_value());
        }
    }
    {
        // RepeatInteger
        Repeat r{RepeatInteger("N", 0, 4, 2)};
        ECF_CHECK_EQUAL(r.current_index(), 0L);
        ECF_CHECK_EQUAL(r.current_value(), "0");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(value.has_value() && value.value() == 0);
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(!value.has_value());
        }
        r.increment();
        ECF_CHECK_EQUAL(r.current_index(), 1L);
        ECF_CHECK_EQUAL(r.current_value(), "2");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(value.has_value() && value.value() == 2);
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(!value.has_value());
        }
    }
    {
        // RepeatString
        using namespace std::string_literals;
        Repeat r{RepeatString("S", {"x"s, "y"s})};
        ECF_CHECK_EQUAL(r.current_index(), 0L);
        ECF_CHECK_EQUAL(r.current_value(), "x");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(!value.has_value());
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(value.has_value() && value.value() == "x");
        }
        r.increment();
        ECF_CHECK_EQUAL(r.current_index(), 1L);
        ECF_CHECK_EQUAL(r.current_value(), "y");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(!value.has_value());
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(value.has_value() && value.value() == "y");
        }
    }
    {
        // RepeatDay: index == step
        Repeat r{RepeatDay(5)};
        ECF_CHECK_EQUAL(r.current_index(), 5L);
        ECF_CHECK_EQUAL(r.current_value(), "5");
        {
            auto value = current_value_as<int>(r);
            ECF_CHECK(value.has_value() && value.value() == 5);
        }
        {
            auto value = current_value_as<std::string>(r);
            ECF_CHECK(!value.has_value());
        }
    }
    {
        // Empty Repeat: returns 0 / ""
        Repeat empty;
        ECF_CHECK_EQUAL(empty.current_index(), 0L);
        ECF_CHECK_EQUAL(empty.current_value(), "");
    }
}

ECF_TEST_SUITE_END() // test_repeat

/*
 * Test Suite: ::test_repeat_datelist
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_datelist)

///
/// @brief Verifies that a date list repeat gives its name, limits, neighbouring values and copies, keeps unsorted dates
///        in order, and becomes invalid with value zero past the last date.
///
ECF_TEST_CASE(invariants) {
    {
        Repeat rep(RepeatDateList("YMD", {20190929, 20190131}));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "YMD", "name not as expected");
        ECF_CHECKM(rep.start() == 20190929, "Start should be 20190929");
        ECF_CHECKM(rep.end() == 20190131, "end should be 20190131");
        ECF_CHECKM(rep.step() == 1, "step should be 1");
        ECF_CHECKM(rep.value() == 20190929, "value should be 20190929");
        ECF_CHECKM(rep.last_valid_value() == 20190929, "last_valid_value should be 20190929");
        ECF_CHECKM(rep.valueAsString() == "20190929", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "20190131", "not as expected");
        ECF_CHECKM(rep.prev_value_as_string() == "20190929", "not as expected");
        ECF_CHECKM(rep.last_valid_value_minus(1) == 20190928,
                   {"expected 20190928 but found ", rep.last_valid_value_minus(1)});
        ECF_CHECKM(rep.last_valid_value_plus(1) == 20190930,
                   {"expected 20190930 but found ", rep.last_valid_value_minus(1)});
        ECF_CHECKM(rep.last_valid_value_plus(2) == 20191001,
                   {"expected 20191001 but found ", rep.last_valid_value_minus(1)});

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "YMD", "not as expected");
        ECF_CHECKM(cloned.start() == 20190929, "not as expected");
        ECF_CHECKM(cloned.end() == 20190131, "not as expected");
        ECF_CHECKM(cloned.step() == 1, "not as expected");
        ECF_CHECKM(cloned.value() == 20190929, "not as expected");
        ECF_CHECKM(cloned.valueAsString() == "20190929", "not as expected");
        ECF_CHECKM(cloned.last_valid_value() == 20190929, "last_valid_value should be 20190929");
        ECF_CHECKM(cloned.next_value_as_string() == "20190131", "not as expected");
        ECF_CHECKM(cloned.prev_value_as_string() == "20190929", "not as expected");

        RepeatDateList empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 1, "step should be 1");
        ECF_CHECKM(empty.value() == 0, "delta should be 0");
        ECF_CHECKM(empty.name().empty(), "name should be empty");
        ECF_CHECKM(empty.name() == "", "name not as expected");
        ECF_CHECKM(empty.valueAsString() == "0", {"expected 0 but found ", empty.valueAsString()});
        ECF_CHECKM(empty.next_value_as_string() == "0", {"expected 0 but found ", empty.next_value_as_string()});
        ECF_CHECKM(empty.prev_value_as_string() == "0", {"expected 0 but found ", empty.prev_value_as_string()});
    }
    {
        Repeat rep(RepeatDateList("YMD", {20190929, 20190131}));
        ECF_CHECKM(rep.start() == 20190929, "Start should be 20190929");
        ECF_CHECKM(rep.end() == 20190131, "end should be  20190131");
        ECF_CHECKM(rep.step() == 1, "step should be 1");
        ECF_CHECKM(rep.value() == 20190929, "value should be 20190929");
        ECF_CHECKM(rep.last_valid_value() == 20190929, "last valid value should be 20190929");
        rep.increment();
        ECF_CHECKM(rep.valid(), "RepeatDateList should be valid");
        ECF_CHECKM(rep.value() == 20190131, "value should be 20190131 ");
        ECF_CHECKM(rep.last_valid_value() == 20190131, "last_valid_value should be 20190131 ");
        rep.increment();
        ECF_CHECKM(!rep.valid(), "RepeatDateList should not be valid");
        ECF_CHECKM(rep.value() == 0, {"expected 0 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20190131, {"expected 20190131 but found ", rep.last_valid_value()});
    }
}

///
/// @brief Verifies that a date list repeat generates its value, year, month, day, day of the week and Julian day, also
///        across a year, and marks the year as invalid once expired.
///
ECF_TEST_CASE(generated_variables) {
    struct expected_value
    {
        std::string YMD;
        std::string YMD_YYYY;
        std::string YMD_MM;
        std::string YMD_DD;
        std::string YMD_DOW;
        std::string YMD_JULIAN;
    };

    // Test generated variables for a single-value RepeatDateList
    {
        Repeat rep(RepeatDateList("YMD", {20090901}));
        ECF_CHECKM(!rep.empty(), "Repeat should not be empty");
        ECF_CHECKM(rep.name() == "YMD", "name not as expected");

        std::vector<expected_value> expected_values = {
            {"20090901",
             "2009",
             "09",
             "01",
             "2",
             ecf::convert_to<std::string>(ecf::CalendarDate(20090901).as_julian_day().value())}};

        for (const auto& expected : expected_values) {
            rep.update_repeat_genvar();
            std::vector<Variable> vec;
            rep.gen_variables(vec);
            // 5 generated (YYYY, MM, DD, DOW, JULIAN) + 1 base (YMD) = 6
            ECF_CHECKM(vec.size() == 6, {"expected 6 generated variables but found ", vec.size()});

            {
                const Variable& var = rep.find_gen_variable("YMD");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD");
                ECF_CHECKM(var.value() == expected.YMD, {"expected YMD ", expected.YMD, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_YYYY");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
                ECF_CHECKM(var.value() == expected.YMD_YYYY,
                           {"expected YYYY ", expected.YMD_YYYY, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_MM");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_MM");
                ECF_CHECKM(var.value() == expected.YMD_MM,
                           {"expected MM ", expected.YMD_MM, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_DD");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DD");
                ECF_CHECKM(var.value() == expected.YMD_DD,
                           {"expected DD ", expected.YMD_DD, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_DOW");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DOW");
                ECF_CHECKM(var.value() == expected.YMD_DOW,
                           {"expected DOW ", expected.YMD_DOW, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_JULIAN");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_JULIAN");
                ECF_CHECKM(var.value() == expected.YMD_JULIAN,
                           {"expected JULIAN ", expected.YMD_JULIAN, " but found ", var.value()});
            }
        }
    }

    // Test generated variables update across increments (crossing year boundary)
    {
        Repeat rep(RepeatDateList("YMD", {20161231, 20170101, 20170201}));

        std::vector<expected_value> expected_values = {
            {"20161231",
             "2016",
             "12",
             "31",
             "6",
             ecf::convert_to<std::string>(ecf::CalendarDate(20161231).as_julian_day().value())},
            {"20170101",
             "2017",
             "01",
             "01",
             "0",
             ecf::convert_to<std::string>(ecf::CalendarDate(20170101).as_julian_day().value())},
            {"20170201",
             "2017",
             "02",
             "01",
             "3",
             ecf::convert_to<std::string>(ecf::CalendarDate(20170201).as_julian_day().value())}};

        for (const auto& expected : expected_values) {
            rep.update_repeat_genvar();
            std::vector<Variable> vec;
            rep.gen_variables(vec);
            ECF_CHECKM(vec.size() == 6, {"expected 6 generated variables but found ", vec.size()});

            {
                const Variable& var = rep.find_gen_variable("YMD");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD");
                ECF_CHECKM(var.value() == expected.YMD, {"expected YMD ", expected.YMD, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_YYYY");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
                ECF_CHECKM(var.value() == expected.YMD_YYYY,
                           {"expected YYYY ", expected.YMD_YYYY, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_MM");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_MM");
                ECF_CHECKM(var.value() == expected.YMD_MM,
                           {"expected MM ", expected.YMD_MM, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_DD");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DD");
                ECF_CHECKM(var.value() == expected.YMD_DD,
                           {"expected DD ", expected.YMD_DD, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_DOW");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DOW");
                ECF_CHECKM(var.value() == expected.YMD_DOW,
                           {"expected DOW ", expected.YMD_DOW, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("YMD_JULIAN");
                ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_JULIAN");
                ECF_CHECKM(var.value() == expected.YMD_JULIAN,
                           {"expected JULIAN ", expected.YMD_JULIAN, " but found ", var.value()});
            }

            rep.increment();
        }
    }

    // Test that generated variables become invalid after expiry
    {
        Repeat rep(RepeatDateList("YMD", {20200101}));
        rep.update_repeat_genvar();

        // Initially valid
        {
            const Variable& var = rep.find_gen_variable("YMD_YYYY");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
            ECF_CHECKM(var.value() == "2020", {"expected '2020' but found ", var.value()});
        }

        rep.increment();
        ECF_CHECKM(!rep.valid(), "RepeatDateList should not be valid after expiry");

        rep.update_repeat_genvar();

        // After expiry, generated variables should be '<invalid>'
        {
            const Variable& var = rep.find_gen_variable("YMD_YYYY");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
            ECF_CHECKM(var.value() == "<invalid>", {"expected '<invalid>' after expiry but found ", var.value()});
        }
    }
}

///
/// @brief Verifies that the index and the integer value of a date list repeat follow each increment through its dates.
///
ECF_TEST_CASE(iterate_over_datelist_current_index_current_value) {
    using namespace ecf::repeat;

    RepeatDateList r("DL", {20100101, 20100201, 20100301});
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "20100101");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100101);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "20100201");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100201);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "20100301");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100301);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
}

ECF_TEST_SUITE_END() // test_repeat_datelist

/*
 * Test Suite: ::test_repeat_datetimelist
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_datetimelist)

///
/// @brief Verifies that a date-time list repeat starts at its first member, that a copy equals the original, and that a
///        default-constructed one is empty.
///
ECF_TEST_CASE(invariants) {
    {
        using ecf::Instant;
        Instant dt0 = ecf::repeat::parse_instant("20240101T000000");
        Instant dt1 = ecf::repeat::parse_instant("20240102T120000");
        Instant dt2 = ecf::repeat::parse_instant("20240103T060000");

        Repeat rep(RepeatDateTimeList("DT", {dt0, dt1, dt2}));
        ECF_CHECKM(!rep.empty(), "Repeat should not be empty");
        ECF_CHECKM(rep.name() == "DT", "name not as expected");
        ECF_CHECKM(rep.step() == 1, "step should be 1");
        ECF_CHECKM(rep.index_or_value() == 0, "index_or_value should be 0");
        ECF_CHECKM(rep.valid(), "RepeatDateTimeList should be valid");
        ECF_CHECKM(rep.valueAsString() == "20240101T000000", {"valueAsString not as expected: ", rep.valueAsString()});

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "DT", "not as expected");
        ECF_CHECKM(cloned.step() == 1, "not as expected");
        ECF_CHECKM(cloned.index_or_value() == 0, "not as expected");
        ECF_CHECKM(cloned.valueAsString() == "20240101T000000", "not as expected");
    }
    {
        RepeatDateTimeList empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 1, "step should be 1");
        ECF_CHECKM(empty.value() == 0, "value should be 0");
        ECF_CHECKM(empty.name().empty(), "name should be empty");
        ECF_CHECKM(empty.valueAsString() == "", {"expected '' but found ", empty.valueAsString()});
    }
}

///
/// @brief Verifies that a date-time list repeat becomes invalid after its last member, and that it can be reset to the
///        first member or set to the last.
///
ECF_TEST_CASE(increment_and_validity) {
    using ecf::Instant;
    Instant dt0 = ecf::repeat::parse_instant("20240101T000000");
    Instant dt1 = ecf::repeat::parse_instant("20240102T120000");

    Repeat rep(RepeatDateTimeList("DT", {dt0, dt1}));
    ECF_CHECKM(rep.valid(), "should be valid");
    ECF_CHECKM(rep.index_or_value() == 0, "index should be 0");
    ECF_CHECKM(rep.valueAsString() == "20240101T000000", "not as expected");

    rep.increment();
    ECF_CHECKM(rep.valid(), "should be valid after first increment");
    ECF_CHECKM(rep.index_or_value() == 1, "index should be 1");
    ECF_CHECKM(rep.valueAsString() == "20240102T120000", "not as expected");

    rep.increment();
    ECF_CHECKM(!rep.valid(), "should not be valid after second increment");

    rep.reset();
    ECF_CHECKM(rep.valid(), "should be valid after reset");
    ECF_CHECKM(rep.index_or_value() == 0, "index should be 0 after reset");

    rep.setToLastValue();
    ECF_CHECKM(rep.valid(), "should be valid at last value");
    ECF_CHECKM(rep.index_or_value() == 1, "index should be 1 at last value");
    ECF_CHECKM(rep.valueAsString() == "20240102T120000", "not as expected at last value");
}

///
/// @brief Verifies that a date-time list repeat can be changed to a member by text or by index, and refuses an unknown
///        member or an index out of range.
///
ECF_TEST_CASE(change_and_change_value) {
    using ecf::Instant;
    Instant dt0 = ecf::repeat::parse_instant("20240101T000000");
    Instant dt1 = ecf::repeat::parse_instant("20240102T120000");
    Instant dt2 = ecf::repeat::parse_instant("20240103T060000");

    {
        Repeat rep(RepeatDateTimeList("DT", {dt0, dt1, dt2}));
        rep.change("20240103T060000");
        ECF_CHECKM(rep.index_or_value() == 2, "index should be 2 after change");
        ECF_CHECKM(rep.valueAsString() == "20240103T060000", "not as expected");
    }
    {
        Repeat rep(RepeatDateTimeList("DT", {dt0, dt1, dt2}));
        ECF_CHECK_THROW(rep.change("20240105T000000"), std::runtime_error);
    }
    {
        Repeat rep(RepeatDateTimeList("DT", {dt0, dt1, dt2}));
        rep.changeValue(2);
        ECF_CHECKM(rep.index_or_value() == 2, "index should be 2 after changeValue");
    }
    {
        Repeat rep(RepeatDateTimeList("DT", {dt0, dt1, dt2}));
        ECF_CHECK_THROW(rep.changeValue(3), std::runtime_error);
        ECF_CHECK_THROW(rep.changeValue(-1), std::runtime_error);
    }
}

///
/// @brief Verifies that a date-time list repeat generates ten variables, with the expected date, year, month, day,
///        hours, minutes and seconds.
///
ECF_TEST_CASE(generated_variables) {
    using ecf::Instant;
    Instant dt0 = ecf::repeat::parse_instant("20240315T103045");

    Repeat rep(RepeatDateTimeList("DT", {dt0}));
    rep.update_repeat_genvar();

    std::vector<Variable> vec;
    rep.gen_variables(vec);
    // 9 datetime components + 1 base = 10
    ECF_CHECKM(vec.size() == 10, {"expected 10 generated variables but found ", vec.size()});

    {
        const Variable& var = rep.find_gen_variable("DT");
        ECF_CHECKM(!var.empty(), "Did not find DT");
        ECF_CHECKM(var.value() == "20240315T103045", {"expected '20240315T103045' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_DATE");
        ECF_CHECKM(!var.empty(), "Did not find DT_DATE");
        ECF_CHECKM(var.value() == "20240315", {"expected '20240315' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_YYYY");
        ECF_CHECKM(!var.empty(), "Did not find DT_YYYY");
        ECF_CHECKM(var.value() == "2024", {"expected '2024' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_MM");
        ECF_CHECKM(!var.empty(), "Did not find DT_MM");
        ECF_CHECKM(var.value() == "03", {"expected '03' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_DD");
        ECF_CHECKM(!var.empty(), "Did not find DT_DD");
        ECF_CHECKM(var.value() == "15", {"expected '15' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_HOURS");
        ECF_CHECKM(!var.empty(), "Did not find DT_HOURS");
        ECF_CHECKM(var.value() == "10", {"expected '10' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_MINUTES");
        ECF_CHECKM(!var.empty(), "Did not find DT_MINUTES");
        ECF_CHECKM(var.value() == "30", {"expected '30' but found ", var.value()});
    }
    {
        const Variable& var = rep.find_gen_variable("DT_SECONDS");
        ECF_CHECKM(!var.empty(), "Did not find DT_SECONDS");
        ECF_CHECKM(var.value() == "45", {"expected '45' but found ", var.value()});
    }
}

///
/// @brief Verifies that the index and the text value of a date-time list repeat follow each increment through its
///        members.
///
ECF_TEST_CASE(iterate_over_datetimelist_current_index_current_value) {
    using namespace ecf::repeat;

    RepeatDateTimeList r("DTL",
                         {ecf::repeat::parse_instant("19700101T000000"),
                          ecf::repeat::parse_instant("19700101T120000"),
                          ecf::repeat::parse_instant("19700102T000000")});
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "19700101T000000");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "19700101T000000");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "19700101T120000");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "19700101T120000");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "19700102T000000");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "19700102T000000");
    }
}

ECF_TEST_SUITE_END() // test_repeat_datetimelist

/*
 * Test Suite: ::test_repeat_date
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_date)

///
/// @brief Verifies that a date repeat, ascending or descending, gives its limits, step and neighbouring values, and
///        that a single-date repeat expires after one increment.
///
ECF_TEST_CASE(invariants) {
    {
        Repeat rep(RepeatDate("YMD", 20090916, 20090930, 1));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "YMD", "name not as expected");
        ECF_CHECKM(rep.start() == 20090916, "Start should be 20090916");
        ECF_CHECKM(rep.end() == 20090930, "end should be 20090930");
        ECF_CHECKM(rep.step() == 1, "step should be 1");
        ECF_CHECKM(rep.value() == 20090916, "value should be 20090916");
        ECF_CHECKM(rep.last_valid_value() == 20090916, "last_valid_value should be 20090916");
        ECF_CHECKM(rep.valueAsString() == "20090916", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "20090917", "not as expected");
        ECF_CHECKM(rep.prev_value_as_string() == "20090916", "not as expected");

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "YMD", "not as expected");
        ECF_CHECKM(cloned.start() == 20090916, "not as expected");
        ECF_CHECKM(cloned.end() == 20090930, "not as expected");
        ECF_CHECKM(cloned.step() == 1, "not as expected");
        ECF_CHECKM(cloned.value() == 20090916, "not as expected");
        ECF_CHECKM(cloned.valueAsString() == "20090916", "not as expected");
        ECF_CHECKM(cloned.last_valid_value() == 20090916, "last_valid_value should be 20090916");
        ECF_CHECKM(cloned.next_value_as_string() == "20090917", "not as expected");
        ECF_CHECKM(cloned.prev_value_as_string() == "20090916", "not as expected");

        RepeatDate empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 0, "step should be 0");
        ECF_CHECKM(empty.value() == 0, "delta should be 0");
        ECF_CHECKM(empty.name().empty(), "name should be empty");
        ECF_CHECKM(empty.name() == "", "name not as expected");
        ECF_CHECKM(empty.valueAsString() == "0", {"expected 0 but found ", empty.valueAsString()});
        ECF_CHECKM(empty.next_value_as_string() == "0", {"expected 0 but found ", empty.next_value_as_string()});
        ECF_CHECKM(empty.prev_value_as_string() == "0", {"expected 0 but found ", empty.prev_value_as_string()});
    }
    {
        Repeat rep(RepeatDate("YMD", 20090930, 20090916, -1));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "YMD", "name not as expected");
        ECF_CHECKM(rep.start() == 20090930, "Start should be 20090930");
        ECF_CHECKM(rep.end() == 20090916, "end should be 20090916");
        ECF_CHECKM(rep.step() == -1, "step should be -1");
        ECF_CHECKM(rep.value() == 20090930, "value should be 20090930");
        ECF_CHECKM(rep.last_valid_value() == 20090930, "last_valid_value should be 20090930");
        ECF_CHECKM(rep.valueAsString() == "20090930", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "20090929",
                   {"expected 20090929 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "20090930",
                   {"expected 20090930 but found ", rep.prev_value_as_string()});

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "YMD", "not as expected");
        ECF_CHECKM(cloned.start() == 20090930, "not as expected");
        ECF_CHECKM(cloned.end() == 20090916, "not as expected");
        ECF_CHECKM(cloned.step() == -1, "not as expected");
        ECF_CHECKM(cloned.value() == 20090930, "not as expected");
        ECF_CHECKM(cloned.valueAsString() == "20090930", "not as expected");
        ECF_CHECKM(cloned.last_valid_value() == 20090930, "last_valid_value should be 20090930");
    }
    {
        Repeat rep(RepeatDate("YMD", 20090916, 20090916, 1));
        ECF_CHECKM(rep.start() == 20090916, "Start should be 20090916");
        ECF_CHECKM(rep.end() == 20090916, "end should be 20090916");
        ECF_CHECKM(rep.step() == 1, "step should be 1");
        ECF_CHECKM(rep.value() == 20090916, "value should be 20090916");
        ECF_CHECKM(rep.last_valid_value() == 20090916, "delta should be 20090916");
        rep.increment();
        ECF_CHECKM(!rep.valid(), "RepeatDate should not be valid");
        ECF_CHECKM(rep.value() == 20090917, "value should be 20090917");
        ECF_CHECKM(rep.last_valid_value() == 20090916, "last_valid_value should be 20090916");
    }
    {
        Repeat rep(RepeatDate("YMD", 20090916, 20090916, -1));
        ECF_CHECKM(rep.start() == 20090916, "Start should be 20090916");
        ECF_CHECKM(rep.end() == 20090916, "end should be 20090916");
        ECF_CHECKM(rep.step() == -1, "step should be -1");
        ECF_CHECKM(rep.value() == 20090916, "value should be 20090916");
        ECF_CHECKM(rep.last_valid_value() == 20090916, "last_valid_value should be 20090916");
        rep.increment();
        ECF_CHECKM(!rep.valid(), "RepeatDate should not be valid");
        ECF_CHECKM(rep.value() == 20090915, "value should be 20090915");
        ECF_CHECKM(rep.last_valid_value() == 20090916, "last_valid_value should be 20090916");
    }
}

///
/// @brief Verifies that equal date repeats compare equal, that copies and assignments keep the value, and that a
///        cleared one equals an empty repeat.
///
ECF_TEST_CASE(construction) {
    Repeat empty;
    {
        Repeat l1(RepeatDate("YMD", 20090916, 20090930, 1));
        Repeat l2(RepeatDate("YMD", 20090916, 20090930, 1));
        ECF_CHECKM(!l1.empty(), "Construction failed");
        ECF_CHECKM(!l2.empty(), "Construction failed");
        ECF_CHECKM(l1 == l2, "Equality failed");
        ECF_CHECKM(!(l1 == empty), "Equality failed");

        Repeat l1a(RepeatDate("YMD", 20090930, 20090916, -1));
        Repeat l2a(RepeatDate("YMD", 20090930, 20090916, -1));
        ECF_CHECKM(!l1a.empty(), "Construction failed");
        ECF_CHECKM(!l2a.empty(), "Construction failed");
        ECF_CHECKM(l1a == l2a, "Equality failed");
        ECF_CHECKM(!(l1a == empty), "Equality failed");

        l1.clear();
        l2.clear();

        ECF_CHECKM(l1 == empty, "Clear failed");
        ECF_CHECKM(l2 == empty, "Clear failed");
    }

    {
        Repeat l1(RepeatDate("YMD", 20090916, 20090930, 1));
        Repeat l2;
        l2 = l1;
        ECF_CHECKM(l1 == l2, "Assignment failed");

        l2 = empty;
        ECF_CHECKM(l2 == empty, "Assignment failed");
    }

    {
        Repeat l1(RepeatDate("YMD", 20090916, 20090930, 1));
        Repeat l2 = l1;
        ECF_CHECKM(l1 == l2, "Copy construction failed");
    }
}

///
/// @brief Verifies that a repeat holding a date repeat can be copied and moved, by construction and by assignment, and
///        that the result is not empty.
///
ECF_TEST_CASE(move_semantics) {
    {
        Repeat x;
        ECF_CHECKM(x.empty(), "Construction failed");

        Repeat l1(RepeatDate("YMD", 20090916, 20090930, 1));
        x = l1;
        ECF_CHECKM(!x.empty(), "copy assignment failed");
        ECF_CHECKM(x == l1, "Equality failed, after copy assignment");
        x = std::move(l1);
        ECF_CHECKM(!x.empty(), "move assignment failed");
    }
    {
        Repeat r1(RepeatDate("YMD", 20090916, 20090930, 1));
        Repeat r2 = Repeat(r1); // copy construction
        ECF_CHECKM(!r1.empty(), " copy construction failed");
        ECF_CHECKM(!r2.empty(), " copy construction failed");
        ECF_CHECKM(r1 == r2, "Equality failed, after copy construction");

        Repeat r3 = Repeat(std::move(r1)); // move construction
        ECF_CHECKM(r2 == r3, "Equality failed, after move construction");
    }
}

///
/// @brief Verifies that setting a date repeat to its last value selects the end date in either direction and changes
///        the generated Julian day for an ascending repeat.
///
ECF_TEST_CASE(last_value) {
    {
        Repeat rep(RepeatDate("YMD", 20090916, 20090930, 1));
        rep.update_repeat_genvar();
        const Variable& gen_var = rep.find_gen_variable("YMD_JULIAN");
        int old_value           = gen_var.value<int>();
        rep.setToLastValue();
        int new_value = gen_var.value<int>();

        ECF_CHECKM(rep.value() == 20090930,
                   {"Set to last value did not work, expected 20090930 but found ", rep.value()});
        ECF_CHECKM(rep.valueAsString() == "20090930",
                   {"Set to last value did not work, expected '20090930' but found ", rep.valueAsString()});
        ECF_CHECKM(rep.next_value_as_string() == "20090930",
                   {"next_value_as_string() did not work, expected 20090930 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "20090929",
                   {"prev_value_as_string() did not work, expected 20090929 but found ", rep.prev_value_as_string()});
        ECF_CHECKM(old_value != new_value, "Expected to update the generated variables ");
    }
    {
        Repeat rep(RepeatDate("YMD", 20090930, 20090916, -1));
        rep.setToLastValue();
        ECF_CHECKM(rep.value() == 20090916,
                   {"Set to last value did not work, expected 20090916 but found ", rep.value()});
        ECF_CHECKM(rep.valueAsString() == "20090916",
                   {"Set to last value did not work, expected '20090916' but found ", rep.valueAsString()});
        ECF_CHECKM(rep.next_value_as_string() == "20090916",
                   {"next_value_as_string() did not work, expected 20090916 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "20090917",
                   {"prev_value_as_string() did not work, expected 20090917 but found ", rep.prev_value_as_string()});
    }
}

///
/// @brief Verifies that a date repeat incremented until invalid is one step past the end, keeps the end as last valid
///        value, and restores its generated variables on reset.
///
ECF_TEST_CASE(increment) {
    {
        Repeat rep(RepeatDate("YMD", 20090916, 20090920, 1));
        rep.update_repeat_genvar();
        const Variable& gen_var  = rep.find_gen_variable("YMD_JULIAN");
        const Variable& gen_var2 = rep.find_gen_variable("YMD_DOW");
        int old_value            = gen_var.value<int>();
        int old_value2           = gen_var2.value<int>();

        while (rep.valid()) {
            rep.increment();
        }

        ECF_CHECKM(rep.value() == 20090921, {"expected 20090921 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20090920, {"expected 20090920 but found ", rep.last_valid_value()});
        ECF_CHECKM(old_value != gen_var.value<int>(), "Expected generated variables to change on increment");
        ECF_CHECKM(old_value2 != gen_var2.value<int>(), "Expected generated variables to change on increment");

        rep.reset();
        ECF_CHECKM(old_value == gen_var.value<int>(), "Expected generated variables to be the same after reset");
        ECF_CHECKM(old_value2 == gen_var2.value<int>(), "Expected generated variables to be the same after reset");
    }
    {
        Repeat rep(RepeatDate("YMD", 20090920, 20090916, -1));
        while (rep.valid()) {
            rep.increment();
        }
        ECF_CHECKM(rep.value() == 20090915, {"expected 20090915 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20090916, {"expected 20090916 but found ", rep.last_valid_value()});
    }
    {
        Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
        while (rep.valid()) {
            rep.increment();
        }
        ECF_CHECKM(rep.value() == 20150806, {"expected 20150806 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20150730, {"expected 20150730 but found ", rep.last_valid_value()});
    }
    {
        Repeat rep(RepeatDate("YMD", 20150730, 20150514, -7));
        while (rep.valid()) {
            rep.increment();
        }
        ECF_CHECKM(rep.value() == 20150507, {"expected 20150507 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20150514, {"expected 20150514 but found ", rep.last_valid_value()});
    }
}

///
/// @brief Verifies that a date repeat refuses an empty name, invalid dates, a zero step or a step in the wrong
///        direction, and a new value out of range or off the step.
///
ECF_TEST_CASE(handling_errors) {
    ECF_REQUIRE_THROW(RepeatDate("", 20090916, 20090920, 1), std::runtime_error);
    ECF_REQUIRE_THROW(RepeatDate("YMD", 200909161, 20090920, 1), std::runtime_error); // start > 8
    ECF_REQUIRE_THROW(RepeatDate("YMD", 20090916, 200909201, 1), std::runtime_error); // end > 8
    auto invalid_date = [](const std::runtime_error& e) {
        return std::string(e.what()).find("The start/end is not a valid date") != std::string::npos;
    };
    ECF_CHECK_EXCEPTION(RepeatDate("YMD", 20090016, 20090920, 1), std::runtime_error, invalid_date); // start month
    ECF_CHECK_EXCEPTION(RepeatDate("YMD", 20090900, 20090920, 1), std::runtime_error, invalid_date); // start day
    ECF_CHECK_EXCEPTION(RepeatDate("YMD", 20090916, 20091320, 1), std::runtime_error, invalid_date); // end month
    ECF_CHECK_EXCEPTION(RepeatDate("YMD", 20090916, 20090931, 1), std::runtime_error, invalid_date); // end day
    ECF_REQUIRE_THROW(RepeatDate("YMD", 20090916, 20090920, 0), std::runtime_error); // delta cannot be zero

    ECF_REQUIRE_THROW(RepeatDate("YMD", 20090920, 20090916, 1),
                      std::runtime_error); //  start day > end day, and delta > 0
    ECF_REQUIRE_THROW(RepeatDate("YMD", 20090916, 20090920, -1),
                      std::runtime_error); //  start day < end day, and delta < 0

    RepeatDate date("YMD", 20150514, 20150730, 7);
    ECF_REQUIRE_THROW(date.changeValue(20150513), std::runtime_error); // outside of range
    ECF_REQUIRE_THROW(date.changeValue(20150731), std::runtime_error); // outside of range
    ECF_REQUIRE_THROW(date.changeValue(20150801), std::runtime_error); // outside of range

    ECF_REQUIRE_THROW(date.changeValue(20150515), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150516), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150517), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150518), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150519), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150520), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150522), std::runtime_error); // not a valid step

    RepeatDate date1("YMD", 20150730, 20150514, -7);
    ECF_REQUIRE_THROW(date1.changeValue(20150731), std::runtime_error); // outside of range
    ECF_REQUIRE_THROW(date1.changeValue(20150813), std::runtime_error); // outside of range
    ECF_REQUIRE_THROW(date1.changeValue(20150513), std::runtime_error); // outside of range
    ECF_REQUIRE_THROW(date1.changeValue(20150413), std::runtime_error); // outside of range

    ECF_REQUIRE_THROW(date.changeValue(20150729), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150728), std::runtime_error); // not a valid step
    ECF_REQUIRE_THROW(date.changeValue(20150515), std::runtime_error); // not a valid step
}

///
/// @brief Verifies that a date repeat with a step of seven days, ascending or descending, can be changed to each of its
///        own dates.
///
ECF_TEST_CASE(change_value) {
    {
        Repeat rep2(RepeatDate("YMD", 20150514, 20150730, 7));
        Repeat rep(RepeatDate("YMD", 20150514, 20150730, 7));
        ECF_CHECKM(rep.valid(), "expected valid at start ");

        while (rep.valid()) {
            rep2.change(ecf::convert_to<std::string>(rep.value()));
            ECF_CHECKM(rep.value() == rep2.value(),
                       {"expected same value, but found ", rep.value(), "  ", rep2.value()});
            rep.increment();
        }
    }
    {
        Repeat rep2(RepeatDate("YMD", 20150730, 20150514, -7));
        Repeat rep(RepeatDate("YMD", 20150730, 20150514, -7));
        ECF_CHECKM(rep.valid(), "expected valid at start ");

        while (rep.valid()) {
            rep2.change(ecf::convert_to<std::string>(rep.value()));
            ECF_CHECKM(rep.value() == rep2.value(),
                       {"expected same value, but found ", rep.value(), "  ", rep2.value()});
            rep.increment();
        }
    }
}

///
/// @brief Verifies that a date repeat generates its value, year, month, day, day of the week and Julian day for the
///        start date.
///
ECF_TEST_CASE(generated_variables) {
    Repeat rep(RepeatDate("YMD", 20090916, 20090930, 1));
    ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
    ECF_CHECKM(!rep.name().empty(), "name should not be empty");
    ECF_CHECKM(rep.name() == "YMD", "name not as expected");
    ECF_CHECKM(rep.start() == 20090916, "Start should be 20090916");
    ECF_CHECKM(rep.end() == 20090930, "end should be 20090930");
    ECF_CHECKM(rep.step() == 1, "step should be 1");
    ECF_CHECKM(rep.value() == 20090916, "value should be 20090916");
    ECF_CHECKM(rep.last_valid_value() == 20090916, "last_valid_value should be 20090916");
    rep.update_repeat_genvar();
    std::vector<Variable> vec;
    rep.gen_variables(vec);
    ECF_CHECKM(vec.size() == 6, {"expected 6 generated variables but found ", vec.size()});

    {
        const Variable& var = rep.find_gen_variable("YMD");
        ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
        ECF_CHECKM(var.value() == "20090916", {"expected year to be '20090916'  but found ", var.value()});
    }

    {
        const Variable& var = rep.find_gen_variable("YMD_YYYY");
        ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
        ECF_CHECKM(var.value() == "2009", {"expected year to be '2009'  but found ", var.value()});
    }

    {
        const Variable& var = rep.find_gen_variable("YMD_MM");
        ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_MM");
        ECF_CHECKM(var.value() == "09", {"expected month to be '09'  but found ", var.value()});
    }

    {
        const Variable& var = rep.find_gen_variable("YMD_DD");
        ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DD");
        ECF_CHECKM(var.value() == "16", {"expected day of month to be '16' but found ", var.value()});
    }

    {
        const Variable& var = rep.find_gen_variable("YMD_DOW");
        ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DOW");
        ECF_CHECKM(var.value() == "3", {"expected day of week to be '3' but found ", var.value()});
    }

    {
        const Variable& var = rep.find_gen_variable("YMD_JULIAN");
        ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_JULIAN");
        std::string expected = ecf::convert_to<std::string>(ecf::CalendarDate(20090916).as_julian_day().value());
        ECF_CHECKM(var.value() == expected, {"expected ", expected, " but found ", var.value()});
    }
}

///
/// @brief Verifies that the generated variables of a date repeat follow each increment, from the last day of a year
///        into the first week of the next.
///
ECF_TEST_CASE(more_generated_variables) {
    int start = 20161231;
    int end   = 20170106;
    Repeat rep(RepeatDate("YMD", start, end, 1));
    ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
    ECF_CHECKM(!rep.name().empty(), "name should not be empty");
    ECF_CHECKM(rep.name() == "YMD", "name not as expected");
    ECF_CHECKM(rep.start() == start, {"Start should be ", start});
    ECF_CHECKM(rep.end() == end, {"end should be ", end, " but found ", rep.end()});
    ECF_CHECKM(rep.step() == 1, "step should be 1");
    ECF_CHECKM(rep.value() == start, {"value should be ", start, " but found ", rep.value()});
    ECF_CHECKM(rep.last_valid_value() == start,
               {"last_valid_value should be ", start, " but found ", rep.last_valid_value()});

    std::vector<std::string> expected_YMD;
    expected_YMD.emplace_back("20161231");
    expected_YMD.emplace_back("20170101");
    expected_YMD.emplace_back("20170102");
    expected_YMD.emplace_back("20170103");
    expected_YMD.emplace_back("20170104");
    expected_YMD.emplace_back("20170105");
    expected_YMD.emplace_back("20170106");

    std::vector<std::string> expected_year;
    expected_year.emplace_back("2016");
    expected_year.emplace_back("2017");
    expected_year.emplace_back("2017");
    expected_year.emplace_back("2017");
    expected_year.emplace_back("2017");
    expected_year.emplace_back("2017");
    expected_year.emplace_back("2017");

    std::vector<std::string> expected_MM;
    expected_MM.emplace_back("12");
    expected_MM.emplace_back("01");
    expected_MM.emplace_back("01");
    expected_MM.emplace_back("01");
    expected_MM.emplace_back("01");
    expected_MM.emplace_back("01");
    expected_MM.emplace_back("01");

    std::vector<std::string> expected_day_of_month;
    expected_day_of_month.emplace_back("31");
    expected_day_of_month.emplace_back("01");
    expected_day_of_month.emplace_back("02");
    expected_day_of_month.emplace_back("03");
    expected_day_of_month.emplace_back("04");
    expected_day_of_month.emplace_back("05");
    expected_day_of_month.emplace_back("06");

    std::vector<std::string> expected_day_of_week;
    expected_day_of_week.emplace_back("6");
    expected_day_of_week.emplace_back("0");
    expected_day_of_week.emplace_back("1");
    expected_day_of_week.emplace_back("2");
    expected_day_of_week.emplace_back("3");
    expected_day_of_week.emplace_back("4");
    expected_day_of_week.emplace_back("5");

    std::vector<std::string> expected_julian;
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20161231).as_julian_day().value()));
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20170101).as_julian_day().value()));
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20170102).as_julian_day().value()));
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20170103).as_julian_day().value()));
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20170104).as_julian_day().value()));
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20170105).as_julian_day().value()));
    expected_julian.push_back(ecf::convert_to<std::string>(ecf::CalendarDate(20170106).as_julian_day().value()));

    for (int i = 0; i < 7; i++) {

        rep.update_repeat_genvar();
        std::vector<Variable> vec;
        rep.gen_variables(vec);
        ECF_CHECKM(vec.size() == 6, {"expected 6 generated variables but found ", vec.size()});

        {
            const Variable& var = rep.find_gen_variable("YMD");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
            ECF_CHECKM(var.value() == expected_YMD[i], {"expected YMD ", expected_YMD[i], " but found ", var.value()});
        }

        {
            const Variable& var = rep.find_gen_variable("YMD_YYYY");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_YYYY");
            ECF_CHECKM(var.value() == expected_year[i],
                       {"expected year to be ", expected_year[i], " but found ", var.value()});
        }

        {
            const Variable& var = rep.find_gen_variable("YMD_MM");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_MM");
            ECF_CHECKM(var.value() == expected_MM[i],
                       {"expected month to be ", expected_MM[i], " but found ", var.value()});
        }

        {
            const Variable& var = rep.find_gen_variable("YMD_DD");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DD");
            ECF_CHECKM(var.value() == expected_day_of_month[i],
                       {"expected day of month to be ", expected_day_of_month[i], " but found ", var.value()});
        }

        {
            const Variable& var = rep.find_gen_variable("YMD_DOW");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_DOW");
            ECF_CHECKM(var.value() == expected_day_of_week[i],
                       {"expected day of week to be ", expected_day_of_week[i], " but found ", var.value()});
        }

        {
            const Variable& var = rep.find_gen_variable("YMD_JULIAN");
            ECF_CHECKM(!var.empty(), "Did not find generated variable YMD_JULIAN");
            ECF_CHECKM(var.value() == expected_julian[i],
                       {"expected ", expected_julian[i], " but found ", var.value()});
        }

        rep.increment();
    }
}

///
/// @brief Verifies that the index and the integer value of a date repeat with a step of three days follow each
///        increment within a month.
///
ECF_TEST_CASE(iterate_over_date_current_index_current_value_within_month) {
    using namespace ecf::repeat;

    RepeatDate r("YMD", 20100101, 20100110, 3);
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "20100101");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100101);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "20100104");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100104);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "20100107");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100107);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 3L);
    ECF_CHECK_EQUAL(r.current_value(), "20100110");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20100110);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
}

///
/// @brief Verifies that the index of a date repeat increases by one for each step when the dates cross the end of a
///        month.
///
ECF_TEST_CASE(iterate_over_date_current_index_current_value_over_month_boundary) {
    using namespace ecf::repeat;

    RepeatDate r("YMD", 20241129, 20241207, 3);
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "20241129");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20241129);
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "20241202");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20241202);
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "20241205");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20241205);
    }
}

///
/// @brief Verifies that the index of a date repeat increases by one for each step when the dates cross the end of a
///        year.
///
ECF_TEST_CASE(iterate_over_date_current_index_current_value_over_year_boundary) {
    using namespace ecf::repeat;

    // Another cross-boundary regression: Jan 1st is 2 days after Dec 30th.
    RepeatDate r("YMD", 20231230, 20240103, 2);
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "20231230");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20231230);
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "20240101");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20240101);
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "20240103");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20240103);
    }
}

///
/// @brief Verifies that the index of a date repeat with a negative step increases by one for each step while the date
///        goes back.
///
ECF_TEST_CASE(iterate_over_date_current_index_negative_delta) {
    RepeatDate r("YMD", 20240103, 20231230, -2);
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "20240103");
    {
        auto value = ecf::repeat::current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20240103);
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "20240101");
    {
        auto value = ecf::repeat::current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20240101);
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "20231230");
    {
        auto value = ecf::repeat::current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 20231230);
    }
}

///
/// @brief Verifies that date repeat values match the dates computed by Date from 1980 to 2062 for forward daily steps
///        and weekly steps in both directions.
///
ECF_TEST_CASE(convert_xref_to_date) {
    auto check_date = [](int start, int end, int delta) {
        auto bdate = ecf::Date::from_iso_string(ecf::convert_to<std::string>(start));

        Repeat rep(RepeatDate("YMD", start, end, delta));
        Repeat rep2(RepeatDate("YMD", start, end, delta));
        while (rep.valid()) {

            // xref repeat date with date, essentially checking bdate with rep
            std::string str_value = ecf::convert_to<std::string>(rep.value());
            auto date2            = ecf::Date::from_iso_string(str_value);
            ECF_CHECKM(bdate == date2, {"expected same value, but found ", bdate, "  ", date2});

            // check change value
            rep2.change(str_value);
            ECF_CHECKM(rep.value() == rep2.value(),
                       {"expected same value, but found ", rep.value(), "  ", rep2.value()});

            // increment repeat and date
            rep.increment();
            bdate += delta;
        }
    };

    check_date(19800101, 20621231, 1);
    check_date(19800101, 20621231, 7);
    check_date(20621231, 19800101, -7);
    check_date(20150514, 20150730, 7);
}

ECF_TEST_SUITE_END() // test_repeat_date

/*
 * Test Suite: ::test_repeat_datetime
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_datetime)

///
/// @brief Verifies that a date-time repeat gives its limits and value in seconds since 1970, its signed step in
///        seconds, and its end as the last valid value after expiry.
///
ECF_TEST_CASE(invariants) {
    {
        Repeat rep(RepeatDateTime("DT", "19700101T000001", "19700102T000001", "24:00:00"));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "DT", "name not as expected");
        ECF_CHECKM(rep.start() == 1, "Start should be 1");
        ECF_CHECKM(rep.end() == 86401, "end should be 86401");
        ECF_CHECKM(rep.step() == 86400, "step should be 1");
        ECF_CHECKM(rep.value() == 1, "value should be 1");
        ECF_CHECKM(rep.last_valid_value() == 1, "last_valid_value should be 1");
        ECF_CHECKM(rep.valueAsString() == "19700101T000001", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "19700102T000001", "not as expected");
        ECF_CHECKM(rep.prev_value_as_string() == "19700101T000001", "not as expected");

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "DT", "name not as expected");
        ECF_CHECKM(cloned.start() == 1, "Start should be 1");
        ECF_CHECKM(cloned.end() == 86401, "end should be 86401");
        ECF_CHECKM(cloned.step() == 86400, "step should be 1");
        ECF_CHECKM(cloned.value() == 1, "value should be 1");
        ECF_CHECKM(cloned.last_valid_value() == 1, "last_valid_value should be 1");
        ECF_CHECKM(cloned.valueAsString() == "19700101T000001", "not as expected");
        ECF_CHECKM(cloned.next_value_as_string() == "19700102T000001", "not as expected");
        ECF_CHECKM(cloned.prev_value_as_string() == "19700101T000001", "not as expected");

        RepeatDateTime empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 0, "step should be 0");
        ECF_CHECKM(empty.value() == 0, "delta should be 0");
        ECF_CHECKM(empty.name().empty(), "name should be empty");
        ECF_CHECKM(empty.name() == "", "name not as expected");
        ECF_CHECKM(empty.valueAsString() == "19700101T000000",
                   {"expected 19700101T000000 but found ", empty.valueAsString()});
        ECF_CHECKM(empty.next_value_as_string() == "19700101T000000",
                   {"expected 19700101T000000 but found ", empty.next_value_as_string()});
        ECF_CHECKM(empty.prev_value_as_string() == "19700101T000000",
                   {"expected 19700101T000000 but found ", empty.prev_value_as_string()});
    }
    {
        Repeat rep(RepeatDateTime("DT", "19700102T000001", "19700101T000000", "-24:00:00"));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "DT", "name not as expected");
        ECF_CHECKM(rep.start() == 86401, "Start should be 86401 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.end() == 0, "end should be 0 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.step() == -86400, "step should be -86400");
        ECF_CHECKM(rep.value() == 86401, "value should be 86401 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.last_valid_value() == 86401, "last_valid_value should be 86401 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.valueAsString() == "19700102T000001", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "19700101T000001",
                   {"expected 19700101T000001 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "19700102T000001",
                   {"expected 19700102T000001 but found ", rep.prev_value_as_string()});

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(rep.name() == "DT", "name not as expected");
        ECF_CHECKM(rep.start() == 86401, "Start should be 86401 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.end() == 0, "end should be 0 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.step() == -86400, "step should be -86400");
        ECF_CHECKM(rep.value() == 86401, "value should be 86401 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.last_valid_value() == 86401, "last_valid_value should be 86401 (seconds since 19700101T000000)");
        ECF_CHECKM(rep.valueAsString() == "19700102T000001", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "19700101T000001",
                   {"expected 19700101T000001 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "19700102T000001",
                   {"expected 19700102T000001 but found ", rep.prev_value_as_string()});
    }
    {
        Repeat rep(RepeatDateTime("DT", "19700101T000001", "19700102T000000", "24:00:00"));
        ECF_CHECKM(rep.last_valid_value() == 1, "last_valid_value should be 1");
        rep.increment();
        ECF_CHECKM(!rep.valid(), "RepeatDateTime should not be valid");
        ECF_CHECKM(rep.value() == 86401, "value should be 86401");
        ECF_CHECKM(rep.last_valid_value() == 86400, "last_valid_value should be 1");
    }
    {
        Repeat rep(RepeatDateTime("DT", "19700102T000000", "19700101T000001", "-24:00:00"));
        ECF_CHECKM(rep.last_valid_value() == 86400, "last_valid_value should be 86400");
        rep.increment();
        ECF_CHECKM(!rep.valid(), "RepeatDateTime should not be valid");
        ECF_CHECKM(rep.value() == 0, "value should be 0");
        ECF_CHECKM(rep.last_valid_value() == 1, "last_valid_value should be 86400");
    }
}

///
/// @brief Verifies that the generated date and time variables of a date-time repeat follow each increment across a
///        year, ascending or descending.
///
ECF_TEST_CASE(generated_variables) {
    struct expected_value
    {
        std::string DT;
        std::string DT_DATE;
        std::string DT_YYYY;
        std::string DT_MM;
        std::string DT_DD;
        std::string DT_TIME;
        std::string DT_HOURS;
        std::string DT_MINUTES;
        std::string DT_SECONDS;
        std::string DT_JULIAN;
    };

    {
        Repeat rep(RepeatDateTime("DT", "20161231T010305", "20170102T010305", "24:00:00"));
        ECF_CHECKM(!rep.empty(), "Repeat should not be empty");
        ECF_CHECKM(rep.name() == "DT", "name not as expected");

        std::vector<expected_value> expected_values = {
            {"20161231T010305",
             "20161231",
             "2016",
             "12",
             "31",
             "010305",
             "01",
             "03",
             "05",
             ecf::convert_to<std::string>(ecf::CalendarDate(20161231).as_julian_day().value())},
            {"20170101T010305",
             "20170101",
             "2017",
             "01",
             "01",
             "010305",
             "01",
             "03",
             "05",
             ecf::convert_to<std::string>(ecf::CalendarDate(20170101).as_julian_day().value())},
            {"20170102T010305",
             "20170102",
             "2017",
             "01",
             "02",
             "010305",
             "01",
             "03",
             "05",
             ecf::convert_to<std::string>(ecf::CalendarDate(20170102).as_julian_day().value())},
        };

        for (const auto& expected : expected_values) {

            rep.update_repeat_genvar();
            std::vector<Variable> vec;
            rep.gen_variables(vec);
            // 9 generated (DATE, YYYY, MM, DD, TIME, HOURS, MINUTES, SECONDS, JULIAN) + 1 base (DT) = 10
            ECF_CHECKM(vec.size() == 10, {"expected 10 generated variables but found ", vec.size()});

            {
                const Variable& var = rep.find_gen_variable("DT");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT");
                ECF_CHECKM(var.value() == expected.DT, {"expected '", expected.DT, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_DATE");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_DATE");
                ECF_CHECKM(var.value() == expected.DT_DATE,
                           {"expected '", expected.DT_DATE, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_YYYY");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_YYYY");
                ECF_CHECKM(var.value() == expected.DT_YYYY,
                           {"expected '", expected.DT_YYYY, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_MM");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_MM");
                ECF_CHECKM(var.value() == expected.DT_MM, {"expected '", expected.DT_MM, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_DD");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_DD");
                ECF_CHECKM(var.value() == expected.DT_DD, {"expected '", expected.DT_DD, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_JULIAN");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_JULIAN");
                ECF_CHECKM(var.value() == expected.DT_JULIAN,
                           {"expected ", expected.DT_JULIAN, " but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_TIME");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_TIME");
                ECF_CHECKM(var.value() == expected.DT_TIME,
                           {"expected '", expected.DT_TIME, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_HOURS");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_HOURS");
                ECF_CHECKM(var.value() == expected.DT_HOURS,
                           {"expected '", expected.DT_HOURS, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_MINUTES");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_MINUTES");
                ECF_CHECKM(var.value() == expected.DT_MINUTES,
                           {"expected '", expected.DT_MINUTES, "' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_SECONDS");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_SECONDS");
                ECF_CHECKM(var.value() == expected.DT_SECONDS,
                           {"expected '", expected.DT_SECONDS, "' but found ", var.value()});
            }

            rep.increment();
        }

        {
            Repeat rep(RepeatDateTime("DT", "20170101T120000", "20161231T120000", "-24:00:00"));
            rep.update_repeat_genvar();

            {
                const Variable& var = rep.find_gen_variable("DT_DATE");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_DATE");
                ECF_CHECKM(var.value() == "20170101", {"expected '20170101' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_YYYY");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_YYYY");
                ECF_CHECKM(var.value() == "2017", {"expected '2017' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_HOURS");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_HOURS");
                ECF_CHECKM(var.value() == "12", {"expected '12' but found ", var.value()});
            }

            rep.increment();
            rep.update_repeat_genvar();

            {
                const Variable& var = rep.find_gen_variable("DT_DATE");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_DATE");
                ECF_CHECKM(var.value() == "20161231", {"expected '20161231' but found ", var.value()});
            }
            {
                const Variable& var = rep.find_gen_variable("DT_YYYY");
                ECF_CHECKM(!var.empty(), "Did not find generated variable DT_YYYY");
                ECF_CHECKM(var.value() == "2016", {"expected '2016' but found ", var.value()});
            }
        }
    }
}

///
/// @brief Verifies that the index and the text value of a date-time repeat with a step of twelve hours follow each
///        increment.
///
ECF_TEST_CASE(iterate_over_datetime_current_index_current_value) {
    using namespace ecf::repeat;

    RepeatDateTime r("DT", "19700101T000000", "19700102T000000", "12:00:00");
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "19700101T000000");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "19700101T000000");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "19700101T120000");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "19700101T120000");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "19700102T000000");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "19700102T000000");
    }
}

ECF_TEST_SUITE_END() // test_repeat_datetime

/*
 * Test Suite: ::test_repeat_enumerated
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_enumerated)

///
/// @brief Verifies that an enumerated repeat starts at its first member, that a copy equals the original, and that a
///        default-constructed one has empty values.
///
ECF_TEST_CASE(invariants) {
    const std::vector<std::string> stringList = {std::string("a"), std::string("b"), std::string("c")};

    {
        Repeat rep(RepeatEnumerated("AEnum", stringList));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "AEnum", "name not as expected");
        ECF_CHECKM(rep.valueAsString() == "a", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "b", "not as expected");
        ECF_CHECKM(rep.prev_value_as_string() == "a", "not as expected");

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "AEnum", "not as expected");
        ECF_CHECKM(cloned.start() == 0, "not as expected");
        ECF_CHECKM(cloned.step() == 1, "not as expected");
        ECF_CHECKM(cloned.value() == 0, "not as expected");
        ECF_CHECKM(cloned.valueAsString() == "a", "not as expected");
        ECF_CHECKM(cloned.next_value_as_string() == "b", "not as expected");
        ECF_CHECKM(cloned.prev_value_as_string() == "a", "not as expected");

        RepeatEnumerated empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 1, "default step should be 1");
        ECF_CHECKM(empty.value() == 0, "delta should be 0");
        ECF_CHECKM(empty.name().empty(), "name should be empty");
        ECF_CHECKM(empty.name() == "", "name not as expected");
        ECF_CHECKM(empty.valueAsString() == "", "not as expected");
        ECF_CHECKM(empty.next_value_as_string() == "", "not as expected");
        ECF_CHECKM(empty.prev_value_as_string() == "", "not as expected");
    }
}

///
/// @brief Verifies that equal enumerated repeats compare equal, that copies and assignments keep the value, and that a
///        cleared one equals an empty repeat.
///
ECF_TEST_CASE(construction) {
    Repeat empty;
    {
        Repeat la(RepeatEnumerated("AEnum", stringList));
        Repeat lb(RepeatEnumerated("AEnum", stringList));
        ECF_CHECKM(!la.empty(), "Construction failed");
        ECF_CHECKM(!lb.empty(), "Construction failed");
        ECF_CHECKM(la == lb, "Equality failed");
        ECF_CHECKM(!(la == empty), "Equality failed");

        la.clear();
        lb.clear();

        ECF_CHECKM(la == empty, "Clear failed");
        ECF_CHECKM(lb == empty, "Clear failed");
    }
    {
        Repeat la(RepeatEnumerated("AEnum", stringList));
        Repeat lb;
        lb = la;
        ECF_CHECKM(la == lb, "Assignment failed");
    }
    {
        Repeat la(RepeatEnumerated("AEnum", stringList));
        Repeat lb = la;
        ECF_CHECKM(la == lb, "Copy construction failed");
    }
}

///
/// @brief Verifies that setting an enumerated repeat to its last value selects the last member, and that members can be
///        read by index.
///
ECF_TEST_CASE(last_value) {
    Repeat rep(RepeatEnumerated("AEnum", stringList));
    rep.setToLastValue();
    ECF_CHECKM(rep.value() == 2, {"Set to last value did not work, expected 2 but found ", rep.value()});
    ECF_CHECKM(rep.valueAsString() == "c",
               {"Set to last value did not work, expected 'c' but found ", rep.valueAsString()});
    ECF_CHECKM(rep.value_as_string(0) == "a", {" Expected 'a' but found ", rep.value_as_string(0)});
    ECF_CHECKM(rep.value_as_string(1) == "b", {" Expected 'b' but found ", rep.value_as_string(1)});
    ECF_CHECKM(rep.value_as_string(2) == "c", {" Expected 'c' but found ", rep.value_as_string(2)});
    ECF_CHECKM(rep.next_value_as_string() == "c",
               {"next_value_as_string() did not work, expected c but found ", rep.next_value_as_string()});
    ECF_CHECKM(rep.prev_value_as_string() == "b",
               {"prev_value_as_string() did not work, expected b but found ", rep.prev_value_as_string()});
}

///
/// @brief Verifies that an expired enumerated repeat with non-numeric members has a value one past the last index and
///        returns the last index as its last valid value.
///
ECF_TEST_CASE(increment) {
    Repeat rep(RepeatEnumerated("AEnum", stringList));
    while (rep.valid()) {
        rep.increment();
    }
    ECF_CHECKM(rep.value() == 3, {" Expected 3 but found ", rep.value()});
    ECF_CHECKM(rep.last_valid_value() == 2, {" Expected 2 but found ", rep.last_valid_value()});
}

///
/// @brief Verifies that an enumerated repeat with integer members uses them as its value, and that its text stays at
///        the last member once expired.
///
ECF_TEST_CASE(more_increment) {
    using namespace std::string_literals;

    const std::vector<std::string> stringList = {"20130101"s, "20130102"s, "20130103"s};

    {
        Repeat rep(RepeatEnumerated("AEnum", stringList));
        // Note: valueAsString should return string at the last valid index

        ECF_CHECKM(rep.valid(), "Expected rep to be valid");
        ECF_CHECKM(rep.value() == 20130101, {" Expected 20130101 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20130101, {" Expected 20130101 but found ", rep.last_valid_value()});
        ECF_CHECKM(rep.valueAsString() == "20130101", {" Expected '20130101' but found ", rep.valueAsString()});
        ECF_CHECKM(rep.value_as_string(0) == "20130101", {" Expected '20130101' but found ", rep.value_as_string(0)});
        ECF_CHECKM(rep.next_value_as_string() == "20130102",
                   {" Expected '20130102' but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "20130101",
                   {" Expected '20130101' but found ", rep.prev_value_as_string()});

        rep.increment();
        ECF_CHECKM(rep.valid(), "Expected rep to be valid");
        ECF_CHECKM(rep.value() == 20130102, {" Expected 20130102 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20130102, {" Expected 20130102 but found ", rep.last_valid_value()});
        ECF_CHECKM(rep.valueAsString() == "20130102", {" Expected '20130102' but found ", rep.valueAsString()});
        ECF_CHECKM(rep.value_as_string(1) == "20130102", {" Expected '20130102' but found ", rep.value_as_string(1)});
        ECF_CHECKM(rep.next_value_as_string() == "20130103",
                   {" Expected '20130103' but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "20130101",
                   {" Expected '20130101' but found ", rep.prev_value_as_string()});

        rep.increment();
        ECF_CHECKM(rep.value() == 20130103, {" Expected 20130103 but found ", rep.value()});
        ECF_CHECKM(rep.last_valid_value() == 20130103, {" Expected 20130103 but found ", rep.last_valid_value()});
        ECF_CHECKM(rep.valueAsString() == "20130103", {" Expected '20130103' but found ", rep.valueAsString()});
        ECF_CHECKM(rep.value_as_string(2) == "20130103", {" Expected '20130103' but found ", rep.value_as_string(2)});
        ECF_CHECKM(rep.next_value_as_string() == "20130103",
                   {" Expected '20130103' but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "20130102",
                   {" Expected '20130102' but found ", rep.prev_value_as_string()});

        rep.increment();
        ECF_CHECKM(!rep.valid(), "Expected rep to be in-valid");
        ECF_CHECKM(rep.last_valid_value() == 20130103, {" Expected 20130103 but found ", rep.last_valid_value()});
        ECF_CHECKM(rep.valueAsString() == "20130103", {" Expected '20130103' but found ", rep.valueAsString()});

        rep.increment();
        ECF_CHECKM(!rep.valid(), "Expected rep to be in-valid");
        ECF_CHECKM(rep.last_valid_value() == 20130103, {" Expected 20130103 but found ", rep.last_valid_value()});
        ECF_CHECKM(rep.valueAsString() == "20130103", {" Expected '20130103' but found ", rep.valueAsString()});
    }
}

///
/// @brief Verifies that an enumerated repeat with an empty or invalid name, or without members, is refused.
///
ECF_TEST_CASE(handling_errors) {
    const std::vector<std::string> empty;
    const std::vector<std::string> stringList = {"a", "b"};

    ECF_REQUIRE_THROW(RepeatEnumerated("", stringList), std::runtime_error);  // empty name
    ECF_REQUIRE_THROW(RepeatEnumerated(" ", stringList), std::runtime_error); // empty name
    ECF_REQUIRE_THROW(RepeatEnumerated("*", stringList), std::runtime_error); // illegal name
    ECF_REQUIRE_THROW(RepeatEnumerated("AEnum", empty), std::runtime_error);  // empty enumerations
}

///
/// @brief Verifies that the index and the text value of an enumerated repeat follow each increment through its members.
///
ECF_TEST_CASE(iterate_over_enumerated_current_index_current_value) {
    using namespace ecf::repeat;

    using namespace std::string_literals;
    RepeatEnumerated r("E", {"red"s, "green"s, "blue"s});
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "red");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "red");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "green");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "green");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "blue");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "blue");
    }
}

ECF_TEST_SUITE_END() // test_repeat_enumerated

/*
 * Test Suite: ::test_repeat_integer
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_integer)

///
/// @brief Verifies that an integer repeat starts at its first value, that a copy keeps the limits and the step, and
///        that a default-constructed one has only zero values.
///
ECF_TEST_CASE(invariants) {
    {
        Repeat rep(RepeatInteger("rep", 0, 100, 1));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "rep", "name not as expected");
        ECF_CHECKM(rep.valueAsString() == "0", "not as expected");
        ECF_CHECKM(rep.next_value_as_string() == "1", "not as expected");
        ECF_CHECKM(rep.prev_value_as_string() == "0", "not as expected");

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "rep", "not as expected");
        ECF_CHECKM(cloned.start() == 0, "not as expected");
        ECF_CHECKM(cloned.end() == 100, "not as expected");
        ECF_CHECKM(cloned.step() == 1, "not as expected");
        ECF_CHECKM(cloned.value() == 0, "not as expected");
        ECF_CHECKM(cloned.valueAsString() == "0", "not as expected");
        ECF_CHECKM(cloned.next_value_as_string() == "1", "not as expected");
        ECF_CHECKM(cloned.prev_value_as_string() == "0", "not as expected");

        RepeatInteger empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 0, {"default step should be 0 but found", empty.step()});
        ECF_CHECKM(empty.value() == 0, "delta should be 0");
        ECF_CHECKM(empty.name().empty(), "name should be empty");
        ECF_CHECKM(empty.name() == "", "name not as expected");
        ECF_CHECKM(empty.valueAsString() == "0", "not as expected");
        ECF_CHECKM(empty.next_value_as_string() == "0", "not as expected");
        ECF_CHECKM(empty.prev_value_as_string() == "0", "not as expected");
    }
}

///
/// @brief Verifies that equal integer repeats compare equal, that copies and assignments keep the value, and that a
///        cleared one equals an empty repeat.
///
ECF_TEST_CASE(construction) {
    Repeat empty;

    {
        Repeat l1(RepeatInteger("rep", 0, 100, 1));
        Repeat l2(RepeatInteger("rep", 0, 100, 1));
        ECF_CHECKM(!l1.empty(), "Construction failed");
        ECF_CHECKM(!l2.empty(), "Construction failed");
        ECF_CHECKM(l1 == l2, "Equality failed");
        ECF_CHECKM(!(l1 == empty), "Equality failed");

        l1.clear();
        l2.clear();

        ECF_CHECKM(l1 == empty, "Clear failed");
        ECF_CHECKM(l2 == empty, "Clear failed");
    }

    {
        Repeat l1(RepeatInteger("rep", 0, 100, 1));
        Repeat lf;
        lf = l1;
        ECF_CHECKM(l1 == lf, "Assignment failed");
    }

    {
        Repeat l1(RepeatInteger("rep", 0, 100, 1));
        Repeat lf = l1;
        ECF_CHECKM(l1 == lf, "Copy construction failed");
    }
}

///
/// @brief Verifies that setting an integer repeat to its last value gives the end of the range, ascending or
///        descending, with the expected neighbouring values.
///
ECF_TEST_CASE(last_value) {
    {
        Repeat rep(RepeatInteger("integer", 0, 10, 1));
        rep.setToLastValue();
        ECF_CHECKM(rep.value() == 10, {"Set to last value did not work, expected 10 but found ", rep.value()});
        ECF_CHECKM(rep.value_as_string(0) == "0", {" Expected '0' but found ", rep.value_as_string(0)});
        ECF_CHECKM(rep.value_as_string(1) == "1", {" Expected '1' but found ", rep.value_as_string(1)});
        ECF_CHECKM(rep.value_as_string(2) == "2", {" Expected '2' but found ", rep.value_as_string(2)});
        ECF_CHECKM(rep.next_value_as_string() == "10",
                   {"next_value_as_string() did not work, expected 10 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "9",
                   {"prev_value_as_string() did not work, expected 9 but found ", rep.prev_value_as_string()});
    }
    {
        Repeat rep(RepeatInteger("integer", 10, 0, -1));
        rep.setToLastValue();
        ECF_CHECKM(rep.value() == 0, {"Set to last value did not work, expected 0 but found ", rep.value()});
        ECF_CHECKM(rep.value_as_string(0) == "0", {" Expected '0' but found ", rep.value_as_string(0)});
        ECF_CHECKM(rep.value_as_string(1) == "1", {" Expected '1' but found ", rep.value_as_string(1)});
        ECF_CHECKM(rep.value_as_string(2) == "2", {" Expected '2' but found ", rep.value_as_string(2)});
        ECF_CHECKM(rep.next_value_as_string() == "0",
                   {"next_value_as_string() did not work, expected 0 but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "1",
                   {"prev_value_as_string() did not work, expected 1 but found ", rep.prev_value_as_string()});
    }
}

///
/// @brief Verifies that an integer repeat incremented until invalid is one step past the end and keeps the end as last
///        valid value.
///
ECF_TEST_CASE(increment) {
    Repeat rep(RepeatInteger("integer", 0, 10, 1));
    while (rep.valid()) {
        rep.increment();
    }
    ECF_CHECKM(rep.value() == 11, {" Expected 11 but found ", rep.value()});
    ECF_CHECKM(rep.last_valid_value() == 10, {" Expected 10 but found ", rep.last_valid_value()});
}

///
/// @brief Verifies that the index and the integer value of an integer repeat with a step of two follow each increment.
///
ECF_TEST_CASE(iterate_over_integer_current_index_current_value) {
    using namespace ecf::repeat;

    RepeatInteger r("N", 1, 6, 2);
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "1");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 1);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "3");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 3);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "5");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 5);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
}

ECF_TEST_SUITE_END() // test_repeat_integer

/*
 * Test Suite: ::test_repeat_day
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_day)

///
/// @brief Verifies that a day repeat is always named day, that a copy keeps the step, and that a default-constructed
///        one has a step of one and empty text values.
///
ECF_TEST_CASE(invariants) {
    {
        Repeat rep(RepeatDay(2));
        ECF_CHECKM(!rep.empty(), " Repeat should not be empty");
        ECF_CHECKM(!rep.name().empty(), "name should not be empty");
        ECF_CHECKM(rep.name() == "day", "name not as expected");

        Repeat cloned = Repeat(rep);
        ECF_CHECKM(cloned == rep, "Equality failed");
        ECF_CHECKM(cloned.name() == "day", "name not as expected");
        ECF_CHECKM(cloned.step() == 2, "step not as expected");

        RepeatDay empty;
        ECF_CHECKM(empty.start() == 0, "Start should be 0");
        ECF_CHECKM(empty.end() == 0, "end should be 0");
        ECF_CHECKM(empty.step() == 1, {"default step should be 0 but found ", empty.step()});
        ECF_CHECKM(empty.value() == 1, {"value should be 0 but found ", empty.value()});
        ECF_CHECKM(empty.name() == "day", "name not as expected");
        ECF_CHECKM(empty.valueAsString() == "", "not as expected");
        ECF_CHECKM(empty.next_value_as_string() == "", "not as expected");
        ECF_CHECKM(empty.prev_value_as_string() == "", "not as expected");
    }
}

///
/// @brief Verifies that a day repeat gives its step as both index and value, and that incrementing it does not change
///        them.
///
ECF_TEST_CASE(iterate_over_day_current_index_current_value) {
    using namespace ecf::repeat;

    // RepeatDay has no position concept: current_index() returns the step value.
    RepeatDay r(3);
    ECF_CHECK_EQUAL(r.current_index(), 3L);
    ECF_CHECK_EQUAL(r.current_value(), "3");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 3);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 3L);
    ECF_CHECK_EQUAL(r.current_value(), "3");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(value.has_value() && value.value() == 3);
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(!value.has_value());
    }
}

ECF_TEST_SUITE_END() // test_repeat_day

/*
 * Test Suite: ::test_repeat_string
 * ************************************************************ */

ECF_TEST_SUITE(test_repeat_string)

///
/// @brief Verifies that equal string repeats compare equal, that copies and assignments keep the value, and that a
///        cleared one equals an empty repeat.
///
ECF_TEST_CASE(construction) {
    Repeat empty;

    {
        Repeat l1(RepeatString("RepeatString", stringList));
        Repeat l2(RepeatString("RepeatString", stringList));
        ECF_CHECKM(!l1.empty(), "Construction failed");
        ECF_CHECKM(!l2.empty(), "Construction failed");
        ECF_CHECKM(l1 == l2, "Equality failed");
        ECF_CHECKM(!(l2 == empty), "Equality failed");

        l1.clear();
        l2.clear();

        ECF_CHECKM(l1 == empty, "Clear failed");
        ECF_CHECKM(l2 == empty, "Clear failed");
    }

    {
        Repeat l1(RepeatString("RepeatString", stringList));
        Repeat l2;
        l2 = l1;
        ECF_CHECKM(l1 == l2, "Assignment failed");
    }

    {
        Repeat l1(RepeatString("RepeatString", stringList));
        Repeat l2 = l1;
        ECF_CHECKM(l1 == l2, "Copy construction failed");
    }
}

///
/// @brief Verifies that setting a string repeat to its last value selects the last string, and that strings can be read
///        by index.
///
ECF_TEST_CASE(last_value) {
    {
        Repeat rep(RepeatString("Str", stringList));
        rep.setToLastValue();
        ECF_CHECKM(rep.value() == 2, {"Set to last value did not work, expected 2 but found ", rep.value()});
        ECF_CHECKM(rep.valueAsString() == "c",
                   {"Set to last value did not work, expected 'c' but found ", rep.valueAsString()});
        ECF_CHECKM(rep.value_as_string(0) == "a", {" Expected 'a' but found ", rep.value_as_string(0)});
        ECF_CHECKM(rep.value_as_string(1) == "b", {" Expected 'b' but found ", rep.value_as_string(1)});
        ECF_CHECKM(rep.value_as_string(2) == "c", {" Expected 'c' but found ", rep.value_as_string(2)});
        ECF_CHECKM(rep.next_value_as_string() == "c",
                   {"next_value_as_string() did not work, expected c but found ", rep.next_value_as_string()});
        ECF_CHECKM(rep.prev_value_as_string() == "b",
                   {"prev_value_as_string() did not work, expected b but found ", rep.prev_value_as_string()});
    }
}

///
/// @brief Verifies that an expired string repeat has a value one past the last index and returns the last index as its
///        last valid value.
///
ECF_TEST_CASE(increment) {
    Repeat rep(RepeatString("Str", stringList));
    while (rep.valid()) {
        rep.increment();
    }
    ECF_CHECKM(rep.value() == 3, {" Expected 3 but found ", rep.value()});
    ECF_CHECKM(rep.last_valid_value() == 2, {" Expected 2 but found ", rep.last_valid_value()});
}

///
/// @brief Verifies that a string repeat with an empty or invalid name, or without strings, is refused.
///
ECF_TEST_CASE(handling_errors) {
    const std::vector<std::string> empty;
    const std::vector<std::string> stringList = {"a", "b"};

    ECF_REQUIRE_THROW(RepeatString("", stringList), std::runtime_error);          // empty name
    ECF_REQUIRE_THROW(RepeatString(" ", stringList), std::runtime_error);         // empty name
    ECF_REQUIRE_THROW(RepeatString("!£$%^&*()", stringList), std::runtime_error); // illegal name
    ECF_REQUIRE_THROW(RepeatString("AEnum", empty), std::runtime_error);          // empty string list
}

///
/// @brief Verifies that the index and the text value of a string repeat follow each increment through its strings.
///
ECF_TEST_CASE(iterate_over_string_current_index_current_value) {
    using namespace ecf::repeat;
    using namespace std::string_literals;

    RepeatString r("S", {"a"s, "b"s, "c"s});
    ECF_CHECK_EQUAL(r.current_index(), 0L);
    ECF_CHECK_EQUAL(r.current_value(), "a");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "a");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 1L);
    ECF_CHECK_EQUAL(r.current_value(), "b");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "b");
    }
    r.increment();
    ECF_CHECK_EQUAL(r.current_index(), 2L);
    ECF_CHECK_EQUAL(r.current_value(), "c");
    {
        auto value = current_value_as<int>(r);
        ECF_CHECK(!value.has_value());
    }
    {
        auto value = current_value_as<std::string>(r);
        ECF_CHECK(value.has_value() && value.value() == "c");
    }
}

ECF_TEST_SUITE_END() // test_repeat_string

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
