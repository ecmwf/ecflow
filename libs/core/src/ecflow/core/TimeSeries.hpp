// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief Represents a set of time instants (possibly just one)
///

#include <cstdint>
#include <vector>

#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/TimeSlot.hpp"

namespace ecf {
class Calendar;
} // namespace ecf

namespace ecf {
/// TimeSeries can have a single time slot or a series of time slots
///
///
/// We need nextTimeSlot_ data member to record the next valid time slot, otherwise when
/// we have a time series, all times within the time series would be valid for
/// Job submission. We do not know how long a job will run, hence when incrementing
/// the nextTimeSlot_, we need the *NEXT* available time slot *after* the current calendar time.
///
/// Usage pattern is :
///           TimeSeries.calendarChanged()   // Called every minute. Calls isFree(). Once free we stay free, until
///           requeue.
///                                          // At midnight clear time expiration and reset next time slot
///           TimeSeries.isFree(...)         // called when node is QUEUED:
///                                          // during dependency evaluation, checks next time slot, against calendar
///                                          time
///                                          // Once free a node stays free, until requeue()
///           TimeSeries.checkForRequeue();  // called when node is COMPLETE: Checks if next available time slot is
///           valid
///                                          // *Must* return false for last time slot
///                                          // ECFLOW-130 jobs that start before midnight and finish after midnight
///                                          should not requeue
///           TimeSeries.requeue();          // called when node is re-queued.
///                                          // Sets value to next valid time slot after calendar time.
///                                          // Can *expire* the time, relies on TimeSeries.calendarChanged() to clear
///                                          time expiration
///                                          // after midnight
///           TimeSeries.run_started(...);   // called when a job of the node, or of a task below it, is submitted
///           TimeSeries.run_ended();        // called when the job of the node aborts
///           TimeSeries.midnight_passed();  // called at each change of day, *before* calendarChanged(), with the
///                                          // state of the node; decides the guard of ECFLOW-130 below
///           TimeSeries.reset_midnight_guard(...); // called on --run and --force complete/queued of the node
/// ECFLOW-130 jobs that start before midnight and finish after midnight should not requeue

// Use compiler, destructor, copy constructor and assignment operator
class TimeSeries {
public:
    TimeSeries();
    TimeSeries(int hour, int minute, bool relative = false);
    explicit TimeSeries(const TimeSlot&, bool relative = false);
    TimeSeries(const TimeSlot& start, const TimeSlot& finish, const TimeSlot& incr, bool relative = false);

    bool operator<(const TimeSeries& rhs) const;

    // returns true if a state change is made
    // Will clear time expiration flag at midnight
    bool calendarChanged(const ecf::Calendar& c);

    // relative duration stored locally since it can be reset, when used with repeats
    // returns true if relative duration is reset/ i.e. state change has been made
    bool resetRelativeDuration();
    void reset_only();
    void reset(const ecf::Calendar& c);

    // Increment time series. Will find the next time slot after current calendar
    // record the current suite time, to check of jobs finish after midnight
    void requeue(const ecf::Calendar& c, bool reset_next_time_slot = true);

    // Since we can miss next time slot , allow its computation for the
    // use with why command, returns a NULL timeslot if next time is invalid
    // This functionality will mirror the requeue(..) function
    TimeSlot compute_next_time_slot(const ecf::Calendar& c) const;

    // Return true calendar is before or within scheduled time
    bool requeueable(const ecf::Calendar& c) const;

    /// if relativeToSuiteStart returns the relative duration, else returns calendar suite time of day.
    /// The returned resolution is in minutes
    boost::posix_time::time_duration duration(const ecf::Calendar& calendar) const;

    /// If time has expired, returns false
    /// Note: relative means relative to suite start, or relative to the beginning of repeated node.
    /// Is of the form hh:mm.   This means relative has a range 00:00->99.59
    /// For a single slot time series, should not be re queued again, and hence
    /// should fail checkForRequeue. Likewise, when the current value is
    /// the finish, then node should also not be re queued, otherwise the
    /// node will be stuck in queued state.
    bool isFree(const ecf::Calendar& calendar) const;

