// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include <boost/test/unit_test.hpp>

#include "PersistHelper.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Memento.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

// ********************************************************************
// These test are used to check that MIGRATE is equivalent to check pt
// MIGRATE will be used for migration from old to new release
// MIGRATE is essentially the defs structure with state.
// The state is written out as comments
// It is loaded like a normal Defs, the parser detects MIGRATE
// and loads the state in.
//
// By default  persistence/MIGRATE *ONLY* writes the state when it not the default.
// Hence the defaults should *NOT* change. These test will change the state
// to a non default value.
//
// Write the Defs with state and the compare with in memory defs
// Write the Defs as check pt an then compare with in memory defs
// Finally compare the two *RELOADED* defs file.
// ********************************************************************

BOOST_AUTO_TEST_SUITE(U_Parser)

BOOST_AUTO_TEST_SUITE(T_MementoPersistAndReload)

BOOST_AUTO_TEST_CASE(test_memento_persist_and_reload) {
    ECF_NAME_THIS_TEST();

    std::vector<ecf::Aspect::Type> aspects;
    bool aspect_only = false;
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        StateMemento memento2(NState::ABORTED);
        defs.set_memento(&memento2, aspects, aspect_only);

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "StateMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        std::pair<NState::State, boost::posix_time::time_duration> state;
        state.first  = NState::ABORTED;
        state.second = boost::posix_time::time_duration(1, 1, 1, 0);
        NodeStateMemento memento(state);
        t->set_memento(&memento, aspects, aspect_only);

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeStateMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        NodeDefStatusDeltaMemento memento(DState::ABORTED);
        t->set_memento(&memento, aspects, aspect_only);

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeDefStatusDeltaMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        SuspendedMemento memento(true);
        t->set_memento(&memento, aspects, aspect_only);

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "SuspendedMemento failed: " << helper.errorMsg());

        SuspendedMemento memento1;
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "SuspendedMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Event event(1);
        NodeEventMemento memento(event);
        t->set_memento(&memento, aspects, aspect_only); // add event

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeEventMemento failed: " << helper.errorMsg());

        event.set_value(true);
        NodeEventMemento memento1(event); // set event
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeEventMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Meter meter("meter", 0, 100);

        NodeMeterMemento memento(meter);
        t->set_memento(&memento, aspects, aspect_only); // add meter

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeMeterMemento failed: " << helper.errorMsg());

        meter.set_value(100);
        NodeMeterMemento memento1(meter); // change meter
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeMeterMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Label label("label", "xxx");

        NodeLabelMemento memento(label);
        t->set_memento(&memento, aspects, aspect_only); // add label;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeLabelMemento failed: " << helper.errorMsg());

        label.set_new_value("yyy");
        NodeLabelMemento memento1(label); // change label
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeLabelMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Expression exp("1 == 0");

        NodeTriggerMemento memento(exp);
        t->set_memento(&memento, aspects, aspect_only); // add trigger;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTriggerMemento failed: " << helper.errorMsg());

        exp.setFree();
        NodeTriggerMemento memento1(exp); // free trigger
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTriggerMemento failed: " << helper.errorMsg());

        exp.clearFree();
        NodeTriggerMemento memento2(exp); // clear trigger
        t->set_memento(&memento2, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTriggerMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Expression exp("1 == 0");

        NodeCompleteMemento memento(exp);
        t->set_memento(&memento, aspects, aspect_only); // add trigger;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeCompleteMemento failed: " << helper.errorMsg());

        exp.setFree();
        NodeCompleteMemento memento1(exp); // free trigger
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeCompleteMemento failed: " << helper.errorMsg());

        exp.clearFree();
        NodeCompleteMemento memento2(exp); // clear trigger
        t->set_memento(&memento2, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeCompleteMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Repeat repeat(RepeatDate("YMD", 20090916, 20090916, 1));

        NodeRepeatMemento memento(repeat);
        t->set_memento(&memento, aspects, aspect_only); // add repeat;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());

        repeat.increment();
        NodeRepeatMemento memento1(repeat); // change repeat
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Repeat repeat(RepeatDateList("YMD", {20090916, 20090916}));

        NodeRepeatMemento memento(repeat);
        t->set_memento(&memento, aspects, aspect_only); // add repeat;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());

        repeat.increment();
        NodeRepeatMemento memento1(repeat); // change repeat
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Instant dt0    = Instant::parse("20240101T000000");
        Instant dt1    = Instant::parse("20240105T000000");
        Duration delta = Duration::parse("1:00:00");
        Repeat repeat(RepeatDateTime("YMDTHMS", dt0, dt1, delta));

        NodeRepeatMemento memento(repeat);
        t->set_memento(&memento, aspects, aspect_only); // add repeat;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());

        repeat.increment();
        NodeRepeatMemento memento1(repeat); // change repeat
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());
    }

    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        using ecf::Instant;
        Instant dt0 = Instant::parse("20240101T000000");
        Instant dt1 = Instant::parse("20240102T120000");
        Instant dt2 = Instant::parse("20240103T060000");
        Repeat repeat(RepeatDateTimeList("YMDTHMS", {dt0, dt1, dt2}));

        NodeRepeatMemento memento(repeat);
        t->set_memento(&memento, aspects, aspect_only); // add repeat;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());

        repeat.increment();
        NodeRepeatMemento memento1(repeat); // change repeat
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeRepeatMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        Limit limit("suiteLimit", 10);

        NodeLimitMemento memento(limit);
        t->set_memento(&memento, aspects, aspect_only); // add limit;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeLimitMemento failed: " << helper.errorMsg());

        std::set<std::string> paths;
        paths.insert("/s1/t1");

        limit.set_state(20, 2, paths);
        NodeLimitMemento memento1(limit); // change limit
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeLimitMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        InLimit inlimit("suiteLimit", "/path/to/node", 2);

        NodeInLimitMemento memento(inlimit);
        t->set_memento(&memento, aspects, aspect_only); // add inlimit only, no state

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeInLimitMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        auto variable = Variable::new_variable("name", "value");

        NodeVariableMemento memento(variable);
        t->set_memento(&memento, aspects, aspect_only); // add variable;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeVariableMemento failed: " << helper.errorMsg());

        variable.set_value("new value");
        NodeVariableMemento memento1(variable); // change variable
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeVariableMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        ecf::LateAttr lateAttr;
        lateAttr.addSubmitted(ecf::TimeSlot(3, 12));
        lateAttr.addActive(ecf::TimeSlot(3, 12));
        lateAttr.addComplete(ecf::TimeSlot(4, 12), true);

        NodeLateMemento memento(lateAttr);
        t->set_memento(&memento, aspects, aspect_only); // add late;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeLateMemento failed: " << helper.errorMsg());

        lateAttr.setLate(true);
        NodeLateMemento memento1(lateAttr); // change late
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeLateMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        ecf::TodayAttr attr(ecf::TimeSlot(10, 12));

        NodeTodayMemento memento(attr);
        t->set_memento(&memento, aspects, aspect_only); // add today;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTodayMemento failed: " << helper.errorMsg());

        attr.setFree();
        NodeTodayMemento memento1(attr); // change today
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTodayMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        ecf::TimeAttr attr(ecf::TimeSlot(10, 12));

        NodeTimeMemento memento(attr);
        t->set_memento(&memento, aspects, aspect_only); // add time;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTimeMemento failed: " << helper.errorMsg());

        attr.setFree();
        NodeTimeMemento memento1(attr); // change time
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeTimeMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        DayAttr attr(DayAttr::MONDAY);

        NodeDayMemento memento(attr);
        t->set_memento(&memento, aspects, aspect_only); // add day;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeDayMemento failed: " << helper.errorMsg());

        attr.setFree();
        NodeDayMemento memento1(attr); // change day
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeDayMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        DateAttr attr(1, 2, 2009);

        NodeDateMemento memento(attr);
        t->set_memento(&memento, aspects, aspect_only); // add date;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeDateMemento failed: " << helper.errorMsg());

        attr.setFree();
        NodeDateMemento memento1(attr); // change date
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeDateMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        ecf::CronAttr attr;
        ecf::TimeSlot start(0, 0);
        ecf::TimeSlot finish(10, 0);
        ecf::TimeSlot incr(0, 5);
        std::vector<int> weekdays;
        for (int i = 0; i < 7; ++i) {
            weekdays.push_back(i);
        }
        std::vector<int> daysOfMonth;
        for (int i = 1; i < 32; ++i) {
            daysOfMonth.push_back(i);
        }
        std::vector<int> months;
        for (int i = 1; i < 13; ++i) {
            months.push_back(i);
        }
        attr.addTimeSeries(start, finish, incr);
        attr.addWeekDays(weekdays);
        attr.addDaysOfMonth(daysOfMonth);
        attr.addMonths(months);

        NodeCronMemento memento(attr);
        t->set_memento(&memento, aspects, aspect_only); // add cron;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeCronMemento failed: " << helper.errorMsg());

        attr.setFree();
        NodeCronMemento memento1(attr); // change cron
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeCronMemento failed: " << helper.errorMsg());
    }

    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        std::vector<ecf::Child::CmdType> child_cmds = ecf::Child::list();

        ZombieAttr attr(ecf::Child::USER, child_cmds, ecf::ZombieCtrlAction::FOB, 10);

        NodeZombieMemento memento(attr);
        t->set_memento(&memento, aspects, aspect_only); // add zombie;

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodeZombieMemento failed: " << helper.errorMsg());
    }
    {
        Defs defs;
        suite_ptr suite = defs.add_suite("s1");
        node_ptr t      = suite->add_task("t1");

        NodePersonaMemento memento(ecf::PersonaAttr::create("alice"));
        t->set_memento(&memento, aspects, aspect_only); // add the Persona
        BOOST_REQUIRE(t->get_persona() != nullptr);
        BOOST_CHECK_EQUAL(t->get_persona()->user(), "alice");

        PersistHelper helper;
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodePersonaMemento failed: " << helper.errorMsg());

        NodePersonaMemento memento1(ecf::PersonaAttr::create("bob")); // change the Persona
        t->set_memento(&memento1, aspects, aspect_only);
        BOOST_REQUIRE(t->get_persona() != nullptr);
        BOOST_CHECK_EQUAL(t->get_persona()->user(), "bob");
        BOOST_CHECK_MESSAGE(helper.test_state_persist_and_reload_with_checkpt(defs),
                            "NodePersonaMemento failed: " << helper.errorMsg());

        // The memento itself survives a round trip through its serialised form, and announces its aspect
        std::string archive;
        {
            std::shared_ptr<Memento> saved = std::make_shared<NodePersonaMemento>(ecf::PersonaAttr::create("charlie"));
            ecf::save_as_string(archive, saved);
        }
        std::shared_ptr<Memento> restored;
        ecf::restore_from_string(archive, restored);
        BOOST_REQUIRE(dynamic_cast<NodePersonaMemento*>(restored.get()));
        std::vector<ecf::Aspect::Type> restored_aspects;
        t->set_memento(dynamic_cast<NodePersonaMemento*>(restored.get()), restored_aspects, true);
        BOOST_CHECK(restored_aspects == std::vector<ecf::Aspect::Type>{ecf::Aspect::PERSONA});
        t->set_memento(dynamic_cast<NodePersonaMemento*>(restored.get()), restored_aspects, false);
        BOOST_REQUIRE(t->get_persona() != nullptr);
        BOOST_CHECK_EQUAL(t->get_persona()->user(), "charlie");

        // A memento without a Persona (a removed Persona) survives the round trip, and removes the Persona
        {
            std::shared_ptr<Memento> saved = std::make_shared<NodePersonaMemento>();
            ecf::save_as_string(archive, saved);
        }
        restored.reset();
        ecf::restore_from_string(archive, restored);
        BOOST_REQUIRE(dynamic_cast<NodePersonaMemento*>(restored.get()));
        t->set_memento(dynamic_cast<NodePersonaMemento*>(restored.get()), restored_aspects, false);
        BOOST_CHECK(t->get_persona() == nullptr);

        // An archive marking the Persona present without holding it is refused, rather than installing an empty one
        const std::string absent = "\"present_\": false";
        BOOST_REQUIRE(archive.find(absent) != std::string::npos);
        archive.replace(archive.find(absent), absent.size(), "\"present_\": true");
        restored.reset();
        BOOST_CHECK_THROW(ecf::restore_from_string(archive, restored), std::exception);
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
