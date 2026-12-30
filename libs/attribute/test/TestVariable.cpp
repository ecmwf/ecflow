// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cstdio>
#include <iostream>

#include "ecflow/attribute/Variable.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_Variable)

///
/// @brief Verifies that a variable keeps new lines in its value and prints them as escape sequences, and that an empty
///        value is printed as empty quotes.
///
ECF_TEST_CASE(test_multi_line_variable_values) {
    struct tc
    {
        std::string name;
        std::string value;
        std::string expected;
    };

    auto values = std::vector<tc>{{"name", "value", "edit name 'value'"},
                                  {"name", "", "edit name ''"},
                                  {"name", "value\n", "edit name 'value\\n'"},
                                  {"name", "val1\nxxx\nval2", "edit name 'val1\\nxxx\\nval2'"}};

    for (const auto& [name, value, expected] : values) {
        auto variable = Variable::new_variable(name, value);

        {
            auto actual = variable.name();
            ECF_CHECKM(actual == name, {"expected name '", name, "', but found '", actual, "'"});
        }
        {
            auto actual = variable.value();
            ECF_CHECKM(actual == value, {"expected value '", value, "', but found '", actual, "'"});
        }
        {
            auto actual = variable.toString();
            ECF_CHECKM(actual == expected, {"expected '", expected, "', but found '", actual, "'"});
        }
    }
}

///
/// @brief Verifies that the integer value of a variable ignores leading zeros, and is zero when the text is empty or
///        not a number.
///
ECF_TEST_CASE(test_variable_integer_value) {
    struct tc
    {
        std::string value;
        int expected;
    };

    auto values = std::vector<tc>{{"sdsd", 0},
                                  {"0fred0", 0},
                                  {"fted", 0},
                                  {"%value%", 0},
                                  {"a", 0},
                                  {"", 0},
                                  {"0", 0},
                                  {"00", 0},
                                  {"000", 0},
                                  {"0000", 0},
                                  {"0000000000000", 0},
                                  {"0100", 100},
                                  {"0001", 1},
                                  {"2359", 2359}};

    for (const auto& [value, expected] : values) {
        auto variable = Variable::new_variable("name", value);
        auto actual   = variable.value<int>();
        ECF_CHECKM(actual == expected, {"expected '0' but found ", actual, " for ", value});
    }
}

///
/// @brief Verifies that a variable holding a time as four digits gives the matching integer, for every minute of the
///        day.
///
ECF_TEST_CASE(test_variable_time_value) {
    std::array<char, 255> smstime;
    for (int h = 0; h < 24; h++) {
        for (int m = 0; m < 60; m++) {
            int output_written = snprintf(smstime.data(), smstime.size(), "%02d%02d", h, m);
            ECF_CHECKM(output_written == 4, {" expected size 4 but found ", output_written});
            auto variable = Variable::new_variable("name", smstime.data());

            int actual   = variable.value<int>();
            int expected = stoi(std::string(smstime.data(), smstime.size()));

            ECF_CHECKM(actual == expected, {"expected '", expected, "' but found '", actual, "'"});
        }
    }
}

///
/// @brief Verifies that a default-constructed variable is empty, with an empty name and value, and has the integer
///        value zero.
///
ECF_TEST_CASE(test_variable_default_construction) {
    const Variable variable;
    ECF_CHECK(variable.empty());
    ECF_CHECK(variable.name().empty());
    ECF_CHECK(variable.value().empty());
    ECF_CHECK_EQUAL(variable.value<int>(), 0);
    ECF_CHECK_EQUAL(variable.toString(), "edit  ''");
}

///
/// @brief Verifies that a variable constructed with a name and a value returns both and is not empty.
///
ECF_TEST_CASE(test_variable_parameterized_construction) {
    const Variable variable("name", "value");
    ECF_CHECK(!variable.empty());
    ECF_CHECK_EQUAL(variable.name(), "name");
    ECF_CHECK_EQUAL(variable.value(), "value");
}

///
/// @brief Verifies that new_variable accepts names with letters, digits, dots and underscores, including a leading
///        underscore.
///
ECF_TEST_CASE(test_variable_new_variable_valid_names) {
    auto valid_names = std::vector<std::string>{"name", "_name", "name.with.dots", "name123", "Name_1"};

    for (const auto& name : valid_names) {
        auto variable = Variable::new_variable(name, "value");
        ECF_CHECK_EQUAL(variable.name(), name);
        ECF_CHECK_EQUAL(variable.value(), "value");
    }
}

///
/// @brief Verifies that new_variable refuses a name that is empty, starts with a dot, or contains a dash, a space or an
///        exclamation mark.
///
ECF_TEST_CASE(test_variable_new_variable_invalid_names) {
    auto invalid_names = std::vector<std::string>{"", ".name", "name-with-dash", "name with space", "name!"};

    for (const auto& name : invalid_names) {
        ECF_CHECK_THROW(Variable::new_variable(name, "value"), std::runtime_error);
    }
}

///
/// @brief Verifies that set_name changes the name of a variable and keeps its value.
///
ECF_TEST_CASE(test_variable_set_name) {
    auto variable = Variable::new_variable("old_name", "value");
    variable.set_name("new_name");
    ECF_CHECK_EQUAL(variable.name(), "new_name");
    ECF_CHECK_EQUAL(variable.value(), "value");
}

