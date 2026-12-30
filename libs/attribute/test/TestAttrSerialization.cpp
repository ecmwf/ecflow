// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/attribute/ClockAttr.hpp"
#include "ecflow/attribute/CronAttr.hpp"
#include "ecflow/attribute/DateAttr.hpp"
#include "ecflow/attribute/DayAttr.hpp"
#include "ecflow/attribute/GenericAttr.hpp"
#include "ecflow/attribute/LateAttr.hpp"
#include "ecflow/attribute/NodeAttr.hpp"
#include "ecflow/attribute/QueueAttr.hpp"
#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/attribute/TimeAttr.hpp"
#include "ecflow/attribute/TodayAttr.hpp"
#include "ecflow/attribute/Variable.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/attribute/ZombieAttr.hpp"
#include "ecflow/core/Calendar.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

// Globals used throughout the test
static std::string fileName = "test.txt";

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_AttrSerialization)

///
/// @brief Verifies that a default-constructed attribute of each kind, from VerifyAttr to GenericAttr, is equal to the
///        original after being saved and restored.
///
ECF_TEST_CASE(test_AttrDefaultConstructor_serialisation) {
    doSaveAndRestore<VerifyAttr>(fileName);
    doSaveAndRestore<TodayAttr>(fileName);
    doSaveAndRestore<TimeAttr>(fileName);
    doSaveAndRestore<RepeatDate>(fileName);
    doSaveAndRestore<RepeatDateList>(fileName);
    doSaveAndRestore<RepeatDateTimeList>(fileName);
    doSaveAndRestore<RepeatInteger>(fileName);
    doSaveAndRestore<RepeatEnumerated>(fileName);
    doSaveAndRestore<RepeatString>(fileName);
    doSaveAndRestore<LateAttr>(fileName);
    doSaveAndRestore<DayAttr>(fileName);
    doSaveAndRestore<DateAttr>(fileName);
    doSaveAndRestore<CronAttr>(fileName);
    doSaveAndRestore<ClockAttr>(fileName);
    doSaveAndRestore<AutoCancelAttr>(fileName);
    doSaveAndRestore<AutoArchiveAttr>(fileName);
    doSaveAndRestore<Label>(fileName);
    doSaveAndRestore<Variable>(fileName);
    doSaveAndRestore<Event>(fileName);
    doSaveAndRestore<Meter>(fileName);
    doSaveAndRestore<ZombieAttr>(fileName);
    doSaveAndRestore<QueueAttr>(fileName);
    doSaveAndRestore<GenericAttr>(fileName);
}

