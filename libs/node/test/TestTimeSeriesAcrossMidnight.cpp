// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/Submittable.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
constexpr auto hours   = &Duration::of_hours;   ///< A short name for Duration::of_hours.
constexpr auto minutes = &Duration::of_minutes; ///< A short name for Duration::of_minutes.

namespace {

const auto thursday = ecf::Date(2009, 10, 15);
const auto friday   = ecf::Date(2009, 10, 16);
const auto saturday = ecf::Date(2009, 10, 17);
const auto sunday   = ecf::Date(2009, 10, 18);

///
/// @brief Suite times at which each task was submitted, keyed by the absolute path of the task.
///
using Submissions = std::map<std::string, std::vector<Instant>>;

///
/// @brief Decides whether an active task completes at the current suite time.
///
/// The arguments are the task, the current suite time, and the suite time of its last submission.
///
using CompletesAt = std::function<bool(const Submittable&, const Instant&, const Instant&)>;

///
/// @brief Applies an action on the definition at the current suite time, before the jobs are generated.
///
using OnTick = std::function<void(const Instant&)>;

///
/// @brief Decides whether a submitted task becomes active at the current suite time.
///
/// The arguments are the task, the current suite time, and the suite time of its last submission.
///
using ActivatesAt = std::function<bool(const Submittable&, const Instant&, const Instant&)>;

bool activates_immediately(const Submittable&, const Instant&, const Instant&) {
    return true;
}

///
/// @brief Drives the suites of @p defs minute by minute, submitting the jobs that are due.
///
/// At each minute, @p on_tick is called first; the jobs are then generated; every submitted task for which
/// @p activates_at returns true is set active, and then every active task for which @p completes_at returns true
/// is set complete; finally, the calendar is updated by one minute.
///
/// @param[in,out] defs         Definition, already begun, with a single suite.
/// @param[in]     period       Duration of the simulation, from the current suite time.
/// @param[in]     completes_at Decides when an active task completes.
/// @param[in]     on_tick      Action applied at each minute, before the jobs are generated.
/// @param[in]     activates_at Decides when a submitted task becomes active.
/// @return The suite times at which each task was submitted.
///
Submissions run_minute_by_minute(
    Defs& defs,
    ecf::Duration period,
    const CompletesAt& completes_at,
    const OnTick& on_tick           = [](const Instant&) {},
    const ActivatesAt& activates_at = activates_immediately) {
    Submissions submissions;
    std::map<Submittable*, Instant> active; // the tasks submitted, with the time of their last submission
    CalendarUpdateParams params(minutes(1));
    const Calendar& calendar = defs.suites().front()->calendar();

    for (auto elapsed = ecf::Duration(0, 0, 0); elapsed <= period; elapsed += minutes(1)) {
        const Instant now = calendar.suiteTime();
        on_tick(now);

        Jobs jobs(&defs);
        JobsParam jobs_param; // does not create jobs nor spawn them
        jobs.generate(jobs_param);
        for (Submittable* task : jobs_param.submitted()) {
            submissions[task->absNodePath()].push_back(now);
            active[task] = now;
        }

        for (auto i = active.begin(); i != active.end();) {
            if (i->first->state() == NState::SUBMITTED && activates_at(*i->first, now, i->second)) {
                i->first->set_state(NState::ACTIVE);
            }
            if (i->first->state() == NState::ACTIVE && completes_at(*i->first, now, i->second)) {
                i->first->set_state(NState::COMPLETE);
                i = active.erase(i);
            }
            else {
                ++i;
            }
        }
        defs.updateCalendar(params);
    }
    return submissions;
}

bool completes_immediately(const Submittable&, const Instant&, const Instant&) {
    return true;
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
/// @brief Checks that a task was submitted exactly at the expected suite times, in order.
///
/// @param[in] submissions Submissions recorded by run_minute_by_minute().
/// @param[in] path        Absolute path of the task.
/// @param[in] expected    Expected suite times; empty when the task is expected never to be submitted.
///
void check_submissions(const Submissions& submissions, const std::string& path, const std::vector<Instant>& expected) {
    auto found = submissions.find(path);
    std::vector<Instant> actual;
    if (found != submissions.end()) {
        actual = found->second;
    }
    ECF_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
}

void check_complete(const Node& node) {
    ECF_CHECKM(node.state() == NState::COMPLETE,
               {node.absNodePath(), ": expected complete, found ", NState::toString(node.state())});
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_TimeSeriesAcrossMidnight)

//
// A node that waits across midnight runs the whole series of the new day (GitHub issue #21)
//

///
/// @brief Verifies that a task with a time series and day Saturday, begun on Friday after the series ends, runs the
///        whole series on Saturday.
///
ECF_TEST_CASE(test_task_series_and_day_queued_across_midnight) {
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   task t
    //     time 00:00 02:00 00:30
    //     day saturday
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    task_ptr t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    t->addDay(DayAttr(DayAttr::SATURDAY));
    defs.beginAll();

    auto submissions = run_minute_by_minute(defs, hours(17), completes_immediately);

    check_submissions(submissions, "/s/t", slots(saturday, 0, 5, 30));
    check_complete(*t);
}

///
/// @brief Verifies that a task begun after its time series ends waits across midnight and runs the whole series of the
///        next day.
///
ECF_TEST_CASE(test_task_series_queued_across_midnight) {
    // suite s
    //   clock real 16.10.2009 10:00
    //   task t
    //     time 00:00 02:00 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    task_ptr t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    defs.beginAll();

    auto submissions = run_minute_by_minute(defs, hours(17), completes_immediately);

    check_submissions(submissions, "/s/t", slots(saturday, 0, 5, 30));
    check_complete(*t);
}

///
/// @brief Verifies that a task with a today series and day Saturday, begun on Friday after the series ends, runs the
///        whole series on Saturday.
///
ECF_TEST_CASE(test_task_today_series_and_day_queued_across_midnight) {
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   task t
    //     today 00:00 02:00 00:30
    //     day saturday
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    task_ptr t = suite->add_task("t");
    t->addToday(TodayAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    t->addDay(DayAttr(DayAttr::SATURDAY));
    defs.beginAll();

    auto submissions = run_minute_by_minute(defs, hours(17), completes_immediately);

    check_submissions(submissions, "/s/t", slots(saturday, 0, 5, 30));
    check_complete(*t);
}

///
/// @brief Verifies that a task held by the day of its family across two midnights runs its whole time series on
///        Saturday.
///
ECF_TEST_CASE(test_task_series_under_family_day_queued_across_midnights) {
    // Begun on Thursday, the family holds its task on Friday (the task does not see that change of day).
    //
    // suite s
    //   clock real 15.10.2009 10:00   # Thursday
    //   family f
    //     day saturday
    //     task t
    //       time 00:00 02:00 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(thursday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addDay(DayAttr(DayAttr::SATURDAY));
    task_ptr t = f->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    defs.beginAll();

    auto submissions = run_minute_by_minute(defs, hours(41), completes_immediately);

    check_submissions(submissions, "/s/f/t", slots(saturday, 0, 5, 30));
    check_complete(*t);
}

///
/// @brief Verifies that a family with a time series and day Saturday, begun on Friday after the series ends, runs its
///        task at every slot of Saturday.
///
ECF_TEST_CASE(test_family_series_and_day_queued_across_midnight) {
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   family f
    //     time 00:00 02:00 00:30
    //     day saturday
    //     task t
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    f->addDay(DayAttr(DayAttr::SATURDAY));
    task_ptr t = f->add_task("t");
    defs.beginAll();

    auto submissions = run_minute_by_minute(defs, hours(17), completes_immediately);

    check_submissions(submissions, "/s/f/t", slots(saturday, 0, 5, 30));
    check_complete(*f);
}

///
/// @brief Verifies that a child complete by its default status is never submitted and does not prevent the family from
///        running its whole series after midnight.
///
ECF_TEST_CASE(test_family_series_with_complete_default_child_queued_across_midnight) {
    // A child complete by its default status has not run, and does not hold the family.
    //
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   family f
    //     time 00:00 02:00 00:30
    //     day saturday
    //     task t
    //     task d
    //       defstatus complete
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    f->addDay(DayAttr(DayAttr::SATURDAY));
    task_ptr t = f->add_task("t");
    task_ptr d = f->add_task("d");
    d->addDefStatus(DState::COMPLETE);
    defs.beginAll();

    auto submissions = run_minute_by_minute(defs, hours(17), completes_immediately);

    check_submissions(submissions, "/s/f/t", slots(saturday, 0, 5, 30));
    check_submissions(submissions, "/s/f/d", {});
    check_complete(*f);
}

//
// A run started before midnight and completed after it does not requeue the node (ECFLOW-130)
//

///
/// @brief Verifies that a task whose last job of the series starts before midnight and completes after it stays
///        complete, and does not run the series of the next day.
///
ECF_TEST_CASE(test_task_series_active_across_midnight_does_not_requeue) {
    // suite s
    //   clock real 16.10.2009 23:00   # Friday
    //   task t
    //     time 00:00 23:30 00:30
    //
    // The task runs at 23:00 and at 23:30; the second job completes at 00:10 on Saturday.
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23))));
    task_ptr t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    defs.beginAll();

    auto completes = [](const Submittable&, const Instant& now, const Instant& submitted) {
        return submitted.time_of_day() != hours(23) + minutes(30) || now == Instant(saturday, minutes(10));
    };
    auto submissions = run_minute_by_minute(defs, hours(3), completes);

    check_submissions(submissions, "/s/t", {Instant(friday, hours(23)), Instant(friday, hours(23) + minutes(30))});
    check_complete(*t);
}

