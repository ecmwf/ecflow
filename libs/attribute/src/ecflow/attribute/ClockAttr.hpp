// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>

#include "ecflow/core/chrono/Chrono.hpp"

namespace cereal {
class access;
}

namespace ecf {
class Calendar;
} // namespace ecf

/// The clock attribute is defined on the suite ONLY
/// Use default copy constructor and assignment operator, destructor
/// The clock attribute is used to initialise the calendar object
/// **********************************************************************
/// In the OLD sms the date is actually used as a gain factor(well at least
/// according to the user/reference manual), in the ec-flow
/// a date, is a date. i.e. it allows us to start a suite in the past.
///
/// The Constructor will update the State change number, since it can be added
/// by the AlterCmd. in the Client Context, state change number is not incremented
/// ************************************************************************
///
class ClockAttr {
public:
    /// The following constructor is used for test only. It allows us to
    /// create a clock attribute initialised with given date and time
    explicit ClockAttr(const ecf::Instant&, bool hybrid = false, bool positiveGain = true);
    ClockAttr(int day, int month, int year, bool hybrid = false);
    explicit ClockAttr(bool hybrid = false);

    bool operator==(const ClockAttr& rhs) const;

    void date(int day, int month, int year);
    void set_gain(int hour, int min, bool positiveGain = true);
    void set_gain_in_seconds(long theGain, bool positiveGain = true);

    void hybrid(bool f);
    void set_end_clock() { end_clock_ = true; }

    // clear local attributes so that, when the suite is requeued, the computer clock is synced
    void sync();

    void init_calendar(ecf::Calendar&) const;
    void begin_calendar(ecf::Calendar&) const;

    // The state_change_no is never reset. Must be incremented if it can affect equality
    unsigned int state_change_no() const { return state_change_no_; }

    // access
    int day() const { return day_; }
    int month() const { return month_; }
    int year() const { return year_; }
    long gain() const { return gain_; }
    bool positive_gain() const { return positiveGain_; }
    bool hybrid() const { return hybrid_; }
    std::string toString() const;

    ///
    /// @brief Returns the time at which the clock starts.
    ///
    /// @return The midnight that starts the date of the clock, or the current time in UTC when the clock has no date;
    /// the gain is added to either.
    ///
    ecf::Instant instant() const;

public:
    void write(std::string& os) const;

private:
    long gain_{0}; // in seconds
    int day_{0};
    int month_{0};
    int year_{0};

    unsigned int state_change_no_{0}; // *not* persisted, only used on server side
    bool hybrid_{false};
    bool positiveGain_{false};
    bool end_clock_{false}; // *NOT* persisted, used for end clock, simulator only

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};
