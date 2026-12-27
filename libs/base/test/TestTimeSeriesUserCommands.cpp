// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "TestHelper.hpp"
#include "ecflow/base/cts/user/ForceCmd.hpp"
#include "ecflow/base/cts/user/RequeueNodeCmd.hpp"
#include "ecflow/base/cts/user/RunNodeCmd.hpp"
#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/node/CmdContext.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Submittable.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
constexpr auto hours   = &Duration::of_hours;   ///< A short name for Duration::of_hours.
constexpr auto minutes = &Duration::of_minutes; ///< A short name for Duration::of_minutes.
using ecf::test::scaffold::TestLog;

namespace {

const auto friday   = ecf::Date(2009, 10, 16);
const auto saturday = ecf::Date(2009, 10, 17);

///
/// @brief How the job of a task ends at the current suite time.
///
enum class JobEnd {
    Running,  ///< The job is still running.
    Complete, ///< The job completes (the job sends --complete).
    Abort     ///< The job aborts (the job sends --abort).
};

///
/// @brief Decides how the job of a task ends, given the task, the current suite time and the start of the job.
///
using EndsAt = std::function<JobEnd(const Submittable&, const Instant&, const Instant&)>;

///
/// @brief Applies the commands of the user at the current suite time, before the jobs are generated.
///
using OnTick = std::function<void(const Instant&)>;

///
/// @brief Suite times at which a job of each task started, keyed by the absolute path of the task.
///
/// A job starts when the task becomes submitted or active, whether the server submits it on schedule, on a retry or
/// during a command (e.g. --run, or the job generation that --force triggers).
///
using Submissions = std::map<std::string, std::vector<Instant>>;

///
/// @brief Tasks whose job was replaced by a new one during a command (--run force), not seen by run_until() as a
/// change of state; run_until() records their new job, and empties the set.
///
std::set<Submittable*> restarted_tasks;

///
/// @brief Drives the single suite of @p defs minute by minute, from the current suite time until @p until.
///
/// At each minute, @p on_tick is called first, for the commands of the user; the server then generates the jobs
/// that are due. A task that has become submitted or active since the previous minute starts a job at the current
/// time (recorded in the result); a submitted task is made active, and every active task ends as decided by
/// @p ends_at, as when its job sends --init, --complete or --abort (i.e. in the context of a command). The calendar
/// is finally updated by one minute.
///
/// @param[in,out] defs    Definition, already begun, with a single suite.
/// @param[in]     until   Suite time of the last minute driven.
/// @param[in]     ends_at Decides how the job of an active task ends.
/// @param[in]     on_tick Commands of the user, applied at each minute.
/// @return The suite times at which a job of each task started.
///
Submissions run_until(Defs& defs, const Instant& until, const EndsAt& ends_at, const OnTick& on_tick) {
    Submissions submissions;
    std::map<Submittable*, Instant> started;
    std::map<Submittable*, bool> in_flight; // whether the task was submitted or active at the previous minute
    CalendarUpdateParams params(minutes(1));
    const Calendar& calendar = defs.suites().front()->calendar();

    while (calendar.suiteTime() <= until) {
        const Instant now = calendar.suiteTime();
        on_tick(now);

        Jobs jobs(&defs);
        JobsParam jobs_param; // does not create jobs nor spawn them
        jobs.generate(jobs_param);

        for (const auto& task : get_all_tasks_ptr(defs)) {
            const bool flying = task->state() == NState::SUBMITTED || task->state() == NState::ACTIVE;
            if (flying && (!in_flight[task.get()] || restarted_tasks.erase(task.get()) > 0)) {
                started[task.get()] = now;
                submissions[task->absNodePath()].push_back(now);
            }
            if (task->state() == NState::SUBMITTED) {
                CmdContext context; // as for --init
                task->init("pid");
            }
            if (task->state() != NState::ACTIVE) {
                continue;
            }
            switch (ends_at(*task, now, started[task.get()])) {
                case JobEnd::Complete: {
                    CmdContext context; // as for --complete
                    task->complete();
                    break;
                }
                case JobEnd::Abort: {
                    CmdContext context; // as for --abort
                    task->aborted("job failed");
                    break;
                }
                case JobEnd::Running:
                    break;
            }
        }
        for (const auto& task : get_all_tasks_ptr(defs)) {
            in_flight[task.get()] = task->state() == NState::SUBMITTED || task->state() == NState::ACTIVE;
        }
        defs.updateCalendar(params);
    }
    return submissions;
}

///
/// @brief Issues --run on the node at @p path, as the user does (with --run force when @p force is true).
///
/// The command is handled by the mock server in its test mode, which applies every effect of the command on the
/// nodes but submits no job; each task of the node, not yet submitted or active, is then submitted as the server
/// does in its test path (Task::submitJob without job files): its state becomes submitted, and run_until() makes
/// it active.
///
/// With force, a task already submitted or active is run again: its job in flight is left as a zombie, and the new
/// job starts at once (the task is set submitted again, after a passage through queued).
///
/// @param[in,out] defs  The definition, begun.
/// @param[in]     path  Absolute path of the node to run.
/// @param[in]     force True to run again the tasks already submitted or active.
///
void run_command(Defs& defs, const std::string& path, bool force = false) {
    TestHelper::invokeRequest(
        &defs, std::make_shared<RunNodeCmd>(path, force, true /* no job file */), false /* nothing may be synced */);
    for (Task* task : get_all_tasks(*defs.findAbsNode(path))) {
        if (force && (task->state() == NState::SUBMITTED || task->state() == NState::ACTIVE)) {
            task->setStateOnly(NState::QUEUED); // the job in flight becomes a zombie
            restarted_tasks.insert(task);
        }
        if (task->state() != NState::SUBMITTED && task->state() != NState::ACTIVE) {
            task->set_state(NState::SUBMITTED);
        }
    }
}

///
/// @brief Returns the suite times of the slots of a time series on a given day.
///
/// @param[in] day               Day of the slots.
/// @param[in] first_hour        Hour of the first slot.
/// @param[in] count             Number of slots.
/// @param[in] increment_minutes Minutes between two consecutive slots.
/// @return The suite times of the slots, in increasing order.
///
std::vector<Instant> slots(ecf::Date day, int first_hour, int count, int increment_minutes) {
    std::vector<Instant> result;
    for (int i = 0; i < count; ++i) {
        result.emplace_back(day, hours(first_hour) + minutes(i * increment_minutes));
    }
    return result;
}

///
/// @brief Checks that the jobs of a task started exactly at the expected suite times, in order.
///
/// @param[in] submissions Submissions recorded by run_until().
/// @param[in] path        Absolute path of the task.
/// @param[in] expected    Expected suite times; empty when no job of the task is expected to start.
///
void check_submissions(const Submissions& submissions, const std::string& path, const std::vector<Instant>& expected) {
    std::vector<Instant> actual;
    if (auto found = submissions.find(path); found != submissions.end()) {
        actual = found->second;
    }
    ECF_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
}

///
/// @brief Creates the suite of the overnight abort: an hourly series, begun on Friday at 09:00.
///
/// suite s
///   clock real 16.10.2009 09:00   # Friday
///   edit ECF_TRIES 1
///   task t                        (or: family f, holding the series, with task t)
///     time 10:00 20:00 01:00
///
/// @param[out] defs            The definition to populate; it is begun.
/// @param[in]  series_on_family True to place the series on a family f above the task.
///
void make_hourly_series(Defs& defs, bool series_on_family) {
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(9))));
    suite->add_variable("ECF_TRIES", "1"); // an aborted task is not submitted again
    TimeAttr series(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0));
    if (series_on_family) {
        family_ptr f = suite->add_family("f");
        f->addTime(series);
        f->add_task("t");
    }
    else {
        suite->add_task("t")->addTime(series);
    }
    defs.beginAll();
}

