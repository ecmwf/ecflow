// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief The calendar encapsulates date and time. The date is derived from the time.
///        The calendar object is initialised when the suite begins.
///
/// After each update the calendar will store the duration between the init() function
/// call and the update() function call.
/// The calendar is to be used for all reference to time and date
/// This will stop different time functionality from getting out of step.
///
/// Examples of Use of calendar are:
///   o Generated time variables
///   o Time dependent attributes: TimeAttr,TodaySeries,CronAttr,DateAttr,DayAttr
///     ****************************************************************************
///     ** A time attribute can have a +, which means time relative to suite start
///     ** This is stored on the TimeSeries, as it isNode/Attribute specific.
///     ** i.e. repeated families will have its own relative start time.
///     *****************************************************************************
///
/// DESIGN CONSIDERATIONS:
///   Real and Hybrid:
///   Real
///     calendar is like a normal calendar where time and date are related
///     and day/date changes at midnight.
///   Hybrid:
///     There is currently confusion about how this is supposed to work.
///     The date is not supposed to change. (According to John date updates at suite restart?)
///     This has important implications, i.e. does the day change ?
///     If the day does not change, then many of suites will never complete.
///       i.e. if we use repeat, with a single time series,  "time 10:00"
///     *** This relies on a day change to reset time attribute at midnight. ****
///  Conclusion: Will support day change for both REAL and HYBRID (date does not change)
///
/// Calendar Updates:
///   How and when should we update the calendar?
///     In both the approaches below we need to make a distinction/separation
///     between the server poll and calendar update. This is required for testing
///
///   o Poll/Job submission interval in server is used to update calendar .
///     +: No time slots will be missed. even if server is suspended/restarted.
///        since suspending the server, also suspends the calendar updates
///     +: Suite relative times will continue to work even after server stopped/started
///     +: Avoids additional system call.
///     +: Lead's to more deterministic behaviour
///     -: If server is suspended and restarted the calendar will NOT be in
///        phase with system clock. (It is not clear to me why this should be an issue?)
///     ?: If the server is run for several days is there a possibility for the poll
///        update to get out of skew with real time. This is only possible if
///        job dependencies take more the 60 seconds to resolve.
///      *** THIS FUNCTIONALITY NEEDS TO BE ADVERTISED, SO THAT USERS ARE AWARE OF IT
///      *** THIS FUNCTIONALITY IS AVAILABLE VIA -s flag on the clock attribute .i.e
///      *** the -s stand's for stop start clock in line with the server
///            clock real 20.1.2007 +01:00 -s
///            clock hybrid -s
///
///   o Poll/Job submission interval in server is used Initiate an update of calendar via a system call.
///     +: calendar is always in phase with system clock.
///        Many task job dependencies depend on ordering based on real time.
///     -: Requires additional system call for each poll in the server
///     -: Time slots can be missed. (i.e. if server suspended/restarted).
///        There is no catch up. (?? See TimeDependencies.ddoc)
///     -: Relative times will not be adhered too, when server stopped/started.
///     -: Will require more manual intervention ?
///
///  Conclusion:: The clock attribute will be changed to add both capabilities
///
///  Resolution: Will support 1 minute resolution
///

#include <cstdint>
#include <iostream>
#include <vector>

#include "ecflow/core/chrono/Chrono.hpp"

namespace cereal {
class access;
}

namespace ecf {

class CalendarUpdateParams; // forward declare

class Calendar {
public:
    enum Clock_t {
        REAL,  // like a normal clock
        HYBRID // date does not change, but will support day change. See Above.
    };

    /// Defaults to the REAL clock
    Calendar();
    Calendar(const Calendar&);
    Calendar& operator=(const Calendar&);
    bool operator==(const Calendar&) const;

    /// Initialise the Calendar.
    void init(Clock_t clock);

    // for test init and begin calendar
    void init(const ecf::Instant& time, Clock_t clock = Calendar::REAL);

    /// Start the Calendar.  Parameter time can include gain.
    void begin(const ecf::Instant&);