///
/// @brief Verifies that a family with a time series whose task is active across midnight stays complete, and does not
///        run the series of the next day.
///
ECF_TEST_CASE(test_family_series_active_across_midnight_does_not_requeue) {
    // suite s
    //   clock real 16.10.2009 23:00   # Friday
    //   family f
    //     time 00:00 23:30 00:30
    //     task t
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    task_ptr t = f->add_task("t");
    defs.beginAll();

    auto completes = [](const Submittable&, const Instant& now, const Instant& submitted) {
        return submitted.time_of_day() != hours(23) + minutes(30) || now == Instant(saturday, minutes(10));
    };
    auto submissions = run_minute_by_minute(defs, hours(3), completes);

    check_submissions(submissions, "/s/f/t", {Instant(friday, hours(23)), Instant(friday, hours(23) + minutes(30))});
    check_complete(*f);
}

///
/// @brief Verifies that a family queued at midnight, but with one child already run, completes after its other child
///        runs and does not requeue.
///
ECF_TEST_CASE(test_family_series_partly_run_across_midnight_does_not_requeue) {
    // The family is queued at midnight, but one of its children has already run: the run of the family started
    // before midnight, and ends after it.
    //
    // suite s
    //   clock real 16.10.2009 23:30   # Friday
    //   family f
    //     time 00:00 23:30 00:30
    //     task t1
    //     task t2                     # suspended until 00:05 on Saturday
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23) + minutes(30))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    task_ptr t1 = f->add_task("t1");
    task_ptr t2 = f->add_task("t2");
    t2->addDefStatus(DState::SUSPENDED);
    defs.beginAll();

    auto on_tick = [&t2](const Instant& now) {
        if (now == Instant(saturday, minutes(5))) {
            ECF_REQUIREM(t2->parent()->state() == NState::QUEUED,
                         {"Expected the family to be queued, found ", NState::toString(t2->parent()->state())});
            t2->resume();
        }
    };
    auto submissions = run_minute_by_minute(defs, hours(3), completes_immediately, on_tick);

    check_submissions(submissions, "/s/f/t1", {Instant(friday, hours(23) + minutes(30))});
    check_submissions(submissions, "/s/f/t2", {Instant(saturday, minutes(5))});
    check_complete(*f);
}