    /// For single slot time based attributes we need additional context (i.e. the_min, the_max parameter)
    /// in order to determine whether we should re-queue.
    /// Additionally, when we have a time range, what if the last jobs runs over midnight. In this case
    /// we need to return false. i.e. do not re-queue ECFLOW-130
    bool checkForRequeue(const ecf::Calendar& calendar,
                         const TimeSlot& the_min,
                         const TimeSlot& the_max,
                         bool cmd_context = false) const;

    ///
    /// @brief State of the node owning a series at a change of day, as seen by midnight_passed().
    ///
    enum class NodeAtMidnight {
        Waiting, ///< The node is queued, or submitted or active only through mirrored tasks (remote runs).
        Running, ///< The node, or a local task below it, has a job submitted or active.
        Other    ///< Neither of the above, e.g. aborted or complete; the guard is left as it was.
    };

    ///
    /// @brief Records that a run of the node owning the series has started.
    ///
    /// To be called when a job is submitted for the node, or for a task below it. The record is cleared by the next
    /// reset or requeue of the series, or command of the user (reset_midnight_guard()), and is used by
    /// midnight_passed(). When no time of day is recorded for the
    /// guard of checkForRequeue() (it was forgotten at a change of day, or the series expired), the time of day of
    /// the start is recorded, so that a run ending after midnight is held as if the series had been requeued then.
    /// Neither is persisted nor synchronised. Never throws.
    ///
    /// @param[in] c The calendar of the suite, at the start of the run.
    ///
    void run_started(const ecf::Calendar& c);

    ///
    /// @brief Resets the guard of checkForRequeue() against runs across midnight, on a command of the user.
    ///
    /// To be called when the user runs the node (--run), forces it complete or queued (--force), as requeue()
    /// does for --requeue: the explicit command starts a new run of the node at the current time. Any hold set by
    /// midnight_passed() and the record of a run started are cleared, and the current time of day is recorded, so
    /// that a run started by the command and ending after the next midnight is still held. The next time slot and
    /// the validity of the series are unchanged. Only a series with an increment and not relative to the suite
    /// start records the time of day. Never throws.
    ///
    /// @param[in] c The calendar of the suite, at the time of the command.
    ///
    void reset_midnight_guard(const ecf::Calendar& c);

    ///
    /// @brief Releases the hold set by midnight_passed() when the job of the node, or the last job in flight below
    /// it, aborts.
    ///
    /// An aborted job no longer runs across midnight; the guard of checkForRequeue() reverts to the time of day
    /// recorded at the last reset, requeue, command of the user or start of a run. Never throws.
    ///
    void run_ended() { heldAcrossMidnight_ = false; }

    ///
    /// @brief Applies a change of day to the guard of checkForRequeue() against runs across midnight.
    ///
    /// A node whose run started before midnight and ends after it must not be requeued into the series of the new
    /// day (ECFLOW-130). At each change of day:
    ///
    /// - a node with a job in flight, or a queued node whose run started since the last reset or requeue (see
    ///   run_started()), holds the requeue until the next reset or requeue of the series, until a command of the
    ///   user (reset_midnight_guard()), or until the job of the node, or the last job in flight below it, aborts
    ///   (run_ended());
    /// - any other queued node merely waited across midnight: the time of day recorded at the last reset or
    ///   requeue is forgotten, so that the whole series of the new day runs;
    /// - in any other state, the guard is left unchanged.
    ///
    /// Only a series with an increment and not relative to the suite start is affected. The next time slot and the
    /// validity of the series are unchanged. Never throws.
    ///
    /// @param[in] node State of the node owning the series.
    ///
    void midnight_passed(NodeAtMidnight node);

    ///
    /// @brief Returns true when the requeue is held because a run was outstanding at a change of day.
    ///
    /// @return True after midnight_passed() found a run outstanding, until the next reset or requeue, until
    ///         reset_midnight_guard(), or until run_ended().
    ///
    bool held_across_midnight() const { return heldAcrossMidnight_; }

    void min_max_time_slots(TimeSlot& the_min, TimeSlot& the_max) const;

    // Called when explicitly Free holding time dependency. via FreeDepCmd
    // We want to avoid the next time slot.
    void miss_next_time_slot();

    void why(const ecf::Calendar&, std::string& theReasonWhy) const;

    bool hasIncrement() const { return !finish_.isNULL(); }
    const TimeSlot& start() const { return start_; }
    const TimeSlot& finish() const { return finish_; }
    const TimeSlot& incr() const { return incr_; }
    const TimeSlot& value() const { return nextTimeSlot_; }
    bool relative() const { return relativeToSuiteStart_; }
    void free_slots(std::vector<boost::posix_time::time_duration>&) const;

