// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <fstream>
#include <iostream>

#include "ServerTestHarness.hpp"
#include "TestFixture.hpp"
#include "ecflow/attribute/VerifyAttr.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Test)

ECF_TEST_SUITE(T_Time)

///
/// @brief Verifies that a task with a single time runs once, when the real clock of the suite reaches that time.
///
ECF_TEST_CASE(test_single_real_time) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // Create the defs file corresponding to the text below
    // ECF_HOME variable is automatically added by the test harness.
    // ECF_INCLUDE variable is automatically added by the test harness.
    // SLEEPTIME variable is automatically added by the test harness.
    // ECF_CLIENT_EXE_PATH variable is automatically added by the test harness.
    //                     This is substituted in sms includes
    //                     Allows test to run without requiring installation

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   edit SLEEPTIME 1
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <todays date>
    //   family family
    //     task t1
    //       time 10:00
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with fixed date and time, then create a time attribute
        // with todays time + minute
        // Avoid adding directly to TimeSlot
        // i.e if local time is 9:59 and we create a TimeSlot like
        //       task->addTime( ecf::TimeAttr( ecf::TimeSlot(theTm.tm_hour,theTm.tm_min+3) )  );
        // The minute will be 62, which is illegal and will not parse
        auto theLocalTime =
            boost::posix_time::ptime(boost::gregorian::date(2010, 6, 21), boost::posix_time::time_duration(10, 0, 0));
        auto time1 = theLocalTime + boost::posix_time::minutes(1);

        // For each 2 seconds of poll in the server update calendar by 1 minute
        // Note: if we use 1 seconds poll to update calendar by 1 minute, then
        //       we will find that state change happens at job submission interval,
        //       and hence skews time series.  Which can leave state in a queued state,
        //       and hence test never completes
        suite_ptr suite = theDefs.add_suite("test_single_real_time");
        ClockAttr clockAttr(theLocalTime, false);
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(time1.time_of_day())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 1)); // task should complete 1 times
    }

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_single_real_time.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that a trigger on the generated variable TIME of the suite runs the task once at that time.
///
ECF_TEST_CASE(test_single_time_trigger) {
    // ECFLOW-833
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // Create the defs file corresponding to the text below
    // ECF_HOME variable is automatically added by the test harness.
    // ECF_INCLUDE variable is automatically added by the test harness.
    // SLEEPTIME variable is automatically added by the test harness.
    // ECF_CLIENT_EXE_PATH variable is automatically added by the test harness.
    //                     This is substituted in sms includes
    //                     Allows test to run without requiring installation

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   edit SLEEPTIME 1
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <todays date>
    //   family family
    //     task t1
    //       trigger /suite:TIME == 1001
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with fixed date and time, then create a time attribute
        // with todays time + minute
        // Avoid adding directly to TimeSlot
        // i.e if local time is 9:59 and we create a TimeSlot like
        //       task->addTime( ecf::TimeAttr( ecf::TimeSlot(theTm.tm_hour,theTm.tm_min+3) )  );
        // The minute will be 62, which is illegal and will not parse
        auto theLocalTime =
            boost::posix_time::ptime(boost::gregorian::date(2010, 6, 21), boost::posix_time::time_duration(10, 0, 0));

        // For each 2 seconds of poll in the server update calendar by 1 minute
        // Note: if we use 1 seconds poll to update calendar by 1 minute, then
        //       we will find that state change happens at job submission interval,
        //       and hence skews time series.  Which can leave state in a queued state,
        //       and hence test never completes
        suite_ptr suite = theDefs.add_suite("test_single_time_trigger");
        ClockAttr clockAttr(theLocalTime, false);
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        auto trigger   = MESSAGE("/test_single_time_trigger:TIME == " << "1001");
        task->add_trigger(trigger);
        task->addVerify(VerifyAttr(NState::COMPLETE, 1)); // task should complete 1 times
    }

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_single_time_trigger.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that a task with three separate time attributes runs once for each of them.
///
ECF_TEST_CASE(test_time_multiple_single_slot) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // SLOW SYSTEMS
    // for each time attribute leave GAP of 3 * job submission interval
    // on slow systems submitted->active->complete > TestFixture::job_submission_interval()
    // Also the task duration must be greater than job_submission_interval,  otherwise
    // we will get multiple invocation for the same time step.
    // *sometimes* just submitted->active can take many times job submission interval.

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_time_multiple_single_slot
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <todays date>
    //   family family
    //     task t1
    //       time 10:01
    //       time 10:04
    //       time 10:07
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with todays date and time, then create a time attribute
        // with todays time + minute.
        auto theLocalTime =
            boost::posix_time::ptime(boost::gregorian::date(2010, 6, 21), boost::posix_time::time_duration(10, 0, 0));
        auto time1 = theLocalTime + boost::posix_time::minutes(1);
        auto time2 = time1 + boost::posix_time::minutes(TestFixture::job_submission_interval());
        auto time3 = time2 + boost::posix_time::minutes(TestFixture::job_submission_interval());

        suite_ptr suite = theDefs.add_suite("test_time_multiple_single_slot");
        ClockAttr clockAttr(theLocalTime, false);
        suite->addClock(clockAttr);
        suite->add_variable("SLEEPTIME", "1");

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(time1.time_of_day())));
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(time2.time_of_day())));
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(time3.time_of_day())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 3)); // task should complete 3 times
    }

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_time_multiple_single_slot.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that a time series relative to the start of the suite runs the task once per time slot.
///
ECF_TEST_CASE(test_time_relative_time_series) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // SLOW SYSTEMS
    // for each time attribute leave GAP of 3 * job submission interval
    // on slow systems submitted->active->complete > TestFixture::job_submission_interval()
    // Also the task duration must be greater than job_submission_interval,  otherwise
    // we will get multiple invocation for the same time step

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_time_relative_time_series
    //   edit SLEEPTIME 1
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <todays date>
    //   family family
    //     task t1
    //       time +<start> <finish> incr
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with todays date and time, then create a time attribute
        // with a time series, so that task runs 3 times relative to suite start
        suite_ptr suite = theDefs.add_suite("test_time_relative_time_series");
        ClockAttr clockAttr(Calendar::second_clock_time(), false);
        suite->addClock(clockAttr);
        suite->add_variable("SLEEPTIME", ecf::convert_to<std::string>(TestFixture::job_submission_interval() - 2));

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(
            ecf::TimeSlot(0, 1), ecf::TimeSlot(0, 7), ecf::TimeSlot(0, 3), true /*relative to suite start*/
            ));
        task->addVerify(VerifyAttr(NState::COMPLETE, 3)); // task should complete 3 times
    }

    // The test harness will create corresponding directory structure
    // and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_time_relative_time_series.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that a time series given in absolute times runs the task once per time slot.
