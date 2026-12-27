// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/TimeSlot.hpp"

#include <cassert>
#include <ostream>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/chrono/Chrono.hpp"

namespace ecf {

///////////////////////////////////////////////////////////////////////////////////////////

bool TimeSlot::operator<(const TimeSlot& rhs) const {
    if (h_ < rhs.hour()) {
        return true;
    }
    if (h_ == rhs.hour()) {
        return m_ < rhs.minute();
    }
    return false;
}

bool TimeSlot::operator>(const TimeSlot& rhs) const {
    if (h_ > rhs.hour()) {
        return true;
    }
    if (h_ == rhs.hour()) {
        return m_ > rhs.minute();
    }
    return false;
}

bool TimeSlot::operator<=(const TimeSlot& rhs) const {
    if (operator<(rhs)) {
        return true;
    }
    return operator==(rhs);
}

bool TimeSlot::operator>=(const TimeSlot& rhs) const {
    if (operator>(rhs)) {
        return true;
    }
    return operator==(rhs);
}

std::string TimeSlot::toString() const {
    std::string ret;
    write(ret);
    return ret;
}

void TimeSlot::write(std::string& ret) const {
    if (isNULL()) {
        ret += "00:00";
        return;
    }

    if (h_ < 10) {
        ret += "0";
    }
    ret += ecf::convert_to<std::string>(h_);

    ret += ecf::string_constants::colon;
    if (m_ < 10) {
        ret += "0";
    }
    ret += ecf::convert_to<std::string>(m_);
}

ecf::Duration TimeSlot::duration() const {
    assert(!isNULL());
    return ecf::Duration::of_hours(h_) + ecf::Duration::of_minutes(m_);
}

std::ostream& operator<<(std::ostream& os, const TimeSlot* d) {
    if (d) {
        std::string s;
        d->print(s);
        os << s;
        return os;
    }
    return os << "TimeSlot == NULL";
}
std::ostream& operator<<(std::ostream& os, const TimeSlot& d) {
    std::string s;
    d.print(s);
    os << s;
    return os;
}

template <class Archive>
void TimeSlot::serialize(Archive& ar) {
    ar(CEREAL_NVP(h_), CEREAL_NVP(m_));
}
CEREAL_TEMPLATE_SPECIALIZE(TimeSlot);

} // namespace ecf