///
/// @brief Verifies that a task that waits across one midnight and is then active across the next one completes without
///        requeuing.
///
ECF_TEST_CASE(test_task_series_queued_then_active_across_midnights_does_not_requeue) {
    // The task waits across one midnight, and its run then spans the next one.
    //
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   task t                        # suspended until 23:30 on Saturday
    //     time 00:00 23:30 00:30
    //
    // The job released at 23:30 on Saturday completes at 00:10 on Sunday.
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    task_ptr t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    t->addDefStatus(DState::SUSPENDED);
    defs.beginAll();

    auto on_tick = [&t](const Instant& now) {
        if (now == Instant(saturday, hours(23) + minutes(30))) {
            t->resume();
        }
    };
    auto completes = [](const Submittable&, const Instant& now, const Instant&) {
        return now == Instant(sunday, minutes(10));
    };
    auto submissions = run_minute_by_minute(defs, hours(41), completes, on_tick);

    check_submissions(submissions, "/s/t", {Instant(saturday, hours(23) + minutes(30))});
    check_complete(*t);
}

///
/// @brief Verifies that a family whose run spans midnight does not requeue, although one of its tasks was aborted while
///        the other ran.
///
ECF_TEST_CASE(test_family_series_with_aborted_child_run_across_midnight_does_not_requeue) {
    // An aborted child keeps the family aborted while its sibling runs; the run of the family still started before
    // midnight, and ends after it.
    //
    // suite s
    //   clock real 16.10.2009 23:20   # Friday
    //   family f
    //     time 00:00 23:30 00:30
    //     task a                      # suspended and aborted at 23:25; requeued at 23:40; resumed at 00:05
    //     task b
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(23) + minutes(20))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    task_ptr a = f->add_task("a");
    task_ptr b = f->add_task("b");
    defs.beginAll();

    auto on_tick = [&a, &f](const Instant& now) {
        if (now == Instant(friday, hours(23) + minutes(25))) {
            a->suspend(); // otherwise the aborted task is submitted again
            a->set_state(NState::ABORTED);
        }
        else if (now == Instant(friday, hours(23) + minutes(30))) {
            ECF_REQUIREM(f->state() == NState::ABORTED,
                         {"Expected the family to be aborted, found ", NState::toString(f->state())});
        }
        else if (now == Instant(friday, hours(23) + minutes(40))) {
            a->set_state(NState::QUEUED);
        }
        else if (now == Instant(saturday, minutes(5))) {
            ECF_REQUIREM(f->state() == NState::QUEUED,
                         {"Expected the family to be queued, found ", NState::toString(f->state())});
            a->resume();
        }
    };
    auto submissions = run_minute_by_minute(defs, hours(3), completes_immediately, on_tick);

    check_submissions(submissions, "/s/f/a", {Instant(saturday, minutes(5))});
    check_submissions(submissions, "/s/f/b", {Instant(friday, hours(23) + minutes(30))});
    check_complete(*f);
}