///
/// @brief Verifies that a verify attribute with a state and an expected count is unchanged after being saved and
///        restored.
///
ECF_TEST_CASE(test_VerifyAttr_serialisation) {
    VerifyAttr saved(NState::COMPLETE, 10);
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a today attribute, with either a single time slot or a range with an increment, is unchanged
///        after being saved and restored.
///
ECF_TEST_CASE(test_TodayAttr_serialisation) {
    {
        TodayAttr saved(TimeSlot(10, 12));
        doSaveAndRestore(fileName, saved);
    }
    {
        TodayAttr saved(TimeSlot(0, 0), TimeSlot(10, 12), TimeSlot(1, 0));
        doSaveAndRestore(fileName, saved);
    }
    {
        TodayAttr saved(TimeSeries(TimeSlot(10, 12)));
        doSaveAndRestore(fileName, saved);
    }
    {
        TodayAttr saved(TimeSeries(TimeSlot(10, 12)));
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a time attribute, with either a single time slot or a range with an increment, is unchanged
///        after being saved and restored.
///
ECF_TEST_CASE(test_TimeAttr_serialisation) {
    {
        TimeAttr saved(TimeSlot(10, 12));
        doSaveAndRestore(fileName, saved);
    }
    {
        TimeAttr saved(TimeSlot(0, 0), TimeSlot(10, 12), TimeSlot(1, 0));
        doSaveAndRestore(fileName, saved);
    }
    {
        TimeAttr saved(TimeSeries(TimeSlot(10, 12)));
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that date, date list, integer, enumerated and string repeats are unchanged after being saved and
///        restored, both directly and inside the Repeat wrapper.
///
ECF_TEST_CASE(test_RepeatAttr_serialisation) {
    {
        RepeatDate saved("varname", 20101210, 20101230, 3);
        doSaveAndRestore(fileName, saved);
    }
    {
        RepeatDateList saved("varname", {19990101, 19990103});
        doSaveAndRestore(fileName, saved);
    }
    {
        RepeatInteger saved("varname", 0, 10, 1);
        doSaveAndRestore(fileName, saved);
    }
    {
        std::vector<std::string> theVec;
        theVec.emplace_back("a");
        theVec.emplace_back("b");
        RepeatEnumerated saved = RepeatEnumerated("varname", theVec);
        doSaveAndRestore(fileName, saved);
    }
    {
        std::vector<std::string> theVec;
        theVec.emplace_back("a");
        RepeatString saved = RepeatString("varname", theVec);
        doSaveAndRestore(fileName, saved);
    }

    {
        Repeat saved(RepeatDate("varname", 20101210, 20101230, 3));
        doSaveAndRestore(fileName, saved);
    }
    {
        Repeat saved(RepeatDateList("varname", {19990101, 19990103}));
        doSaveAndRestore(fileName, saved);
    }
    {
        Repeat saved(RepeatInteger("varname", 0, 10, 1));
        doSaveAndRestore(fileName, saved);
    }
    {
        std::vector<std::string> theVec;
        theVec.emplace_back("a");
        theVec.emplace_back("b");
        Repeat saved(RepeatEnumerated("varname", theVec));
        doSaveAndRestore(fileName, saved);
    }
    {
        std::vector<std::string> theVec;
        theVec.emplace_back("a");
        Repeat saved(RepeatString("varname", theVec));
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a late attribute with submitted, active and relative complete times is unchanged after being
///        saved and restored.
///
ECF_TEST_CASE(test_LateAttr_serialisation) {
    LateAttr saved;
    saved.addSubmitted(TimeSlot(10, 12));
    saved.addActive(TimeSlot(10, 12));
    saved.addComplete(TimeSlot(10, 12), true);
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a day attribute is unchanged after being saved and restored, for every day of the week.
///
ECF_TEST_CASE(test_DayAttr_serialisation) {
    std::vector<DayAttr::Day_t> dvec;
    dvec.push_back(DayAttr::SUNDAY);
    dvec.push_back(DayAttr::MONDAY);
    dvec.push_back(DayAttr::TUESDAY);
    dvec.push_back(DayAttr::WEDNESDAY);
    dvec.push_back(DayAttr::THURSDAY);
    dvec.push_back(DayAttr::FRIDAY);
    dvec.push_back(DayAttr::SATURDAY);
    for (auto& d : dvec) {
        DayAttr saved(d);
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a date attribute with an explicit day, month and year is unchanged after being saved and
///        restored.
///
ECF_TEST_CASE(test_DateAttr_serialisation) {
    DateAttr saved(1, 1, 2010);
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a cron with week days, days of the month, months and a time range is unchanged after being
///        saved and restored.
///
ECF_TEST_CASE(test_CronAttr_serialisation) {
    CronAttr saved;
    std::vector<int> weekDays;
    weekDays.push_back(1);
    weekDays.push_back(2);
    std::vector<int> daysOfMonth;
    daysOfMonth.push_back(1);
    daysOfMonth.push_back(2);
    std::vector<int> months;
    months.push_back(1);
    months.push_back(2);
    saved.addWeekDays(weekDays);
    saved.addDaysOfMonth(daysOfMonth);
    saved.addMonths(months);
    saved.addTimeSeries(TimeSlot(0, 0), TimeSlot(20, 0), TimeSlot(0, 1));

    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a clock attribute, with either a date and a gain or the current time, is unchanged after being
///        saved and restored.
///
ECF_TEST_CASE(test_ClockAttr_serialisation) {
    {
        ClockAttr saved(false);
        saved.date(1, 1, 2009);
        saved.set_gain_in_seconds(3600);

        doSaveAndRestore(fileName, saved);
    }
    {
        ClockAttr saved(Calendar::second_clock_time());
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that an autocancel attribute, given in days or as a relative time, is unchanged after being saved
///        and restored.
///
ECF_TEST_CASE(test_AutoCancelAttr_serialisation) {
    {
        AutoCancelAttr saved(100);
        doSaveAndRestore(fileName, saved);
    }
    {
        AutoCancelAttr saved(TimeSlot(12, 10), true);
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that an autoarchive attribute, given in days or as a relative time, with and without the idle
///        option, is unchanged after being saved and restored.
///
ECF_TEST_CASE(test_AutoArchiveAttr_serialisation) {
    {
        AutoArchiveAttr saved(100);
        doSaveAndRestore(fileName, saved);
    }
    {
        AutoArchiveAttr saved(100, true /*idle*/);
        doSaveAndRestore(fileName, saved);
    }
    {
        AutoArchiveAttr saved(TimeSlot(12, 10), true, false /*idle*/);
        doSaveAndRestore(fileName, saved);
    }
    {
        AutoArchiveAttr saved(TimeSlot(12, 10), true, true /*idle*/);
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a label with a name and a value is unchanged after being saved and restored.
///
ECF_TEST_CASE(test_Label_serialisation) {
    {
        Label saved("labelName", "some text");
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a variable whose value contains spaces and an equals sign is unchanged after being saved and
///        restored.
///
ECF_TEST_CASE(test_Variable_serialisation) {
    auto saved = Variable::new_variable("varname", "var value 123 12 =");
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that an event is unchanged after being saved and restored, with a number only, with a name, and with
///        either initial value.
///
ECF_TEST_CASE(test_Event_serialisation) {
    {
        Event saved(3);
        doSaveAndRestore(fileName, saved);
    }
    {
        Event saved(10 + 1, "event_name");
        doSaveAndRestore(fileName, saved);
    }
    {
        Event saved(12, "event_name", true /*init value*/);
        doSaveAndRestore(fileName, saved);
    }
    {
        Event saved(12, "event_name", false /*init value*/);
        doSaveAndRestore(fileName, saved);
    }
}

///
/// @brief Verifies that a meter with a range and a colour change is unchanged after being saved and restored.
///
ECF_TEST_CASE(test_Meter_serialisation) {
    Meter saved("meter", 0, 20, 20);
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a queue attribute with two items is unchanged after being saved and restored.
///
ECF_TEST_CASE(test_queue_serialisation) {
    std::vector<std::string> queue_items;
    queue_items.emplace_back("a");
    queue_items.emplace_back("b");
    QueueAttr saved("queue", queue_items);
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a generic attribute with two values is unchanged after being saved and restored.
///
ECF_TEST_CASE(test_generic_serialisation) {
    std::vector<std::string> queue_items;
    queue_items.emplace_back("a");
    queue_items.emplace_back("b");
    GenericAttr saved("gen1", queue_items);
    doSaveAndRestore(fileName, saved);
}

///
/// @brief Verifies that a zombie attribute with all child commands is unchanged after being saved and restored, for six
///        pairs of zombie type and action.
///
ECF_TEST_CASE(test_zombie_attr_serialisation) {
    std::vector<ecf::Child::CmdType> child_cmds = ecf::Child::list();

    doSaveAndRestore(fileName, ZombieAttr(ecf::Child::USER, child_cmds, ecf::ZombieCtrlAction::FOB, 10));
    doSaveAndRestore(fileName, ZombieAttr(ecf::Child::PATH, child_cmds, ecf::ZombieCtrlAction::FAIL, 10));
    doSaveAndRestore(fileName, ZombieAttr(ecf::Child::ECF, child_cmds, ecf::ZombieCtrlAction::BLOCK, 10));
    doSaveAndRestore(fileName, ZombieAttr(ecf::Child::ECF_PID, child_cmds, ecf::ZombieCtrlAction::REMOVE, 10));
    doSaveAndRestore(fileName, ZombieAttr(ecf::Child::ECF_PID_PASSWD, child_cmds, ecf::ZombieCtrlAction::KILL, 10));
    doSaveAndRestore(fileName, ZombieAttr(ecf::Child::ECF_PASSWD, child_cmds, ecf::ZombieCtrlAction::ADOPT, 10));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
