// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>

#include "ecflow/core/TimeSlot.hpp"
#include "ecflow/core/chrono/Chrono.hpp"

namespace ecf {
class Calendar;
} // namespace ecf

namespace ecf {

// Use compiler ,  destructor, assignment, copy constructor
class AutoCancelAttr {
public:
    AutoCancelAttr() = default;
    AutoCancelAttr(int hour, int minute, bool relative)
        : time_(hour, minute),
          relative_(relative) {}
    AutoCancelAttr(const TimeSlot& ts, bool relative)
        : time_(ts),
          relative_(relative) {}
    explicit AutoCancelAttr(int days)
        : time_(TimeSlot(days * 24, 0)),
          days_(true) {}

    bool operator==(const AutoCancelAttr& rhs) const;
    bool operator<(const AutoCancelAttr& rhs) const { return time_ < rhs.time(); }
    bool isFree(const ecf::Calendar&, const ecf::Duration& suiteDurationAtComplete) const;

    std::string toString() const;

    const TimeSlot& time() const { return time_; }
    bool relative() const { return relative_; }
    bool days() const { return days_; }

public:
    void write(std::string& ret) const;

private:
    TimeSlot time_;
    bool relative_{true};
    bool days_{false};

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/);
};

} // namespace ecf
