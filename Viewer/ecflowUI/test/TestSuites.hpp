// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <vector>

#include <QMetaObject>

///
/// @brief A test class of ecFlowUI, run by the test executable.
///
struct TestSuite
{
    const QMetaObject* meta;           ///< The meta-object of the class, which knows its test functions.
    int (*run)(int argc, char** argv); ///< Runs the class with the arguments given, as Qt Test reads them.
};

///
/// @brief Returns the test classes of ecFlowUI, in the order in which they run.
///
/// @return The test classes.
///
const std::vector<TestSuite>& test_suites();

///
/// @brief Returns the arguments of the test executable that apply to a test class.
///
/// @details An argument naming a test function of any class (`name` or `name:data`) selects that function, and is
///          given to its class only; every other argument is given to every class, as is the value following an
///          option of Qt Test that takes one (as `-o <file>`), whatever it names.
///
/// @param[in] suite The test class.
/// @param[in] argc The number of arguments of the test executable.
/// @param[in] argv The arguments of the test executable, the first being its name.
/// @return The arguments for the class, or no value when functions are selected and the class holds none of them.
///
std::optional<std::vector<char*>> arguments_for(const TestSuite& suite, int argc, char** argv);
