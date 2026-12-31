// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_VariableGeneration)

static void findParentVariableValue(task_ptr t, const std::string& name, const std::string& expected) {
    std::string value;
    ECF_CHECKM(t->findParentVariableValue(name, value),
               {"Task ", t->debugNodePath(), " could not find variable of name ", name});
    //   if (expected.empty()) std::cout << name  << " = " << value << "\n";
    if (!expected.empty()) {
        ECF_CHECKM(value == expected,
                   {"From task ",
                    t->debugNodePath(),
                    " for variable ",
                    name,
                    " expected value ",
                    expected,
                    " but found ",
                    value});
    }
}

///
/// @brief Verifies that a task finds the generated variables of itself, its families, its suite and their repeats,
///        checking the values that do not depend on the date or the process.
///
ECF_TEST_CASE(test_generated_variables) {
    task_ptr t;

    Defs defs;
    {

        suite_ptr suite = defs.add_suite("suite");
        suite->addRepeat(RepeatInteger("RepeatInteger", 10, 20, 1));

        family_ptr fam = suite->add_family("f");
        fam->addRepeat(RepeatDate("YMD", 20090101, 20091231, 1));

        t = fam->add_family("f2")->add_task("t");
        std::vector<std::string> stringList;
        stringList.reserve(3);
        stringList.emplace_back("AA");
        stringList.emplace_back("BB");
        stringList.emplace_back("CC");
        t->addRepeat(RepeatEnumerated("AEnum", stringList));
    }

    // Generate variables, needed since,findParentVariableValue also serach's the generated variables
    defs.beginAll();

    // Check Submittable generated variables
    findParentVariableValue(t, "TASK", "t");
    findParentVariableValue(t, ecf::environment::ECF_RID, "");
    findParentVariableValue(t, ecf::environment::ECF_TRYNO, "0");
    findParentVariableValue(t, ecf::environment::ECF_NAME, "/suite/f/f2/t");
    findParentVariableValue(t, ecf::environment::ECF_PASS, "");
    findParentVariableValue(t, ecf::environment::ECF_JOB, "./suite/f/f2/t.job0");
    findParentVariableValue(t, ecf::environment::ECF_JOBOUT, "./suite/f/f2/t.0");
    findParentVariableValue(t, ecf::environment::ECF_SCRIPT, "./suite/f/f2/t.ecf");

    // Check Family generated variables
    findParentVariableValue(t, "FAMILY", "f/f2");
    findParentVariableValue(t, "FAMILY1", "f2");

    // Check Suite generated variables
    findParentVariableValue(t, "SUITE", "suite");
    findParentVariableValue(t, "YYYY", "");
    findParentVariableValue(t, "DOW", "");
    findParentVariableValue(t, "DOY", "");
    findParentVariableValue(t, "DATE", "");
    findParentVariableValue(t, "DAY", "");
    findParentVariableValue(t, "DD", "");
    findParentVariableValue(t, "MM", "");
    findParentVariableValue(t, "MONTH", "");
    findParentVariableValue(t, "ECF_DATE", "");
    findParentVariableValue(t, "ECF_CLOCK", "");
    findParentVariableValue(t, "ECF_TIME", "");
    findParentVariableValue(t, "ECF_JULIAN", "");

    // Test repeat generated variables
    findParentVariableValue(t, "AEnum", "AA");
    findParentVariableValue(t, "YMD", "20090101");
    findParentVariableValue(t, "YMD_YYYY", "2009");
    findParentVariableValue(t, "YMD_MM", "01");
    findParentVariableValue(t, "YMD_DD", "01");
    findParentVariableValue(t, "YMD_DOW", "4");
    findParentVariableValue(
        t, "YMD_JULIAN", ecf::convert_to<std::string>(ecf::CalendarDate(20090101).as_julian_day().value()));
    findParentVariableValue(t, "RepeatInteger", "10");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