///
/// @brief Ends the jobs of the overnight abort: the 12:00 job of Friday aborts at 12:01, and every other job
/// completes as soon as it is active.
///
/// @param[in] now   The current suite time.
/// @param[in] start The suite time at which the job started.
/// @return How the job ends at @p now.
///
JobEnd friday_noon_job_aborts(const Submittable&, const Instant& now, const Instant& start) {
    if (start == Instant(friday, hours(12))) {
        return now == Instant(friday, hours(12) + minutes(1)) ? JobEnd::Abort : JobEnd::Running;
    }
    return JobEnd::Complete;
}

///
/// @brief Checks that the node is complete.
///
/// @param[in] node The node to check.
///
void check_complete(const Node& node) {
    ECF_CHECKM(node.state() == NState::COMPLETE,
               {node.absNodePath(), ": expected complete, found ", NState::toString(node.state())});
}

///
/// @brief Creates a family whose task runs a series across midnight, and is held: begun on Friday at 23:00, the
/// 23:30 job of the task completes at 00:10 on Saturday.
///
/// suite s
///   clock real 16.10.2009 23:00   # Friday
///   family f
///     task t
///       time 00:00 23:30 00:30     (or: today 00:00 23:30 00:30)
///
/// @param[out] defs  The definition to populate; it is begun.
/// @param[in]  today True to use a today attribute instead of a time attribute.
///
void make_family_with_task_series(Defs& defs, bool today) {
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23))));
    task_ptr t = suite->add_family("f")->add_task("t");
    if (today) {
        t->addToday(TodayAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    }
    else {
        t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    }
    defs.beginAll();
}