///
/// @brief Verifies that a family aborted at midnight does not requeue when one of its tasks was still active at that
///        time.
///
ECF_TEST_CASE(test_family_series_aborted_with_child_active_across_midnight_does_not_requeue) {
    // The family is aborted at midnight, while the job of one of its tasks is still active. The family waits
    // across the midnight before, so that the time of day recorded at its begin no longer applies.
    //
    // suite s
    //   clock real 15.10.2009 10:00   # Thursday
    //   family f                      # suspended until 23:30 on Friday
    //     time 00:00 23:30 00:30
    //     task a                      # suspended and aborted at 23:35; resumed and completed at 00:15
    //     task b                      # active until 00:10 on Saturday
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(thursday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    f->addDefStatus(DState::SUSPENDED);
    task_ptr a = f->add_task("a");
    task_ptr b = f->add_task("b");
    defs.beginAll();

    auto on_tick = [&a, &f](const Instant& now) {
        if (now == Instant(friday, hours(23) + minutes(30))) {
            f->resume();
        }
        else if (now == Instant(friday, hours(23) + minutes(35))) {
            a->suspend(); // otherwise the aborted task is submitted again
            a->set_state(NState::ABORTED);
        }
        else if (now == Instant(saturday, hours(0))) {
            ECF_REQUIREM(f->state() == NState::ABORTED,
                         {"Expected the family to be aborted, found ", NState::toString(f->state())});
        }
        else if (now == Instant(saturday, minutes(15))) {
            a->resume();
            a->set_state(NState::COMPLETE);
        }
    };
    auto completes = [](const Submittable& task, const Instant& now, const Instant&) {
        return task.name() == "b" && now == Instant(saturday, minutes(10));
    };
    auto submissions = run_minute_by_minute(defs, hours(39), completes, on_tick);

    check_submissions(submissions, "/s/f/a", {Instant(friday, hours(23) + minutes(30))});
    check_submissions(submissions, "/s/f/b", {Instant(friday, hours(23) + minutes(30))});
    check_complete(*f);
}

///
/// @brief Verifies that the run of an alias on Friday does not prevent its waiting task from running the whole series
///        on Saturday.
///
ECF_TEST_CASE(test_task_series_with_alias_run_queued_across_midnight) {
    // An alias of the task runs on Friday; the task itself still waits across midnight.
    //
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   task t
    //     time 00:00 02:00 00:30
    //     day saturday
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    task_ptr t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    t->addDay(DayAttr(DayAttr::SATURDAY));
    defs.beginAll();

    auto on_tick = [&t](const Instant& now) {
        if (now == Instant(friday, hours(15))) {
            alias_ptr alias = t->add_alias_only();
            alias->set_state(NState::SUBMITTED);
            alias->set_state(NState::ACTIVE);
            alias->set_state(NState::COMPLETE);
            ECF_REQUIREM(t->state() == NState::QUEUED,
                         {"Expected the task to be queued, found ", NState::toString(t->state())});
        }
    };
    auto submissions = run_minute_by_minute(defs, hours(17), completes_immediately, on_tick);

    check_submissions(submissions, "/s/t", slots(saturday, 0, 5, 30));
    check_complete(*t);
}

///
/// @brief Verifies that a task whose job spans midnight and then aborts resumes the series of the new day after a run
///        by hand, for both time and today series.
///
ECF_TEST_CASE(test_task_series_aborted_after_midnight_resumes_after_rerun) {
    // The 12:00 job is still active at midnight, and aborts at 00:01 on Saturday; run again by hand at 13:10, the
    // task resumes the series of Saturday, as when it aborts before midnight.
    //
    // suite s
    //   clock real 16.10.2009 09:00   # Friday
    //   edit ECF_TRIES 1
    //   task t
    //     time 10:00 20:00 01:00      (also run with: today 10:00 20:00 01:00)
    for (bool today : {false, true}) {
        ECF_TEST_CONTEXT((today ? "today" : "time")) {
            Defs defs;
            suite_ptr suite = defs.add_suite("s");
            suite->addClock(ClockAttr(Instant(friday, hours(9))));
            suite->add_variable("ECF_TRIES", "1"); // an aborted task is not submitted again
            task_ptr t = suite->add_task("t");
            if (today) {
                t->addToday(TodayAttr(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0)));
            }
            else {
                t->addTime(TimeAttr(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0)));
            }
            defs.beginAll();

            auto on_tick = [&t](const Instant& now) {
                if (now == Instant(saturday, minutes(1))) {
                    t->set_state(NState::ABORTED);
                }
                else if (now == Instant(saturday, hours(13) + minutes(10))) {
                    ECF_REQUIREM(t->state() == NState::ABORTED,
                                 {"Expected the task to be aborted, found ", NState::toString(t->state())});
                    // a run by hand, simulated without the command: unlike --run, it leaves the guard of the series as
                    // it is (the commands are tested in U_Base/T_TimeSeriesUserCommands)
                    t->miss_next_time_slot();
                    t->set_state(NState::SUBMITTED);
                    t->set_state(NState::ACTIVE);
                    t->set_state(NState::COMPLETE);
                }
            };
            auto completes = [](const Submittable&, const Instant&, const Instant& submitted) {
                return submitted != Instant(friday, hours(12));
            };
            auto submissions = run_minute_by_minute(defs, hours(36), completes, on_tick);

            auto expected      = slots(friday, 10, 3, 60);
            auto saturday_runs = slots(saturday, 14, 7, 60);
            expected.insert(expected.end(), saturday_runs.begin(), saturday_runs.end());
            check_submissions(submissions, "/s/t", expected);
            check_complete(*t);
        }
    }
}

