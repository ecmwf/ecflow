// SPDX-FileCopyrightText: 2023- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/attribute/Variable.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_VariableMap)

///
/// @brief Verifies that a default-constructed variable map is empty and has size zero.
///
ECF_TEST_CASE(test_variablemap_is_able_to_create_empty_variable_map) {
    VariableMap empty;

    ECF_CHECK(empty.empty());
    ECF_CHECK(empty.size() == 0);
}

///
/// @brief Verifies that a variable map built from three variables is not empty and has size three.
///
ECF_TEST_CASE(test_variablemap_is_able_to_create_variable_map) {
    VariableMap variables{
        Variable::new_variable("n1", "v1"), Variable::new_variable("n2", "v2"), Variable::new_variable("n3", "v3")};

    ECF_CHECK(!variables.empty());
    ECF_CHECK(variables.size() == 3);
}

///
/// @brief Verifies that set_value on a variable map gives the same value to every variable.
///
ECF_TEST_CASE(test_variablemap_is_able_set_value_to_all_variables_in_variable_map) {
    VariableMap variables{
        Variable::new_variable("n1", "v1"), Variable::new_variable("n2", "v2"), Variable::new_variable("n3", "v3")};

    std::string value = "some large value just for precaution!";
    // set value of all variables
    variables.set_value(value);

    for (const auto& variable : variables) {
        ECF_CHECK(variable.value() == value);
    }
}

///
/// @brief Verifies that looking up a name in a variable map returns the variable with that name and its value.
///
ECF_TEST_CASE(test_variablemap_is_able_to_access_variable_in_variable_map) {
    VariableMap variables{
        Variable::new_variable("n1", "v1"), Variable::new_variable("n2", "v2"), Variable::new_variable("n3", "v3")};

    const Variable& variable = variables["n1"];

    ECF_CHECK(variable.name() == "n1");
    ECF_CHECK(variable.value() == "v1");
}

///
/// @brief Verifies that looking up a name that is not in a variable map throws a runtime error.
///
ECF_TEST_CASE(test_variablemap_throws_when_accessing_inexistent_variable_in_variable_map) {
    VariableMap variables{
        Variable::new_variable("n1", "v1"), Variable::new_variable("n2", "v2"), Variable::new_variable("n3", "v3")};

    Variable found;
    ECF_CHECK_EXCEPTION(found = variables["nX"], std::runtime_error, [](const std::runtime_error& e) { return true; });
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