///
/// @brief Ends the jobs of make_family_with_task_series(): the 23:30 job of Friday completes at 00:10 on Saturday,
/// and every other job completes as soon as it is active.
///
/// @param[in] now   The current suite time.
/// @param[in] start The suite time at which the job started.
/// @return How the job ends at @p now.
///
JobEnd late_job_completes_after_midnight(const Submittable&, const Instant& now, const Instant& start) {
    if (start == Instant(friday, hours(23) + minutes(30))) {
        return now == Instant(saturday, minutes(10)) ? JobEnd::Complete : JobEnd::Running;
    }
    return JobEnd::Complete;
}

///
/// @brief Returns the jobs of the task of make_family_with_task_series() before any command of the user.
///
/// @return The suite times of the jobs of Friday at 23:00 and 23:30; the task is then held after its run across
/// midnight.
///
std::vector<Instant> held_task_jobs() {
    return {Instant(friday, hours(23)), Instant(friday, hours(23) + minutes(30))};
}

} // namespace

ECF_TEST_SUITE(U_Base)

///
/// @brief Provides the log written by the commands handled by the mock server.
///
struct Fixture
{
    TestLog log{"test_base_time_series_user_commands.log"};
};

ECF_TEST_SUITE_WITH(T_TimeSeriesUserCommands, Fixture)

//
// After an overnight abort, an explicit command of the user on the next morning resumes the series of the day
//

///
/// @brief Verifies that --run on a task aborted the day before uses up the next slot of its time series, which then
///        resumes at the following slot.
///
ECF_TEST_CASE(test_overnight_abort_then_run) {
    // --run at 09:00 on Saturday: the run (a job at 09:00) stands for the next slot (10:00), and the series resumes
    // at 11:00
    Defs defs;
    make_hourly_series(defs, false);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, hours(9))) {
            run_command(defs, "/s/t");
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(20) + minutes(30)), friday_noon_job_aborts, on_tick);

    auto expected = slots(friday, 10, 3, 60);
    expected.emplace_back(saturday, hours(9));
    auto resumed = slots(saturday, 11, 10, 60);
    expected.insert(expected.end(), resumed.begin(), resumed.end());
    check_submissions(submissions, "/s/t", expected);
    check_complete(*defs.findAbsNode("/s/t"));
}

