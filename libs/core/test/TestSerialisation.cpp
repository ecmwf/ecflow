// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/TimeSeries.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

static std::string fileName = "test.txt";

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Serialisation)

///
/// @brief Verifies that a default calendar is equal to its copy saved to a file and restored.
///
ECF_TEST_CASE(test_calendar_serialisation) {
    Calendar cal;
    doSaveAndRestore(fileName, cal);
}

///
/// @brief Verifies that a time slot survives a save and restore, when it is default constructed, 01:01 or 99:59.
///
ECF_TEST_CASE(test_TimeSlot_serialisation) {
    { doSaveAndRestore<TimeSlot>(fileName); }

    {
        TimeSlot saved(1, 1);
        doSaveAndRestore(fileName, saved);
    }

    {
        TimeSlot saved(99, 59);
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a time series survives a save and restore, when it is default constructed, a single slot, or a
///        range with an increment.
///
ECF_TEST_CASE(test_TimeSeries_serialisation) {
    { doSaveAndRestore<TimeSeries>(fileName); }
    {
        TimeSeries saved = TimeSeries(TimeSlot(10, 10));
        doSaveAndRestore(fileName, saved);
    }
    {
        TimeSeries saved = TimeSeries(TimeSlot(0, 0), TimeSlot(10, 10), TimeSlot(0, 10));
        doSaveAndRestore(fileName, saved);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
