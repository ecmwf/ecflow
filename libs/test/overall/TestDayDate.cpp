// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <fstream>
#include <iostream>

#include "ServerTestHarness.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Test)

ECF_TEST_SUITE(T_DayDate)

///
/// @brief Verifies that tasks of a family with a day and a time just before midnight still run when their triggers are
///        satisfied after midnight.
///
ECF_TEST_CASE(test_day_at_midnight) {
    // See ECFLOW-337 versus ECFLOW-1550
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // SLOW SYSTEMS
    // for each time attribute leave GAP of 3 * job submission interval
    // on slow systems submitted->active->complete > TestFixture::job_submission_interval()
    // Also the task duration must be greater than job_submission_interval,  otherwise
    // we will get multiple invocation for the same time step

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_time_real_series
    //  edit SLEEPTIME 1
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <date>
    //  family family
    //     day  monday
    //     time 23:59
    //     task t1
    //     task t2   # will stray into Tuesday but should still run
    //     task t3   # will stray into Tuesday but should still run
    //     endfamily
    // endsuite
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_day_at_midnight");
        ClockAttr clockAttr(
            boost::posix_time::ptime(boost::gregorian::date(2019, 9, 9), boost::posix_time::time_duration(23, 58, 0)),
            false); // Monday @ 23:58
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        fam->addTime(ecf::TimeAttr("23:59"));
        fam->addDay(DayAttr(DayAttr::MONDAY));
        fam->add_task("t1")->addVerify(VerifyAttr(NState::COMPLETE, 1));

        task_ptr t2 = fam->add_task("t2");
        t2->addVerify(VerifyAttr(NState::COMPLETE, 1));
        t2->add_trigger("t1 == complete");

        task_ptr t3 = fam->add_task("t3");
        t3->addVerify(VerifyAttr(NState::COMPLETE, 1));
        t3->add_trigger("t2 == complete");
    }
    // cout << "\n" << theDefs;

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_day_at_midnight.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that tasks of a family with a date and a time just before midnight still run when their triggers are
///        satisfied after midnight.
///
ECF_TEST_CASE(test_date_at_midnight) {
    // See ECFLOW-337 versus ECFLOW-1550
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_time_real_series
    //  edit SLEEPTIME 1
    //  edit ECF_INCLUDE $ECF_HOME/includes
    //  clock real <date>
    //  family family
    //     date 9.9.2019 # Monday
    //     time 23:59
    //     task t1
    //     task t2   # will stray into Tuesday but should still run
    //     task t3   # will stray into Tuesday but should still run
    //     endfamily
    // endsuite
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_date_at_midnight");
        ClockAttr clockAttr(
            boost::posix_time::ptime(boost::gregorian::date(2019, 9, 9), boost::posix_time::time_duration(23, 58, 0)),
            false); // Monday @ 23:58
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        fam->addTime(ecf::TimeAttr("23:59"));
        fam->addDate(DateAttr("9.9.2019"));
        fam->add_task("t1")->addVerify(VerifyAttr(NState::COMPLETE, 1));

        task_ptr t2 = fam->add_task("t2");
        t2->addVerify(VerifyAttr(NState::COMPLETE, 1));
        t2->add_trigger("t1 == complete");

        task_ptr t3 = fam->add_task("t3");
        t3->addVerify(VerifyAttr(NState::COMPLETE, 1));
        t3->add_trigger("t2 == complete");
    }
    // cout << "\n" << theDefs;

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_date_at_midnight.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