///
/// @brief Verifies that --force=complete on a task aborted the day before starts no job, but uses up the next slot of
///        its time series.
///
ECF_TEST_CASE(test_overnight_abort_then_force_complete) {
    // --force=complete at 09:00 on Saturday: as a run that completes at once (no job), it stands for the next slot
    // (10:00), and the series resumes at 11:00
    Defs defs;
    make_hourly_series(defs, false);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, hours(9))) {
            TestHelper::invokeRequest(&defs, std::make_shared<ForceCmd>("/s/t", "complete", false, false));
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(20) + minutes(30)), friday_noon_job_aborts, on_tick);

    auto expected = slots(friday, 10, 3, 60);
    auto resumed  = slots(saturday, 11, 10, 60);
    expected.insert(expected.end(), resumed.begin(), resumed.end());
    check_submissions(submissions, "/s/t", expected);
    check_complete(*defs.findAbsNode("/s/t"));
}

///
/// @brief Verifies that --force=queued on a task aborted the day before starts a job at once, and that every slot of
///        the new day still runs.
///
ECF_TEST_CASE(test_overnight_abort_then_force_queued) {
    // --force=queued (Rerun in ecFlowUI) at 09:00 on Saturday: the time dependency, freed by the 12:00 slot of Friday,
    // is still free, so a job starts at once; it is then requeued to the slots of Saturday, from 10:00
    Defs defs;
    make_hourly_series(defs, false);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, hours(9))) {
            TestHelper::invokeRequest(&defs, std::make_shared<ForceCmd>("/s/t", "queued", false, false));
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(20) + minutes(30)), friday_noon_job_aborts, on_tick);

    auto expected = slots(friday, 10, 3, 60);
    expected.emplace_back(saturday, hours(9));
    auto resumed = slots(saturday, 10, 11, 60);
    expected.insert(expected.end(), resumed.begin(), resumed.end());
    check_submissions(submissions, "/s/t", expected);
    check_complete(*defs.findAbsNode("/s/t"));
}

///
/// @brief Verifies that --requeue on a task aborted the day before starts no job at once, and that every slot of the
///        new day runs.
///
ECF_TEST_CASE(test_overnight_abort_then_requeue) {
    // --requeue at 09:00 on Saturday: the series restarts, and runs every slot of the day
    Defs defs;
    make_hourly_series(defs, false);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, hours(9))) {
            TestHelper::invokeRequest(&defs, std::make_shared<RequeueNodeCmd>("/s/t"));
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(20) + minutes(30)), friday_noon_job_aborts, on_tick);

    auto expected = slots(friday, 10, 3, 60);
    auto resumed  = slots(saturday, 10, 11, 60);
    expected.insert(expected.end(), resumed.begin(), resumed.end());
    check_submissions(submissions, "/s/t", expected);
    check_complete(*defs.findAbsNode("/s/t"));
}

///
/// @brief Verifies that --run on a family holding the time series, whose task aborted the day before, uses up the next
///        slot and resumes the series at the following one.
///
ECF_TEST_CASE(test_overnight_abort_of_family_then_run_family) {
    // With the series on the family, --run on the family resets its series, and the series resumes at 11:00
    Defs defs;
    make_hourly_series(defs, true);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, hours(9))) {
            run_command(defs, "/s/f");
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(20) + minutes(30)), friday_noon_job_aborts, on_tick);

    auto expected = slots(friday, 10, 3, 60);
    expected.emplace_back(saturday, hours(9));
    auto resumed = slots(saturday, 11, 10, 60);
    expected.insert(expected.end(), resumed.begin(), resumed.end());
    check_submissions(submissions, "/s/f/t", expected);
    check_complete(*defs.findAbsNode("/s/f"));
}