    void print(std::string&) const;
    bool operator==(const TimeSeries& rhs) const;
    bool operator!=(const TimeSeries& rhs) const { return !operator==(rhs); }
    bool structureEquals(const TimeSeries& rhs) const;

    /// returns true if no time specified
    bool isNULL() const { return start_.isNULL(); }

    std::string state_to_string(bool isFree) const;
    void write_state(std::string&, bool free) const;
    void write_state_for_gui(std::string&, bool free) const;
    std::string toString() const;
    void write(std::string&) const;
    std::string dump() const;
    bool checkInvariants(std::string& errormsg) const;

    /// expects HH:MM or +HH:MM will throw std:runtime_error for errors,
    /// *if* hour not in range(0-24), minutes(0-59), *and* check_time parameter is enabled
    static bool getTime(const std::string& time, int& hour, int& min, bool check_time = true);

    /// extract string like
    ///     time +00:00 20:00 00:10 # this is a comment which will be ignored. index = 1
    ///     time +20:00        // index = 1
    ///     today 20:00        // index = 1
    ///     +00:00 20:00 00:10 // index = 0
    ///     +20:00             // index = 0
    /// will throw std:runtime_error for errors
    /// will assert if index >= lineTokens.size()
    static ecf::TimeSeries create(size_t& index, // where we should start
                                  const std::vector<std::string>& lineTokens,
                                  bool read_state = false);

    // like above but string should not contain "time"
    static ecf::TimeSeries create(const std::string& str);

    // Parse state associated with the time series: Ignores attributes like free.
    static void parse_state(size_t index, const std::vector<std::string>& lineTokens, ecf::TimeSeries& ts);
    void set_isValid(bool b) { isValid_ = b; }                          // for test only
    void set_next_time_slot(const TimeSlot& ts) { nextTimeSlot_ = ts; } // needed for test only
    const TimeSlot& get_next_time_slot() const { return nextTimeSlot_; }

    // Is the time still valid, return false means time has expired.
    bool is_valid() const { return isValid_; }

private:
    static void testTime(int hour, int minute);

    // HANDLE CASE WHERE FINISH MINUTES IS NOT DIVISIBLE BY THE INCREMENT
    // time 00:00 23:59 00:10  last valid time is 23:50
    // time 00:30 23:59 04:00  last valid time is 20:30
    // The last valid time here is 23:50/20:30 must return false, to stop node being
    // stuck in queued mode In the case where the FINISH is NOT a multiple of the increment
    // Need a different mechanism to determine the end.
    void compute_last_time_slot(); // only call for series

    bool match_duration_with_time_series(const boost::posix_time::time_duration& relative_or_real_td) const;

private:
    TimeSlot start_;
    TimeSlot finish_;
    TimeSlot incr_;
    TimeSlot nextTimeSlot_; // nextTimeSlot_ >= start && is incremented by incr
    /// Suite time of day of the last reset, requeue or command of the user (or of the start of a run, when none is
    /// recorded), for a series with an increment: a completion earlier in the day holds the requeue (ECFLOW-130).
    /// Forgotten by midnight_passed() for a node that waited across midnight, and by checkForRequeue() once passed.
    /// Not persisted. See also heldAcrossMidnight_.
    mutable TimeSlot suiteTimeAtRequeue_;
    bool runStarted_{false}; ///< A run started since the last reset/requeue/command (run_started()); not persisted.
    bool heldAcrossMidnight_{false}; ///< A run was outstanding at a change of day (midnight_passed()); not persisted.
    boost::posix_time::time_duration relativeDuration_;
    boost::posix_time::time_duration lastTimeSlot_; // Only used when we have a series, can be generated
    bool relativeToSuiteStart_{false};
    bool isValid_{true}; // Needed for single slot to avoid multiple jobs submissions

private:
    // Note: isValid_      is persisted for use by why() command on the client side.
    // Note: nextTimeSlot_ is persisted for use by why() command on the client side.
    // Note: relativeDuration_ is persisted for use by why() command on the client side.
    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/);
};

std::ostream& operator<<(std::ostream& os, const TimeSeries*);
std::ostream& operator<<(std::ostream& os, const TimeSeries&);

} // namespace ecf