///
/// @brief Verifies that a family whose task spans midnight and then aborts resumes its series of the new day after that
///        task is run by hand.
///
ECF_TEST_CASE(test_family_series_aborted_after_midnight_resumes_after_rerun) {
    // As test_task_series_aborted_after_midnight_resumes_after_rerun, with the series on the family.
    //
    // suite s
    //   clock real 16.10.2009 09:00   # Friday
    //   edit ECF_TRIES 1
    //   family f
    //     time 10:00 20:00 01:00
    //     task t
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(9))));
    suite->add_variable("ECF_TRIES", "1"); // an aborted task is not submitted again
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0)));
    task_ptr t = f->add_task("t");
    defs.beginAll();

    auto on_tick = [&t](const Instant& now) {
        if (now == Instant(saturday, minutes(1))) {
            t->set_state(NState::ABORTED);
        }
        else if (now == Instant(saturday, hours(13) + minutes(10))) {
            ECF_REQUIREM(t->state() == NState::ABORTED,
                         {"Expected the task to be aborted, found ", NState::toString(t->state())});
            // a run by hand, simulated without the command: unlike --run, it leaves the guard of the series as it is
            // (the commands are tested in U_Base/T_TimeSeriesUserCommands)
            t->miss_next_time_slot();
            t->set_state(NState::SUBMITTED);
            t->set_state(NState::ACTIVE);
            t->set_state(NState::COMPLETE);
        }
    };
    auto completes = [](const Submittable&, const Instant&, const Instant& submitted) {
        return submitted != Instant(friday, hours(12));
    };
    auto submissions = run_minute_by_minute(defs, hours(36), completes, on_tick);

    auto expected      = slots(friday, 10, 3, 60);
    auto saturday_runs = slots(saturday, 14, 7, 60);
    expected.insert(expected.end(), saturday_runs.begin(), saturday_runs.end());
    check_submissions(submissions, "/s/f/t", expected);
    check_complete(*f);
}

///
/// @brief Verifies that forcing the state of a sibling that never ran does not release the hold of a family whose run
///        spanned midnight, so that it does not requeue.
///
ECF_TEST_CASE(test_family_series_with_sibling_aborted_by_force_does_not_requeue) {
    // The run of the family spans midnight through its task a. Its task b, which never ran, is aborted and then
    // completed by force on Saturday: no job of b ended, so the family keeps holding its requeue.
    //
    // suite s
    //   clock real 16.10.2009 09:00   # Friday
    //   family f
    //     time 10:00 20:00 01:00
    //     task a                      # active from 10:00 on Friday until 12:00 on Saturday
    //     task b                      # suspended; aborted at 12:30 and completed at 13:10 on Saturday
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(9))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0)));
    task_ptr a = f->add_task("a");
    task_ptr b = f->add_task("b");
    b->addDefStatus(DState::SUSPENDED);
    defs.beginAll();

    const TimeSeries& series = f->timeVec().front().time_series();
    auto on_tick             = [&](const Instant& now) {
        if (now == Instant(saturday, hours(12) + minutes(30))) {
            ECF_REQUIRE(series.held_across_midnight());
            b->set_state(NState::ABORTED); // as --force aborted does
            ECF_CHECKM(series.held_across_midnight(), "Expected the hold to survive the abort of b");
        }
        else if (now == Instant(saturday, hours(13) + minutes(10))) {
            b->set_state(NState::COMPLETE); // as --force complete does; b has no series of its own to reset
        }
    };
    auto completes = [](const Submittable&, const Instant& now, const Instant&) {
        return now == Instant(saturday, hours(12));
    };
    auto submissions = run_minute_by_minute(defs, hours(30), completes, on_tick);

    check_submissions(submissions, "/s/f/a", {Instant(friday, hours(10))});
    check_submissions(submissions, "/s/f/b", {});
    check_complete(*f);
}