///
/// @brief Verifies that set_name refuses an invalid or empty name, and that a refused name leaves the variable
///        unchanged.
///
ECF_TEST_CASE(test_variable_set_name_invalid_is_noop) {
    auto variable = Variable::new_variable("name", "value");
    ECF_CHECK_THROW(variable.set_name(".name"), std::runtime_error);
    ECF_CHECK_EQUAL(variable.name(), "name");
    ECF_CHECK_EQUAL(variable.value(), "value");

    ECF_CHECK_THROW(variable.set_name(""), std::runtime_error);
}

///
/// @brief Verifies that set_value changes the value of a variable and keeps its name.
///
ECF_TEST_CASE(test_variable_set_value) {
    auto variable = Variable::new_variable("name", "old_value");
    variable.set_value("new_value");
    ECF_CHECK_EQUAL(variable.value(), "new_value");
    ECF_CHECK_EQUAL(variable.name(), "name");
}

///
/// @brief Verifies that assigning through value_by_ref changes the value of the variable.
///
ECF_TEST_CASE(test_variable_value_by_ref) {
    auto variable           = Variable::new_variable("name", "value");
    variable.value_by_ref() = "modified";
    ECF_CHECK_EQUAL(variable.value(), "modified");
}

///
/// @brief Verifies that variables are equal only when both name and value are the same, and that two empty variables
///        are equal.
///
ECF_TEST_CASE(test_variable_equality) {
    Variable a("name", "value");
    Variable b("name", "value");
    Variable c("other", "value");
    Variable d("name", "other");
    Variable e;
    Variable f;

    ECF_CHECK(a == b);
    ECF_CHECK(e == f);
    ECF_CHECK(!(a == c));
    ECF_CHECK(!(a == d));
    ECF_CHECK(!(a == e));
}

///
/// @brief Verifies that variables are ordered by name only, regardless of their value.
///
ECF_TEST_CASE(test_variable_less_than) {
    Variable a("a", "x");
    Variable b("b", "y");
    Variable c("a", "z");

    ECF_CHECK(a < b);
    ECF_CHECK(!(b < a));
    ECF_CHECK(!(a < c));
    ECF_CHECK(!(a < a));
}

///
/// @brief Verifies that the dump of a variable shows its definition followed by its integer value.
///
ECF_TEST_CASE(test_variable_dump) {
    auto variable = Variable::new_variable("name", "123");
    ECF_CHECK_EQUAL(variable.dump(), "edit name '123' value(123)");
}

///
/// @brief Verifies that writing a variable appends its definition to the existing text.
///
ECF_TEST_CASE(test_variable_write_appends) {
    auto variable      = Variable::new_variable("name", "value");
    std::string buffer = "prefix ";
    variable.write(buffer);
    ECF_CHECK_EQUAL(buffer, "prefix edit name 'value'");
}

///
/// @brief Verifies that is_valid_variable_name accepts a valid name without a message, and refuses an empty name or one
///        with a leading dot, for which it gives a message.
///
ECF_TEST_CASE(test_variable_is_valid_variable_name) {
    std::string msg;

    ECF_CHECK(Variable::is_valid_variable_name("valid_name", msg));
    ECF_CHECK(msg.empty());

    ECF_CHECK(!Variable::is_valid_variable_name(".name", msg));
    ECF_CHECK(!msg.empty());

    ECF_CHECK(!Variable::is_valid_variable_name("", msg));
}

///
/// @brief Verifies that EMPTY always returns the same variable, with an empty name and value.
///
ECF_TEST_CASE(test_variable_empty_singleton) {
    const Variable& empty1 = Variable::EMPTY();
    const Variable& empty2 = Variable::EMPTY();

    ECF_CHECK(empty1.empty());
    ECF_CHECK(empty2.empty());
    ECF_CHECK(&empty1 == &empty2);
    ECF_CHECK_EQUAL(empty1.name(), "");
    ECF_CHECK_EQUAL(empty1.value(), "");
}

///
/// @brief Verifies that a variable map gives access to its variables by name and by iteration, sets the value of all of
///        them, and throws for an unknown name.
///
ECF_TEST_CASE(test_variable_map) {
    VariableMap map(Variable("a", "1"), Variable("b", "2"));
    ECF_CHECK(!map.empty());
    ECF_CHECK_EQUAL(map.size(), 2);

    ECF_CHECK_EQUAL(map["a"].name(), "a");
    ECF_CHECK_EQUAL(map["a"].value(), "1");
    ECF_CHECK_EQUAL(map["b"].name(), "b");
    ECF_CHECK_EQUAL(map["b"].value(), "2");

    map.set_value("X");
    ECF_CHECK_EQUAL(map["a"].value(), "X");
    ECF_CHECK_EQUAL(map["b"].value(), "X");

    ECF_CHECK_THROW(static_cast<void>(map["c"]), std::runtime_error);

    size_t count = 0;
    for (const auto& var : map) {
        ECF_CHECK(!var.empty());
        ++count;
    }
    ECF_CHECK_EQUAL(count, 2);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
