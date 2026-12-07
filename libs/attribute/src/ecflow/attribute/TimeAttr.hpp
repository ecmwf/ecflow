// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief isFree is called when a node is queued. If it returns true, Task can be submitted
/// checkForRequeue: is called when a node has completed, and need to determine if it should run again.
/// These are different/orthogonal concerns.
/// There is a *separate* issue of whether nodes should be queued when a node is *manually*
///    a/ Set complete
///    b/ Runs and then completes
///
/// For a *single* time slot we cannot requeue.
/// Hence, we checkForRequeue that takes as parameters max/min time slots, so we **treat**
/// Multiple single slot as a series.
///
///                                               isFree:hhhhhhhhhhhhhhhhh
///                                               Begin:
///                                               V
/// checkForRequeue:rrrrrrrrrrrrrrrrhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh   10:00
/// checkForRequeue:rrrrrrrrrrrrrrrrrrrrrrrrrrrrrhhhhhhhhhhhhhhhhhhhhhhh   11:00
/// checkForRequeue:rrrrrrrrrrrrrrrrrrrrrrrrrrrrrhhhhhhhhhhhhhhhhhhhhhhh   for both 10:00 and 11:000 together
///          isFree:hhhhhhhhhhhhhhhhffffffffffffffffffffffffffffffffffff   *once* free we stay free (single slot *only*)
///          begin :                |                           |
///           V                     |                           |
///    Time   ======================0============0==============0=============
///                               10:00        11:00         Midnight
///
///                                                     isFree:hhhhhhhhhhhhhhhhhh
///                                                      V
///   CheckForRequeue:rrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrhhhhhhhhhhhhhhhhhhhhhhhhhhhhh
///            isFree:hhhhhhhFhhhhFhhhhFhhhhFhhhhFhhhhFhhhhhhhhhhhhhhhhhhhhhhhhhhhh
///              V           |    |    |    |    |    |        |
///   Time   ================o====|====|====|====|====0========0====================
///                      10:00  1    2    3    4  15:00     Midnight
///
/// If the job starts at 10:00 but takes more than 1 hour, then it will miss the 11:00 slot
/// and will have to start at 12:00
///

#include "ecflow/core/TimeSeries.hpp"

class DateAttr; // Used in Why
class DayAttr;  // Used in Why

namespace ecf {
class Calendar;
} // namespace ecf

namespace ecf {

// Use compiler ,  destructor, assignment, copy constructor,
class TimeAttr {
public:
    explicit TimeAttr(const std::string&);
    TimeAttr() = default;
    TimeAttr(int hour, int minute, bool relative = false)
        : ts_(hour, minute, relative) {}
    explicit TimeAttr(const TimeSlot& t, bool relative = false)
        : ts_(t, relative) {}
    explicit TimeAttr(const TimeSeries& ts)
        : ts_(ts) {}
    TimeAttr(const TimeSlot& start, const TimeSlot& finish, const TimeSlot& incr, bool relative = false)
        : ts_(start, finish, incr, relative) {}

    bool operator==(const TimeAttr& rhs) const;
    bool operator<(const TimeAttr& rhs) const { return ts_ < rhs.ts_; }
    bool structureEquals(const TimeAttr& rhs) const;

    /// This can set attribute as free, once free its stays free, until re-queue/reset
    void calendarChanged(const ecf::Calendar& c); // can set attribute free
    void resetRelativeDuration();

    void reset_only() {
        clearFree();
        ts_.reset_only();
    }
    void reset(const ecf::Calendar& c) {
        clearFree();
        ts_.reset(c);
    } // updates state_change_no_
    void requeue(const ecf::Calendar& c, bool reset_next_time_slot = true) {
        clearFree();
        ts_.requeue(c, reset_next_time_slot);
    } // updates state_change_no_

    void miss_next_time_slot(); // updates state_change_no_