///
/// @brief Verifies that --run on a task aborted the day before does not resume the time series held by its family,
///        which stays complete for the day.
///
ECF_TEST_CASE(test_overnight_abort_of_family_then_run_task) {
    // With the series on the family, --run on the task leaves the series of the family as it was: the family is held
    // by the time of day of its last requeue (11:00 on Friday), and stays complete for the day
    Defs defs;
    make_hourly_series(defs, true);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, hours(9))) {
            run_command(defs, "/s/f/t");
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(20) + minutes(30)), friday_noon_job_aborts, on_tick);

    auto expected = slots(friday, 10, 3, 60);
    expected.emplace_back(saturday, hours(9));
    check_submissions(submissions, "/s/f/t", expected);
    check_complete(*defs.findAbsNode("/s/f"));
}

//
// Runs that start before midnight and end after it still do not requeue into the series of the new day, unless
// the user declares them complete
//

///
/// @brief Verifies that a job started by --run before midnight and completed after it leaves the task complete, without
///        running the slots of the new day.
///
ECF_TEST_CASE(test_run_across_midnight_does_not_requeue) {
    // --run at 23:50 on Friday; the job completes at 00:10 on Saturday, and the series is held
    //
    // suite s
    //   clock real 16.10.2009 23:40   # Friday
    //   task t
    //     time 00:00 23:30 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23) + minutes(40))));
    suite->add_task("t")->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    defs.beginAll();

    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(friday, hours(23) + minutes(50))) {
            run_command(defs, "/s/t");
        }
    };
    auto ends_at = [](const Submittable&, const Instant& now, const Instant&) {
        return now == Instant(saturday, minutes(10)) ? JobEnd::Complete : JobEnd::Running;
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), ends_at, on_tick);

    check_submissions(submissions, "/s/t", {Instant(friday, hours(23) + minutes(50))});
    check_complete(*defs.findAbsNode("/s/t"));
}

///
/// @brief Verifies that an automatic retry after midnight counts for the slot of the previous day, so that its
///        completion does not requeue the task for the new day.
///
ECF_TEST_CASE(test_automatic_retry_across_midnight_does_not_requeue) {
    // The 23:30 job aborts at 23:59; the server retries it at 00:00 on Saturday, and the retry completes at 00:20.
    // The retry belongs to the slot of Friday: the series is held.
    //
    // suite s
    //   clock real 16.10.2009 23:00   # Friday
    //   edit ECF_TRIES 2
    //   task t
    //     time 00:00 23:30 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23))));
    suite->add_variable("ECF_TRIES", "2");
    suite->add_task("t")->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    defs.beginAll();

    auto ends_at = [](const Submittable&, const Instant& now, const Instant& start) {
        if (start == Instant(friday, hours(23) + minutes(30))) {
            return now == Instant(friday, hours(23) + minutes(59)) ? JobEnd::Abort : JobEnd::Running;
        }
        if (start == Instant(saturday, hours(0))) {
            return now == Instant(saturday, minutes(20)) ? JobEnd::Complete : JobEnd::Running;
        }
        return JobEnd::Complete;
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1) + minutes(30)), ends_at, [](const Instant&) {});

    check_submissions(
        submissions,
        "/s/t",
        {Instant(friday, hours(23)), Instant(friday, hours(23) + minutes(30)), Instant(saturday, hours(0))});
    check_complete(*defs.findAbsNode("/s/t"));
}

///
/// @brief Verifies that --force=complete on a task whose job is still active after midnight requeues the task to the
///        slots of the new day.
///
ECF_TEST_CASE(test_force_complete_of_run_across_midnight_requeues) {
    // The 23:30 job is still active at midnight; at 00:10 on Saturday the user forces the task complete, as a run
    // that completes at once: the series continues with the slots of Saturday, from 00:30
    //
    // suite s
    //   clock real 16.10.2009 23:00   # Friday
    //   task t
    //     time 00:00 23:30 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23))));
    suite->add_task("t")->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    defs.beginAll();

    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, minutes(10))) {
            TestHelper::invokeRequest(&defs, std::make_shared<ForceCmd>("/s/t", "complete", false, false));
        }
    };
    auto ends_at = [](const Submittable&, const Instant&, const Instant& start) {
        return start == Instant(friday, hours(23) + minutes(30)) ? JobEnd::Running : JobEnd::Complete;
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), ends_at, on_tick);

    check_submissions(submissions,
                      "/s/t",
                      {Instant(friday, hours(23)),
                       Instant(friday, hours(23) + minutes(30)),
                       Instant(saturday, minutes(30)),
                       Instant(saturday, hours(1))});
}