///
ECF_TEST_CASE(test_time_real_series) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // SLOW SYSTEMS
    // for each time attribute leave GAP of 3 * job submission interval
    // on slow systems submitted->active->complete > TestFixture::job_submission_interval()
    // Also the task duration must be greater than job_submission_interval,  otherwise
    // we will get multiple invocation for the same time step

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_time_real_series
    //   edit SLEEPTIME 1
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <date>
    //   family family
    //     task t1
    //       time <start> <finish> <incr>
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // Initialise clock with todays date and time, then create a time attribute
        // with a time series, so that task runs 3 times
        auto theLocalTime =
            boost::posix_time::ptime(boost::gregorian::date(2010, 6, 21), boost::posix_time::time_duration(10, 0, 0));
        auto time1 = theLocalTime + boost::posix_time::minutes(1);
        auto time2 = time1 + boost::posix_time::minutes(TestFixture::job_submission_interval() * 2);

        suite_ptr suite = theDefs.add_suite("test_time_real_series");
        suite->add_variable("SLEEPTIME", "1");

        ClockAttr clockAttr(theLocalTime, false);
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(time1.time_of_day()),
                                    ecf::TimeSlot(time2.time_of_day()),
                                    ecf::TimeSlot(0, TestFixture::job_submission_interval())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 3)); // task should complete 3 times
                                                          // 1 +    7  + 13
                                                          // 1 + (2*n) + (2*n) = 1 + 4n
        // start = 1, finish = 13, when n=3, when n = job submission interval
        // to complete 3 times, we must use interval of n*2
    }

    // The test harness will create corresponding directory structure
    // and populate with standard sms files.
    ServerTestHarness serverTestHarness;
    // serverTestHarness.add_default_sleep_time(false); // avoid missing time steps due to submit->active->complete >
    // job submission interval
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_time_real_series.def"));

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that a task started just before midnight and completed after it stays complete, and is not queued
///        again.
///
ECF_TEST_CASE(test_single_real_time_near_midnight) {
    DurationTimer timer;
    TestClean clean_at_start_and_end;

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite suite
    //   edit SLEEPTIME 4
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <todays date>
    //   family family
    //     task t1
    //       time 23:59
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // ECFLOW-130
        // Make sure job completes after midnight.
        // The task SHOULD stay complete and *NOT* requeue
        // Since TestHarness requires suite completion, we dont need to do anything.
        auto time_start =
            boost::posix_time::ptime(boost::gregorian::date(2010, 6, 21), boost::posix_time::time_duration(23, 59, 0));
        auto clock_start = time_start - boost::posix_time::minutes(1);

        suite_ptr suite = theDefs.add_suite("test_single_real_time_near_midnight");
        ClockAttr clockAttr(clock_start, false);
        suite->addClock(clockAttr);
        suite->add_variable("SLEEPTIME", ecf::convert_to<std::string>(TestFixture::job_submission_interval() * 2));

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(time_start.time_of_day())));
        task->addVerify(VerifyAttr(NState::COMPLETE, 1)); // task should complete 1 times
    }

    // The test harness will create corresponding directory structure and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_single_real_time_near_midnight.def"));

