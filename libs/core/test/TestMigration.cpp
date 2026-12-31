// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/DState.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/NState.hpp"
#include "ecflow/core/TimeSeries.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Migration)

// If you are updating the tests, *MAKE SURE* to check out test/data/migration/* files
// #define UPDATE_TESTS 1

///
/// @brief Verifies that time slots, time series, a calendar and states saved with cereal 1.2.2 are restored with the
///        expected values.
///
ECF_TEST_CASE(test_migration_restore_cereal) {
    std::string file_name = File::test_data("libs/core/test/data/migration/", "libs/core");

    // Note: default calendar constructor will init with current time: Hence set for comparison
    Calendar calendar;
    auto theDate = ecf::Date(2011, 2, 10);
    auto time    = ecf::Instant(theDate, ecf::Duration::of_hours(23) + ecf::Duration::of_minutes(59));
    calendar.init(time, Calendar::REAL); // Calendar type is derived from the clock attribute & hence is not persisted

    DebugEquality debug_equality; // only as affect in DEBUG build

    std::string cereal_version = "_1_2_2_";

#ifdef UPDATE_TESTS
    doSave<TimeSlot>(file_name + "timeslot_default_constructor" + cereal_version);
    doSave<TimeSeries>(file_name + "timeseries_default_constructor" + cereal_version);
    doSave<Calendar>(file_name + "calendar" + cereal_version, calendar);
    doSave(file_name + "timeslot" + cereal_version + "11", TimeSlot(1, 1));
    doSave(file_name + "timeslot" + cereal_version + "9959", TimeSlot(99, 59));
    doSave(file_name + "timeseries" + cereal_version + "1010", TimeSeries(TimeSlot(10, 10)));
    doSave(file_name + "dstate" + cereal_version, DState());
    doSave(file_name + "nstate" + cereal_version, NState());
#else
    do_restore<TimeSlot>(file_name + "timeslot_default_constructor" + cereal_version, TimeSlot());
    do_restore<TimeSeries>(file_name + "timeseries_default_constructor" + cereal_version, TimeSeries());
    do_restore<Calendar>(file_name + "calendar" + cereal_version, calendar);
    do_restore<TimeSlot>(file_name + "timeslot" + cereal_version + "11", TimeSlot(1, 1));
    do_restore<TimeSlot>(file_name + "timeslot" + cereal_version + "9959", TimeSlot(99, 59));
    do_restore<TimeSeries>(file_name + "timeseries" + cereal_version + "1010", TimeSeries(TimeSlot(10, 10)));
    do_restore<DState>(file_name + "dstate" + cereal_version, DState());
    do_restore<NState>(file_name + "nstate" + cereal_version, NState());
#endif
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