//
// The commands act on the nodes below their target, and only on the runs they start
//

///
/// @brief Verifies that --run on a family restarts the time or today series of its task, held after a run across
///        midnight, so that the remaining slots of the day run.
///
ECF_TEST_CASE(test_run_family_resets_task_below) {
    // --run on the family at 00:20 runs its task, which starts anew: its series continues from 00:30
    for (bool today : {false, true}) {
        ECF_TEST_CONTEXT((today ? "today" : "time")) {
            Defs defs;
            make_family_with_task_series(defs, today);
            auto on_tick = [&defs](const Instant& now) {
                if (now == Instant(saturday, minutes(20))) {
                    run_command(defs, "/s/f");
                }
            };
            auto submissions = run_until(defs, Instant(saturday, hours(1)), late_job_completes_after_midnight, on_tick);

            auto expected = held_task_jobs();
            expected.insert(
                expected.end(),
                {Instant(saturday, minutes(20)), Instant(saturday, minutes(30)), Instant(saturday, hours(1))});
            check_submissions(submissions, "/s/f/t", expected);
        }
    }
}

///
/// @brief Verifies that a recursive --force=queued on a family starts at once the job of its task, held after a run
///        across midnight, and resumes the series of the task.
///
ECF_TEST_CASE(test_force_queued_recursive_resets_task_below) {
    // A recursive --force=queued of the family at 00:20 requeues its task, which starts anew: its time dependency,
    // freed by the 23:30 slot, starts a job at once, and the series continues from 00:30
    Defs defs;
    make_family_with_task_series(defs, false);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, minutes(20))) {
            TestHelper::invokeRequest(&defs, std::make_shared<ForceCmd>("/s/f", "queued", true /* recursive */, false));
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), late_job_completes_after_midnight, on_tick);

    auto expected = held_task_jobs();
    expected.insert(expected.end(),
                    {Instant(saturday, minutes(20)), Instant(saturday, minutes(30)), Instant(saturday, hours(1))});
    check_submissions(submissions, "/s/f/t", expected);
}

///
/// @brief Verifies that a non-recursive --force=queued on a family leaves its task complete, with its series still held
///        after a run across midnight.
///
ECF_TEST_CASE(test_force_queued_family_alone_leaves_task_below) {
    // A non-recursive --force=queued of the family at 00:20 leaves its task complete and held
    Defs defs;
    make_family_with_task_series(defs, false);
    node_ptr t               = defs.findAbsNode("/s/f/t");
    const TimeSeries& series = t->timeVec().front().time_series();
    auto on_tick             = [&defs, &series](const Instant& now) {
        if (now == Instant(saturday, minutes(20))) {
            ECF_REQUIRE(series.held_across_midnight());
            TestHelper::invokeRequest(&defs, std::make_shared<ForceCmd>("/s/f", "queued", false, false));
            ECF_CHECKM(series.held_across_midnight(), "Expected the series of the task to remain held");
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), late_job_completes_after_midnight, on_tick);

    check_submissions(submissions, "/s/f/t", held_task_jobs());
    check_complete(*defs.findAbsNode("/s/f/t"));
}

