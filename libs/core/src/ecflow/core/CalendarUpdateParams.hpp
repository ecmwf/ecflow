// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief Collate list of arguments used to update calendar
///

#include "ecflow/core/chrono/Chrono.hpp"

namespace ecf {

class CalendarUpdateParams {
public:
    // For use in the server
    CalendarUpdateParams(const ecf::Instant& time_now, const ecf::Duration& serverPollPeriod, bool serverRunning)
        : timeNow_(time_now),
          serverPollPeriod_(serverPollPeriod),
          serverRunning_(serverRunning),
          forTest_(false) {}

    // For use in the simulator/ unit tests
    explicit CalendarUpdateParams(const ecf::Duration& serverPollPeriod)
        : timeNow_(),
          serverPollPeriod_(serverPollPeriod),
          serverRunning_(true),
          forTest_(true) {}

    // For use in test
    CalendarUpdateParams(const ecf::Instant& time_now,
                         const ecf::Duration& serverPollPeriod,
                         bool serverRunning,
                         bool forTest)
        : timeNow_(time_now),
          serverPollPeriod_(serverPollPeriod),
          serverRunning_(serverRunning),
          forTest_(forTest) {}

    // Disable copy (and move) semantics
    CalendarUpdateParams(const CalendarUpdateParams&)            = delete;
    CalendarUpdateParams& operator=(const CalendarUpdateParams&) = delete;
    CalendarUpdateParams(CalendarUpdateParams&&)                 = delete;
    CalendarUpdateParams& operator=(CalendarUpdateParams&&)      = delete;

    const ecf::Instant& timeNow() const { return timeNow_; }
    const ecf::Duration& serverPollPeriod() const { return serverPollPeriod_; }
    bool serverRunning() const { return serverRunning_; }
    bool forTest() const { return forTest_; }

private:
    ecf::Instant timeNow_;           // Current time and date, not used in simulator
    ecf::Duration serverPollPeriod_; // equivalent to calendar increment
    bool serverRunning_;             // Is the server running or stopped
    bool forTest_;                   // Used with Simulator
};

} // namespace ecf