///
/// @brief Verifies that a task run by hand while its family waits for Sunday is requeued when it completes on Saturday,
///        and then runs the series of Sunday from its first slot.
///
ECF_TEST_CASE(test_task_series_run_by_hand_under_holding_family_day) {
    // Run by hand on Friday while its family holds it until Sunday, the task is active across a midnight that it
    // does not see (the day of its family holds it). Its completion at 12:00 on Saturday, later in the day than its
    // begin, requeues it, as before this fix; the family day holds it until Sunday, whose whole series it then runs
    // (before this fix, only the first slot: the time of day of the requeue on Saturday held the rest).
    //
    // suite s
    //   clock real 16.10.2009 10:00   # Friday
    //   family f
    //     day sunday
    //     task t                      # run by hand at 11:00 on Friday; completes at 12:00 on Saturday
    //       time 00:00 23:30 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addDay(DayAttr(DayAttr::SUNDAY));
    task_ptr t = f->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    defs.beginAll();

    auto on_tick = [&t](const Instant& now) {
        if (now == Instant(friday, hours(11))) {
            // a run by hand, simulated without the command: unlike --run, it leaves the guard of the series as it is
            // (the commands are tested in U_Base/T_TimeSeriesUserCommands)
            t->miss_next_time_slot();
            t->set_state(NState::SUBMITTED);
            t->set_state(NState::ACTIVE);
        }
        else if (now == Instant(saturday, hours(12))) {
            t->set_state(NState::COMPLETE);
            ECF_CHECKM(t->state() == NState::QUEUED,
                       {"Expected the task to be requeued, found ", NState::toString(t->state())});
        }
    };
    auto submissions = run_minute_by_minute(defs, hours(39), completes_immediately, on_tick);

    check_submissions(submissions, "/s/f/t", slots(sunday, 0, 3, 30));
}

///
/// @brief Verifies that a task that waits across midnight, aborts on Friday and completes early on Saturday does not
///        requeue, for both time and today series.
///
ECF_TEST_CASE(test_task_series_aborted_across_midnight_after_waiting_does_not_requeue) {
    // The task waits across one midnight; its first run starts at 23:00 on Friday, aborts at 23:35, and completes at
    // 00:05 on Saturday without a command of the user (e.g. a late --complete of its job; --force complete would
    // start a new run instead). No requeue recorded a time of day since the wait, so the start of the run does.
    //
    // suite s
    //   clock real 15.10.2009 10:00   # Thursday
    //   edit ECF_TRIES 1
    //   task t                        # suspended until 23:00 on Friday
    //     time 00:00 23:30 00:30      (also run with: today 00:00 23:30 00:30)
    for (bool today : {false, true}) {
        ECF_TEST_CONTEXT((today ? "today" : "time")) {
            Defs defs;
            suite_ptr suite = defs.add_suite("s");
            suite->addClock(ClockAttr(Instant(thursday, hours(10))));
            suite->add_variable("ECF_TRIES", "1"); // an aborted task is not submitted again
            task_ptr t = suite->add_task("t");
            if (today) {
                t->addToday(TodayAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
            }
            else {
                t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
            }
            t->addDefStatus(DState::SUSPENDED);
            defs.beginAll();

            auto on_tick = [&t](const Instant& now) {
                if (now == Instant(friday, hours(23))) {
                    t->resume();
                }
                else if (now == Instant(friday, hours(23) + minutes(35))) {
                    t->set_state(NState::ABORTED);
                }
                else if (now == Instant(saturday, minutes(5))) {
                    t->set_state(NState::COMPLETE); // not a command of the user
                }
            };
            auto completes   = [](const Submittable&, const Instant&, const Instant&) { return false; };
            auto submissions = run_minute_by_minute(defs, hours(39), completes, on_tick);

            check_submissions(submissions, "/s/t", {Instant(friday, hours(23))});
            check_complete(*t);
        }
    }
}

///
/// @brief Verifies that a task whose job stays submitted across midnight does not requeue, even when it completes late
///        the next day, for both time and today series.
///
ECF_TEST_CASE(test_task_series_submitted_across_midnight_does_not_requeue) {
    // The 23:30 job stays submitted across midnight, and completes at 23:15 on Saturday: later in the day than the
    // time of the last requeue (23:00 on Friday), so that only the state of the task at midnight holds the requeue.
    //
    // suite s
    //   clock real 16.10.2009 23:00   # Friday
    //   task t
    //     time 00:00 23:30 00:30      (also run with: today 00:00 23:30 00:30)
    for (bool today : {false, true}) {
        ECF_TEST_CONTEXT((today ? "today" : "time")) {
            Defs defs;
            suite_ptr suite = defs.add_suite("s");
            suite->addClock(ClockAttr(Instant(friday, hours(23))));
            task_ptr t = suite->add_task("t");
            if (today) {
                t->addToday(TodayAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
            }
            else {
                t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
            }
            defs.beginAll();

            const Instant late = Instant(friday, hours(23) + minutes(30));
            auto activates     = [late](const Submittable&, const Instant& now, const Instant& submitted) {
                return submitted != late || now == Instant(saturday, hours(23) + minutes(10));
            };
            auto completes = [late](const Submittable&, const Instant& now, const Instant& submitted) {
                return submitted != late || now == Instant(saturday, hours(23) + minutes(15));
            };
            auto submissions =
                run_minute_by_minute(defs, hours(24) + minutes(50), completes, [](const Instant&) {}, activates);

            check_submissions(submissions, "/s/t", {Instant(friday, hours(23)), late});
            check_complete(*t);
        }
    }
}

///
/// @brief Verifies that a task active for a whole day, from Friday to Saturday under a family with day Friday,
///        completes without requeuing.
///
ECF_TEST_CASE(test_task_series_under_family_day_active_across_midnight_does_not_requeue) {
    // The day of the family stays free at midnight while its task is active, so the task learns of the change of
    // day; its run ends later in the day than it started, so only that holds the requeue.
    //
    // suite s
    //   clock real 15.10.2009 10:00   # Thursday
    //   family f
    //     day friday
    //     task t                      # suspended until 23:00 on Friday; active until 23:10 on Saturday
    //       time 00:00 23:30 00:30
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(thursday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addDay(DayAttr(DayAttr::FRIDAY));
    task_ptr t = f->add_task("t");
    t->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(23, 30), TimeSlot(0, 30)));
    t->addDefStatus(DState::SUSPENDED);
    defs.beginAll();

    auto on_tick = [&t](const Instant& now) {
        if (now == Instant(friday, hours(23))) {
            t->resume();
        }
    };
    auto completes = [](const Submittable&, const Instant& now, const Instant&) {
        return now == Instant(saturday, hours(23) + minutes(10));
    };
    auto submissions = run_minute_by_minute(defs, hours(62), completes, on_tick);

    check_submissions(submissions, "/s/f/t", {Instant(friday, hours(23))});
    check_complete(*t);
    check_complete(*f);
}

///
/// @brief Creates a suite, begun on Friday at 10:00, whose family runs a series on Saturday, with a mirrored task.
///
/// suite s
///   clock real 16.10.2009 10:00   # Friday
///   family f
///     time 00:00 02:00 00:30
///     day saturday
///     task t
///     task m
///       mirror --name M --remote_path /s/t --remote_host h --remote_port 3141
///
/// The mirror is added after the begin, and the definition is driven without generating jobs, so that no
/// mirror service is started: the remote states are reported directly to the mirrored task.
///
/// @param[out] defs The definition to populate; it is begun.
///
void make_family_with_mirrored_child(Defs& defs) {
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(10))));
    family_ptr f = suite->add_family("f");
    f->addTime(TimeAttr(TimeSlot(0, 0), TimeSlot(2, 0), TimeSlot(0, 30)));
    f->addDay(DayAttr(DayAttr::SATURDAY));
    f->add_task("t");
    task_ptr m = f->add_task("m");
    defs.beginAll();
    m->addMirror(MirrorAttr(m.get(), "M", "/s/t", "h", "3141", "120", false, "", "", false));
}