#ifdef DEBUG_ME
    ECF_REQUIREM(TestFixture::client().sync_local() == 0,
                 {"Could not get the defs from server\n", TestFixture::client().errorMsg()});
    defs_ptr defs = TestFixture::client().defs();
    PrintStyle style(PrintStyle::STATE);
    std::cout << *defs;
#endif

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

///
/// @brief Verifies that a time series whose last job completes after midnight leaves the task complete, and does not
///        queue it again.
///
ECF_TEST_CASE(test_time_real_series_near_midnight) {
    if (auto server_version = TestFixture::server_version(); server_version == "4.0.3") {
        std::cout << " SKIPPED! This test does not work with server version " << server_version << "\n";
        return;
    }

    DurationTimer timer;

    TestClean clean_at_start_and_end;

    // SLOW SYSTEMS
    // for each time attribute leave GAP of 3 * job submission interval
    // on slow systems submitted->active->complete > TestFixture::job_submission_interval()
    // Also the task duration must be greater than job_submission_interval,  otherwise
    // we will get multiple invocation for the same time step

    // # Note: we have to use relative paths, since these tests are relocatable
    // suite test_time_real_series
    //   edit SLEEPTIME 1
    //   edit ECF_INCLUDE $ECF_HOME/includes
    //   clock real <date>
    //   family family
    //     task t1
    //       time <start> <finish> <incr>
    //   endfamily
    // endsuite
    Defs theDefs;
    {
        // ECFLOW-130
        // make sure that last job, *runs* and completes after midnight.
        // It should stay complete and not requeue.
        // Test harness, will check suite task->family->suite completes, hence no need to do anything
        auto last_time =
            boost::posix_time::ptime(boost::gregorian::date(2010, 6, 21), boost::posix_time::time_duration(23, 59, 0));
        auto first_time  = last_time - boost::posix_time::minutes(TestFixture::job_submission_interval() * 2);
        auto clock_start = first_time - boost::posix_time::minutes(1);

        suite_ptr suite = theDefs.add_suite("test_time_real_series_near_midnight");
        suite->add_variable("SLEEPTIME", ecf::convert_to<std::string>(TestFixture::job_submission_interval() * 2));

        ClockAttr clockAttr(clock_start, false);
        suite->addClock(clockAttr);

        family_ptr fam = suite->add_family("family");
        task_ptr task  = fam->add_task("t");
        task->addTime(ecf::TimeAttr(ecf::TimeSlot(first_time.time_of_day()),
                                    ecf::TimeSlot(last_time.time_of_day()),
                                    ecf::TimeSlot(0, TestFixture::job_submission_interval() * 2)));
        task->addVerify(VerifyAttr(NState::COMPLETE, 2)); // task should complete 2 times
    }

    // The test harness will create corresponding directory structure and populate with standard ecf files.
    ServerTestHarness serverTestHarness;
    serverTestHarness.run(theDefs, ServerTestHarness::testDataDefsLocation("test_time_real_series_near_midnight.def"));

#ifdef DEBUG_ME
    ECF_REQUIREM(TestFixture::client().sync_local() == 0,
                 {"Could not get the defs from server\n", TestFixture::client().errorMsg()});
    defs_ptr defs = TestFixture::client().defs();
    PrintStyle style(PrintStyle::STATE);
    std::cout << *defs;
#endif

    std::cout << timer.duration() << " update-calendar-count(" << serverTestHarness.serverUpdateCalendarCount()
              << ")\n";
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