///
/// @brief Verifies that --run without force, on a task still active after midnight or on its family, starts no job and
///        leaves the series of the task held.
///
ECF_TEST_CASE(test_rejected_run_keeps_run_across_midnight) {
    // --run (without force) at 00:05, while the 23:30 job of Friday is still active, starts no job: that job, which
    // completes at 00:10, remains a run across midnight, and is held
    Defs defs;
    make_family_with_task_series(defs, false);
    auto on_tick = [&defs](const Instant& now) {
        if (now == Instant(saturday, minutes(5))) {
            run_command(defs, "/s/f/t");
            run_command(defs, "/s/f");
        }
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), late_job_completes_after_midnight, on_tick);

    check_submissions(submissions, "/s/f/t", held_task_jobs());
    check_complete(*defs.findAbsNode("/s/f/t"));
}

///
/// @brief Verifies that --run without force on a family holding the series runs only its idle task, and keeps the
///        series held while the other task is active across midnight.
///
ECF_TEST_CASE(test_rejected_run_keeps_family_run_across_midnight) {
    // The family holds the series; its task a is still active at midnight, and its task b is idle. --run (without
    // force) on the family at 00:05 runs b, but not a: the run of the family goes on, and is held after midnight
    //
    // suite s
    //   clock real 16.10.2009 23:00   # Friday
    //   family f
    //     time 00:00 23:30 00:30
    //     task a                      # the 23:30 job completes at 00:10 on Saturday
    //     task b
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    f->add_task("a");
    f->add_task("b");
    defs.beginAll();

    const TimeSeries& series = f->timeVec().front().time_series();
    auto on_tick             = [&defs, &series](const Instant& now) {
        if (now == Instant(saturday, minutes(5))) {
            ECF_REQUIRE(series.held_across_midnight());
            run_command(defs, "/s/f");
            ECF_CHECKM(series.held_across_midnight(), "Expected the series of the family to remain held");
        }
    };
    auto ends_at = [](const Submittable& task, const Instant& now, const Instant& start) {
        if (task.name() == "a" && start == Instant(friday, hours(23) + minutes(30))) {
            return now == Instant(saturday, minutes(10)) ? JobEnd::Complete : JobEnd::Running;
        }
        return JobEnd::Complete;
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), ends_at, on_tick);

    check_submissions(submissions, "/s/f/a", held_task_jobs());
    check_submissions(
        submissions,
        "/s/f/b",
        {Instant(friday, hours(23)), Instant(friday, hours(23) + minutes(30)), Instant(saturday, minutes(5))});
    check_complete(*f);
}

///
/// @brief Verifies that --run force on a task still active after midnight starts a new job at once, and releases the
///        held series to run the slots of the new day.
///
ECF_TEST_CASE(test_forced_run_restarts_run_across_midnight) {
    // --run force at 00:05, while the 23:30 job of Friday is still active, starts a new job at once: the run starts
    // anew, and its completion at 00:05 requeues the task to the slots of Saturday, from 00:30
    Defs defs;
    make_family_with_task_series(defs, false);
    const TimeSeries& series = defs.findAbsNode("/s/f/t")->timeVec().front().time_series();
    auto on_tick             = [&defs, &series](const Instant& now) {
        if (now == Instant(saturday, minutes(5))) {
            ECF_REQUIRE(series.held_across_midnight());
            run_command(defs, "/s/f/t", true /* force */);
            ECF_CHECK(!series.held_across_midnight());
        }
    };
    auto ends_at = [](const Submittable&, const Instant& now, const Instant& start) {
        if (start == Instant(friday, hours(23) + minutes(30))) {
            return now == Instant(saturday, minutes(10)) ? JobEnd::Complete : JobEnd::Running;
        }
        return JobEnd::Complete;
    };
    auto submissions = run_until(defs, Instant(saturday, hours(1)), ends_at, on_tick);

    auto expected = held_task_jobs();
    expected.insert(expected.end(),
                    {Instant(saturday, minutes(5)), Instant(saturday, minutes(30)), Instant(saturday, hours(1))});
    check_submissions(submissions, "/s/f/t", expected);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