///
/// @brief Updates the calendar of the single suite of @p defs minute by minute, without generating jobs.
///
/// @param[in,out] defs    Definition, already begun, with a single suite.
/// @param[in]     until   Suite time of the last call of @p on_tick.
/// @param[in]     on_tick Action applied at each minute, before the calendar is updated.
///
void update_calendar_until(Defs& defs, const Instant& until, const OnTick& on_tick) {
    CalendarUpdateParams params(minutes(1));
    const Calendar& calendar = defs.suites().front()->calendar();
    while (calendar.suiteTime() < until) {
        on_tick(calendar.suiteTime());
        defs.updateCalendar(params);
    }
    on_tick(calendar.suiteTime());
}

///
/// @brief Verifies that a remote run reported by a mirrored task before midnight does not hold the time series of its
///        waiting family.
///
ECF_TEST_CASE(test_family_series_with_mirrored_child_run_queued_across_midnight) {
    // A remote run, reported by a mirrored task while the family waits for Saturday, is not a run of the family.
    Defs defs;
    make_family_with_mirrored_child(defs);
    node_ptr f               = defs.findAbsNode("/s/f");
    node_ptr m               = defs.findAbsNode("/s/f/m");
    const TimeSeries& series = f->timeVec().front().time_series();

    m->setStateOnly(NState::ACTIVE, true);
    m->setStateOnly(NState::COMPLETE, true);
    ECF_REQUIREM(f->state() == NState::QUEUED,
                 {"Expected the family to be queued, found ", NState::toString(f->state())});

    bool checked = false;
    auto on_tick = [&](const Instant& now) {
        if (now == Instant(saturday, hours(0))) {
            ECF_CHECKM(!series.held_across_midnight(), "Expected no hold: a remote run is not a local one");
            checked = true;
        }
    };
    update_calendar_until(defs, Instant(saturday, hours(0)), on_tick);
    ECF_CHECK(checked);
}