    /// Update the calendar using the input. Will Store internally the time duration
    /// between the init() function call and the last update.
    /// The for_test parameter is *ONLY* used if we are using real time calendar
    void update(const ecf::CalendarUpdateParams&);

    /// This is used to improve resolution of state change time. ECFLOW-1512
    void update_duration_only(ecf::Instant& time_now);

    // Used for test only, will call the function above
    void update(const ecf::Duration&);
    void update(const ecf::Instant& time_now);

    // The following were added as a performance optimisation
    // Represent a day within a week (range 0==Sun to 6==Sat)
    int day_of_week() const;  // same as suiteTime().date().day_of_week()
    int day_of_year() const;  // same as suiteTime().date().day_of_year()
    int day_of_month() const; // same as suiteTime().date().day()
    int month() const;        // same as suiteTime().date().month()
    int year() const;         // same as suiteTime().date().year()

    /// returns true if the day changed, this will update for REAL and HYBRID .
    bool dayChanged() const { return dayChanged_; }

    /// returns the last calendar increment
    const ecf::Duration& calendarIncrement() const { return increment_; }

    /// return the init() time + the accumulated duration from calls to update(...)
    /// This should only be used when this calendar is real.
    const ecf::Instant& suiteTime() const { return suiteTime_; }
    std::string suite_time_str() const;

    // duration since last call to init, essentially suite duration
    const ecf::Duration& duration() const { return duration_; }

    /// return real time, when the calendar was begun/initialised.
    /// This is used to update the duration_, which is recorded for each state change in the node
    /// Hence to when we can compute when a state change occurred by using:
    ///   auto time_of_state_change = begin_time() + node->get_state().second(duration)
    const ecf::Instant& begin_time() const { return initLocalTime_; }

    /// return the date, for real calendar this corresponds to the date on suiteTime_
    /// for hybrid,  the date does not change, and hence we return date for initTime_
    ecf::Date date() const;

    /// The calendar type. For hybrid clocks the date does not update.
    bool hybrid() const { return ctype_ == Calendar::HYBRID; }

    /// for debug
    void dump(const std::string& title) const;

    /// for debug
    std::string toString() const;

    void write_state(std::string&) const;
    void read_state(const std::string& line, const std::vector<std::string>& lineTokens);

    bool checkInvariants(std::string& errorMsg) const;

    // allow Suite memento to update calendar type
    void set_clock_type(Clock_t ct) { ctype_ = ct; }

    ///
    /// @brief Returns the current time in UTC, in whole seconds.
    ///
    /// Durations are computed from this time, because the local time can be moved by the changes to and from daylight
    /// saving time.
    ///
    /// @return The current time.
    ///
    static ecf::Instant second_clock_time();

    ///
    /// @brief Tells whether the calendar is not initialised yet.
    ///
    /// @return true if the calendar has no initial time.
    ///
    bool is_unset() const { return initTime_.is_unset(); }

private:
    void assign(const Calendar& rhs);

    ecf::Instant initTime_;      // When calendar was started, suite time(could be in the past OR real time)
    ecf::Instant suiteTime_;     // The suite time for hybrid DATE does not change.
    ecf::Instant initLocalTime_; // Real Time: When calendar was started, used to work out duration_
    ecf::Instant lastTime_;      // Real Time: Used to calculate calendarIncrement
    ecf::Duration duration_;     // duration since last call to init/begin, used on Node for late and autocancel
    ecf::Duration increment_{0, 1, 0};

private:
    void update_cache() const;
    mutable int day_of_week_{-1};  // Cache
    mutable int day_of_year_{-1};  // Cache
    mutable int day_of_month_{-1}; // Cache
    mutable int month_{-1};        // Cache
    mutable int year_{-1};         // Cache

    Clock_t ctype_{Calendar::REAL}; // *NOT* persisted: can be derived from suite clock attribute
    bool dayChanged_{false};

private:
    // Note: The *only* reason to serialise the calendar is so that we can support
    // why() command on the client side. By default, calendar is initialised in the *server*
    // at begin time, from the clock attribute
    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/);
};

} // namespace ecf
