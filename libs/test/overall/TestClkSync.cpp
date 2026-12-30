// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unistd.h>

#include "ServerTestHarness.hpp"
#include "TestFixture.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Test)

ECF_TEST_SUITE(T_ClkSync)

///
/// @brief Verifies that a suite with a hybrid clock runs to completion, with the calendar and clock types consistent
///        after each incremental sync.
///
ECF_TEST_CASE(test_clk_sync) {
    // This test is used to test sync'ing of the suite calendars
    // The default clock type is *real*. We will create a suite with a hybrid clock attribute
    // For the suite calendar, we do not persist the clock type(hybrid/real), since this can be
    // obtained from the clock attribute. Hence a hybrid calendar in the server, will arrive as
    // real calendar at the client side. (i.e via the memento). It is then up to the client
    // to update the calendar with clock type stored in the clock attribute.
    // See:void Suite::set_memento( const SuiteCalendarMemento* memento )
    // This test(implicitly) will check that after an incremental sync that suite calendar and
    // suite clock attribute, that both are of the same clock type.
    // This is done in ServerTestHarness via invariant checking.

    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // Create the defs file corresponding to the text below
    // ECF_HOME variable is automatically added by the test harness.
    // ECF_INCLUDE variable is automatically added by the test harness.
    // SLEEPTIME variable is automatically added by the test harness.
    // ECF_CLIENT_EXE_PATH variable is automatically added by the test harness.
    //                     This is substituted in ecf includes
    //                     Allows test to run without requiring installation

    // # Note: we have to use relative paths, since these tests are relocatable
    //  suite test_clk_sync
    //    clock hybrid
    //    task a
    //       meter myMeter 0 100
    //  endsuite
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_clk_sync");
        suite->addClock(ClockAttr(true)); // add hybrid clock
        task_ptr task_a = suite->add_task("a");
        task_a->addMeter(Meter("myMeter", 0, 100, 100));
    }

    // The test harness will create corresponding directory structure & default ecf file
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_clk_sync.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that sync_local with the suite clock option gives the same suite time as a full retrieval of the
///        definition (skipped with ECF_SSL).
///
ECF_TEST_CASE(test_suite_calendar_sync) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // When using ECF_SSL sync is to slow.
    if (ecf::environment::has(ecf::environment::ECF_SSL)) {
        std::cout << " ignore test undel ECF_SSL\n";
        return;
    }

    // Test that sync_local(true), sync's the suite clock/calendar.
    Defs theDefs;
    {
        auto today      = Calendar::second_clock_time();
        suite_ptr suite = theDefs.add_suite("test_suite_calendar_sync");
        family_ptr fam  = suite->add_family("family");
        task_ptr task   = fam->add_task("t1");

        // Do not use hybrid for day dependency as that will force node to complete if days is not the same
        ClockAttr clockAttr(today, false);
        suite->addClock(clockAttr);

        // ** add tomorrow days so that node stays queued, hence EXPECT no job and no output **
        task->addDay(DayAttr(today.date() + boost::gregorian::date_duration(1)));
    }

    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs,
                          ServerTestHarness::testDataDefsLocation("test_suite_calendar_sync.def"),
                          1 /*timeout*/,
                          false /* waitForTestCompletion*/);

    // Get full defs, so that next sync_local does incremental update
    ECF_REQUIREM(TestFixture::client().getDefs() == 0,
                 {CtsApi::get(), " failed should return 0 ", TestFixture::client().errorMsg()});
    std::ostringstream ss;
    ss << "\nStart time"
       << "\n  sync_full: suite time : " << TestFixture::client().defs()->suites()[0]->calendar().toString()
       << " cal_count(" << TestFixture::client().defs()->updateCalendarCount() << ")\n";

    // The server may update the suite calendar BETWEEN the clock sync and the full get below, in which case
    // the full get reports a later suite time. Such an attempt is repeated; a clock sync that reports a stale
    // suite time is still detected, since it fails every attempt.
    constexpr size_t required_matches = 3;
    constexpr size_t max_attempts     = 6;
    size_t matches                    = 0;
    for (size_t i = 0; i < max_attempts && matches < required_matches; i++) {
        // To minimise calendar updates between both requests, avoid a sleep equal to the job submission interval
        sleep(TestFixture::job_submission_interval() + 1); // expect 1 minute increment in suite_time.

        ss << "loop:" << i << "\n";

        ECF_REQUIREM(TestFixture::client().sync_local(true /*sync suite clock*/) == 0,
                     {"sync_local failed should return 0\n", TestFixture::client().errorMsg()});
        auto sync_clock_suiteTime = TestFixture::client().defs()->suites()[0]->calendar().suiteTime();
        ss << "   Sync clock suite time:" << to_simple_string(sync_clock_suiteTime) << " full_sync("
           << TestFixture::client().server_reply().full_sync() << ")" << " in_sync("
           << TestFixture::client().server_reply().in_sync() << ") cal_count("
           << TestFixture::client().defs()->updateCalendarCount() << ")\n";

        // suiteVec is now invalidated
        ECF_REQUIREM(TestFixture::client().getDefs() == 0,
                     {CtsApi::get(), " failed should return 0 ", TestFixture::client().errorMsg()});
        auto sync_full_suiteTime = TestFixture::client().defs()->suites()[0]->calendar().suiteTime();
        ss << "   Sync full suite time :" << to_simple_string(sync_full_suiteTime) << " full_sync("
           << TestFixture::client().server_reply().full_sync() << ")" << " in_sync("
           << TestFixture::client().server_reply().in_sync() << ") cal_count("
           << TestFixture::client().defs()->updateCalendarCount() << ")\n";

        if (sync_clock_suiteTime == sync_full_suiteTime) {
            matches++;
            continue;
        }

        ECF_REQUIREM(sync_clock_suiteTime < sync_full_suiteTime,
                     {ss.str(),
                      "\nloop:",
                      i,
                      " waited for ",
                      TestFixture::job_submission_interval() + 1,
                      "s for each loop"
                      "\n",
                      TestFixture::client().defs()});
        ss << "   Suite calendar updated between clock sync and full sync, repeating\n";
    }

    ECF_REQUIREM(matches == required_matches,
                 {ss.str(),
                  "\nOnly ",
                  matches,
                  " of ",
                  max_attempts,
                  " loops found matching suite times\n",
                  TestFixture::client().defs()});

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
