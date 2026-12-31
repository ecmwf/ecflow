// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief Simple class that asserts when a time constraint is not met
///

#include "ecflow/core/Calendar.hpp"
#include "ecflow/core/chrono/Chrono.hpp"

namespace ecf {

// Local timer class used to ensure a job submission takes less than 60 seconds
class AssertTimer {
public:
    explicit AssertTimer(int t, bool doAssert = true)
        : timeConstraint_(t),
          doAssert_(doAssert),
          start_time_(Calendar::second_clock_time()) {}
    ~AssertTimer();

    int timeConstraint() const { return timeConstraint_; }

    int duration() const {
        auto duration = Calendar::second_clock_time() - start_time_;
        return duration.total_seconds();
    }

private:
    int timeConstraint_;
    bool doAssert_;
    ecf::Instant start_time_;
};

} // namespace ecf