///
/// @brief Verifies that a family active at midnight only through a mirrored task is not held, and can still run its
///        series of the new day.
///
ECF_TEST_CASE(test_family_series_active_by_mirrored_child_across_midnight) {
    // A remote job, reported active across midnight by a mirrored task that sets the state of its family, is not a
    // run of the family, which merely waits: the whole series of Saturday remains to run.
    Defs defs;
    make_family_with_mirrored_child(defs);
    node_ptr f               = defs.findAbsNode("/s/f");
    node_ptr m               = defs.findAbsNode("/s/f/m");
    const TimeSeries& series = f->timeVec().front().time_series();
    TimeSlot the_min, the_max;
    series.min_max_time_slots(the_min, the_max);

    bool checked = false;
    auto on_tick = [&](const Instant& now) {
        if (now == Instant(friday, hours(23))) {
            m->setStateOnly(NState::ACTIVE, true);
            m->set_most_significant_state_up_node_tree();
            ECF_REQUIREM(f->state() == NState::ACTIVE,
                         {"Expected the family to be active, found ", NState::toString(f->state())});
        }
        else if (now == Instant(saturday, hours(0))) {
            ECF_CHECKM(!series.held_across_midnight(), "Expected no hold: a remote job is not a local one");
            ECF_CHECKM(TimeSeries(series).checkForRequeue(f->suite()->calendar(), the_min, the_max),
                       "Expected the time of day of Friday to be forgotten");
            checked = true;
        }
    };
    update_calendar_until(defs, Instant(saturday, hours(0)), on_tick);
    ECF_CHECK(checked);
}

///
/// @brief Verifies that an aborted family is not held at midnight by a mirrored task that reports an active remote job.
///
ECF_TEST_CASE(test_family_series_aborted_with_mirrored_child_active_across_midnight) {
    // A remote job, reported active across midnight by a mirrored task of an aborted family, is not a job of the
    // family in flight.
    Defs defs;
    make_family_with_mirrored_child(defs);
    node_ptr f               = defs.findAbsNode("/s/f");
    node_ptr t               = defs.findAbsNode("/s/f/t");
    node_ptr m               = defs.findAbsNode("/s/f/m");
    const TimeSeries& series = f->timeVec().front().time_series();

    bool checked = false;
    auto on_tick = [&](const Instant& now) {
        if (now == Instant(friday, hours(23))) {
            t->suspend(); // otherwise the aborted task is submitted again
            t->set_state(NState::ABORTED);
            m->setStateOnly(NState::ACTIVE, true);
        }
        else if (now == Instant(saturday, hours(0))) {
            ECF_REQUIREM(f->state() == NState::ABORTED,
                         {"Expected the family to be aborted, found ", NState::toString(f->state())});
            ECF_CHECKM(!series.held_across_midnight(), "Expected no hold: a remote job is not a local one");
            checked = true;
        }
    };
    update_calendar_until(defs, Instant(saturday, hours(0)), on_tick);
    ECF_CHECK(checked);
}

//
// A node in any other state at midnight keeps the guard as it was
//

///
/// @brief Verifies that a task aborted before midnight and still aborted after it resumes the series of the new day
///        once it is run by hand.
///
ECF_TEST_CASE(test_task_series_aborted_across_midnight_resumes_after_rerun) {
    // The 12:00 job aborts, and the task stays aborted across midnight; run again by hand on Saturday at 13:10,
    // it resumes the series of Saturday. The run is simulated without the command (whose reset would make the time
    // of day irrelevant): the requeue proceeds because 13:10 is later in the day than the time of
    // the last requeue (11:00 on Friday), which still guards the series of an aborted task.
    //
    // suite s
    //   clock real 16.10.2009 09:00   # Friday
    //   edit ECF_TRIES 1
    //   task t
    //     time 10:00 20:00 01:00
    Defs defs;
    suite_ptr suite = defs.add_suite("s");
    suite->addClock(ClockAttr(Instant(friday, hours(9))));
    suite->add_variable("ECF_TRIES", "1"); // an aborted task is not submitted again
    task_ptr t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(10, 0), TimeSlot(20, 0), TimeSlot(1, 0)));
    defs.beginAll();

    auto on_tick = [&t](const Instant& now) {
        if (now == Instant(friday, hours(12) + minutes(1))) {
            t->set_state(NState::ABORTED);
        }
        else if (now == Instant(saturday, hours(13) + minutes(10))) {
            ECF_REQUIREM(t->state() == NState::ABORTED,
                         {"Expected the task to be aborted, found ", NState::toString(t->state())});
            // a run by hand, simulated without the command: unlike --run, it leaves the guard of the series as it is
            // (the commands are tested in U_Base/T_TimeSeriesUserCommands)
            t->miss_next_time_slot();
            t->set_state(NState::SUBMITTED);
            t->set_state(NState::ACTIVE);
            t->set_state(NState::COMPLETE);
        }
    };
    auto completes = [](const Submittable&, const Instant&, const Instant& submitted) {
        return submitted != Instant(friday, hours(12));
    };
    auto submissions = run_minute_by_minute(defs, hours(36), completes, on_tick);

    auto expected      = slots(friday, 10, 3, 60);
    auto saturday_runs = slots(saturday, 14, 7, 60);
    expected.insert(expected.end(), saturday_runs.begin(), saturday_runs.end());
    check_submissions(submissions, "/s/t", expected);
    check_complete(*t);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