    ///
    /// @brief Records that a job was submitted for the node, or a task below it; see TimeSeries::run_started().
    ///
    /// The record is neither persisted nor synchronised, hence the state_change_no_ is not updated. Never throws.
    ///
    /// @param[in] c The calendar of the suite, at the start of the run.
    ///
    void run_started(const ecf::Calendar& c) { ts_.run_started(c); }

    ///
    /// @brief Releases the hold across midnight when the job of the node aborts; see TimeSeries::run_ended().
    ///
    /// The hold is neither persisted nor synchronised, hence the state_change_no_ is not updated. Never throws.
    ///
    void run_ended() { ts_.run_ended(); }

    ///
    /// @brief Applies a change of day to the guard against runs across midnight; see TimeSeries::midnight_passed().
    ///
    /// The guard is neither persisted nor synchronised, hence the state_change_no_ is not updated. Never throws.
    ///
    /// @param[in] node State of the node owning the attribute.
    ///
    void midnight_passed(TimeSeries::NodeAtMidnight node) { ts_.midnight_passed(node); }

    ///
    /// @brief Resets the guard against runs across midnight on a command of the user; see
    /// TimeSeries::reset_midnight_guard().
    ///
    /// The guard is neither persisted nor synchronised, hence the state_change_no_ is not updated. Never throws.
    ///
    /// @param[in] c The calendar of the suite, at the time of the command.
    ///
    void reset_midnight_guard(const ecf::Calendar& c) { ts_.reset_midnight_guard(c); }

    ///
    /// @brief Marks the attribute free, so that isFree() returns true whatever the time, until the free flag is cleared
    ///        (on reset or requeue).
    ///
    /// Set when the dependency is freed, when restoring the state, and by calendarChanged() once the time is reached,
    /// as the time series relies on the requeue to clear it; updates the state change number.
    ///
    void setFree();

    ///
    /// @brief Tells whether the attribute was marked free (see setFree()); the calendar is not consulted.
    ///
    /// @return true when the free flag is set.
    ///
    bool isSetFree() const { return free_; }

    ///
    /// @brief Tells whether the attribute holds its node no longer.
    ///
    /// @param[in] calendar The calendar of the suite.
    /// @return true when the attribute was marked free, or its time series is free for the calendar (a slot of the
    ///         series matches, and the series has not expired).
    ///
    bool isFree(const ecf::Calendar& calendar) const;
    bool checkForRequeue(const ecf::Calendar& c,
                         const TimeSlot& the_min,
                         const TimeSlot& the_max,
                         bool cmd_context = false) const {
        return ts_.checkForRequeue(c, the_min, the_max, cmd_context);
    }
    void min_max_time_slots(TimeSlot& the_min, TimeSlot& the_max) const { ts_.min_max_time_slots(the_min, the_max); }
    bool why(const ecf::Calendar&,
             const std::vector<DayAttr>&,
             const std::vector<DateAttr>&,
             std::string& theReasonWhy) const;

    bool checkInvariants(std::string& errormsg) const { return ts_.checkInvariants(errormsg); }

    // The state_change_no is never reset. Must be incremented if it can affect equality
    // Note: changes in state of ts_, i.e. affect the equality operator (used in test)
    //       must be captured. i.e. things like relative duration & next_time_slot are
    //       reported by the Why command, & hence need to be synced.
    unsigned int state_change_no() const { return state_change_no_; }

    std::string name() const; // for display/gui
    std::string toString() const;
    void write(std::string&) const;
    std::string dump() const;

    // access
    const TimeSeries& time_series() const { return ts_; }

private:
    ///
    /// @brief Clears the free flag (see setFree()); updates the state change number.
    ///
    void clearFree();
    bool is_free(const ecf::Calendar&) const; // ignores free_

private:
    TimeSeries ts_;
    unsigned int state_change_no_{0}; // *not* persisted, only used on server side
    bool free_{false};

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar);
};

} // namespace ecf
