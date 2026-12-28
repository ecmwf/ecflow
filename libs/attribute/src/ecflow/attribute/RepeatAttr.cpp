// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/attribute/RepeatAttr.hpp"

#include <cctype>
#include <chrono>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <type_traits>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/chrono/CalendarDate.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"

namespace {

template <uint32_t N, typename T>
std::string as_n_digits(T value) {
    static_assert(N > 0, "N must be greater than zero");
    static_assert(std::is_integral<T>::value, "T must be an integral type");

    std::ostringstream ss;
    ss << std::setfill('0') << std::setw(N) << value;
    return ss.str();
}

template <typename T>
std::string as_2_digits(T value) {
    return as_n_digits<2>(value);
}

template <typename T>
std::string as_4_digits(T value) {
    return as_n_digits<4>(value);
}

///
/// @brief The values covered by a Repeat with a step, from its start towards its end.
///
/// A positive step runs upwards from the start to the end; any other step runs downwards.
///
/// @tparam T the type of the values (an integral type, or ecf::Instant)
///
template <typename T>
class StepRange {
public:
    ///
    /// @param[in] start the first value
    /// @param[in] end the last value
    /// @param[in] ascending true when the step is positive
    ///
    StepRange(const T& start, const T& end, bool ascending)
        : start_(start),
          end_(end),
          ascending_(ascending) {}

    ///
    /// @return true when the end lies in the direction of the step from the start, or equals the start
    ///
    [[nodiscard]] bool is_ordered() const { return ascending_ ? end_ >= start_ : start_ >= end_; }

    ///
    /// @return true when the value lies between the start and the end, both included
    ///
    [[nodiscard]] bool contains(const T& value) const {
        return ascending_ ? !(value < start_ || value > end_) : !(value > start_ || value < end_);
    }

    ///
    /// @return the value, or the nearest of the start and the end when the value lies outside the range
    ///
    [[nodiscard]] T clamp(const T& value) const {
        if (ascending_) {
            if (value < start_) {
                return start_;
            }
            if (value > end_) {
                return end_;
            }
            return value;
        }
        if (value > start_) {
            return start_;
        }
        if (value < end_) {
            return end_;
        }
        return value;
    }

private:
    T start_;
    T end_;
    bool ascending_;
};

///
/// @brief Checks that a value lies on the step grid anchored at the start of a Repeat.
///
/// @param[in] offset the distance from the start to the value, in units of the step
/// @param[in] step the step of the Repeat (not zero)
/// @return true when the offset is a whole number of steps
///
template <typename T>
bool is_on_step_grid(T offset, T step) {
    return offset % step == 0;
}

StepRange<long> step_range(long start, long end, long delta) {
    return StepRange<long>(start, end, delta > 0);
}

StepRange<ecf::Instant> step_range(const ecf::Instant& start, const ecf::Instant& end, const ecf::Duration& delta) {
    return StepRange<ecf::Instant>(start, end, delta > ecf::Duration());
}

///
/// @brief The options given in the value of `--alter change repeat`, such as "--begin 20260101 --end 20261231".
///
struct RepeatOptions
{
    std::optional<std::string> begin;
    std::optional<std::string> end;
    std::optional<std::string> step;
    std::optional<std::string> current;
};

///
/// @brief Tells a value made of options from a plain value.
///
/// @param[in] value the value given to `--alter change repeat`
/// @return true when the value starts with "--"
///
bool is_option_string(const std::string& value) {
    auto first = value.find_first_not_of(" \t\n\r\f\v");
    return first != std::string::npos && value.compare(first, 2, "--") == 0;
}

///
/// @brief Describes a Repeat in error messages: its definition, without indentation nor line break.
///
std::string definition_of(const RepeatBase& repeat) {
    std::string text = repeat.toString(); // never blank, starting with "repeat"
    auto first       = text.find_first_not_of(" ");
    auto last        = text.find_last_not_of(" \n");
    return text.substr(first, last - first + 1);
}

///
/// @brief Tells whether a token names one of the options.
///
bool is_option_name(const std::string& token) {
    return token == "--begin" || token == "--end" || token == "--step" || token == "--current";
}

///
/// @brief Parses the options of a value, each followed by its argument.
///
/// @param[in] value the value given to `--alter change repeat`
/// @param[in] context the prefix of the error messages
/// @return the options found
/// @throws std::runtime_error for an unknown option, an option given twice, or an option without argument
///
RepeatOptions parse_options(const std::string& value, const std::string& context) {
    RepeatOptions options;
    std::istringstream is(value);
    std::string option;
    while (is >> option) {
        std::optional<std::string>* slot = nullptr;
        if (option == "--begin") {
            slot = &options.begin;
        }
        else if (option == "--end") {
            slot = &options.end;
        }
        else if (option == "--step") {
            slot = &options.step;
        }
        else if (option == "--current") {
            slot = &options.current;
        }
        else {
            throw std::runtime_error(MESSAGE(context << ": unknown option '" << option << "' in '" << value
                                                     << "', expected --begin, --end, --step or --current"));
        }
        if (*slot) {
            throw std::runtime_error(
                MESSAGE(context << ": the option " << option << " is given more than once in '" << value << "'"));
        }
        std::string argument;
        if (!(is >> argument) || is_option_name(argument)) {
            throw std::runtime_error(
                MESSAGE(context << ": the option " << option << " expects a value in '" << value << "'"));
        }
        *slot = argument;
    }
    return options;
}

///
/// @brief Refuses an option that does not apply to the kind of Repeat.
///
void refuse_option(const std::optional<std::string>& option,
                   const char* name,
                   const std::string& context,
                   const char* kind) {
    if (option) {
        throw std::runtime_error(MESSAGE(context << ": the option " << name << " does not apply to repeat " << kind));
    }
}

///
/// @brief Extracts the value of a list-based Repeat given as "--current <value>", the only option of these kinds.
///
/// @param[in] value the value given to `--alter change repeat`
/// @param[in] context the prefix of the error messages
/// @return the value following --current, or nothing when the value does not start with --current
/// @throws std::runtime_error when --current has no value
///
std::optional<std::string> list_current_option(const std::string& value) {
    const std::string option = "--current";
    const char* space        = " \t\n\r\f\v";
    if (value.compare(0, option.size(), option) != 0) {
        return std::nullopt;
    }
    if (value.size() > option.size() && !std::isspace(static_cast<unsigned char>(value[option.size()]))) {
        return std::nullopt; // e.g. "--currently", a plain value
    }
    auto first = value.find_first_not_of(space, option.size());
    if (first == std::string::npos) {
        return std::nullopt; // a bare "--current" is a plain value, which may match a member of that name
    }
    auto last = value.find_last_not_of(space);
    return value.substr(first, last - first + 1);
}

///
/// @brief Refuses, with a clear error, a value of a list-based Repeat that names an option of the Repeats with a range.
///
/// Called once the value has matched no member of the list.
///
void refuse_range_option_on_list(const std::string& value, const std::string& context, const char* kind) {
    auto names = [&value](const std::string& name) {
        return value.compare(0, name.size(), name) == 0 &&
               (value.size() == name.size() || std::isspace(static_cast<unsigned char>(value[name.size()])));
    };
    if (names("--current")) {
        throw std::runtime_error(MESSAGE(context << ": the option --current expects a value in '" << value << "'"));
    }
    for (const char* option : {"--begin", "--end", "--step"}) {
        if (names(option)) {
            throw std::runtime_error(MESSAGE(context << ": the option " << option << " does not apply to repeat "
                                                     << kind << ", which only accepts --current"));
        }
    }
}

///
/// @brief Converts the argument of an option into an int.
///
/// @throws std::runtime_error when the argument is not an integer, or does not fit an int
///
int option_as_int(const std::string& argument, const char* option, const std::string& context) {
    long long value = 0;
    try {
        value = ecf::convert_to<long long>(argument);
    }
    catch (const ecf::bad_conversion&) {
        auto digits = argument.find_first_not_of("+-") == 1 ? argument.substr(1) : argument; // never empty
        if (digits.find_first_not_of("0123456789") == std::string::npos) {
            throw std::runtime_error(MESSAGE(context << ": the value of " << option << " (" << argument
                                                     << ") is out of the range of integers"));
        }
        throw std::runtime_error(
            MESSAGE(context << ": the value of " << option << " (" << argument << ") is not an integer"));
    }
    if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
        throw std::runtime_error(
            MESSAGE(context << ": the value of " << option << " (" << argument << ") is out of the range of integers"));
    }
    return static_cast<int>(value);
}

///
/// @brief Converts the argument of an option into a date, given as yyyymmdd.
///
/// @throws std::runtime_error when the argument is not a valid date
///
int option_as_date(const std::string& argument, const char* option, const std::string& context) {
    if (argument.size() != 8) {
        throw std::runtime_error(MESSAGE(context << ": the value of " << option << " (" << argument
                                                 << ") is not a valid date, expected yyyymmdd"));
    }
    int value = option_as_int(argument, option, context);
    try {
        (void)ecf::Date::from_iso_string(argument);
    }
    catch (const std::exception&) {
        throw std::runtime_error(MESSAGE(context << ": the value of " << option << " (" << argument
                                                 << ") is not a valid date, expected yyyymmdd"));
    }
    return value;
}

///
/// @brief Converts the argument of an option into an instant, given as yyyymmddTHHMMSS.
///
/// @throws std::runtime_error when the argument is not a valid instant
///
ecf::Instant option_as_instant(const std::string& argument, const char* option, const std::string& context) {
    try {
        return ecf::repeat::parse_instant(argument);
    }
    catch (const std::exception&) {
        throw std::runtime_error(MESSAGE(context << ": the value of " << option << " (" << argument
                                                 << ") is not a valid date and time, expected yyyymmddTHHMMSS"));
    }
}

///
/// @brief Converts the argument of an option into a duration, given as H[:MM[:SS]].
///
/// @throws std::runtime_error when the argument is not a valid duration
///
ecf::Duration option_as_duration(const std::string& argument, const char* option, const std::string& context) {
    try {
        return ecf::repeat::parse_duration(argument);
    }
    catch (const std::exception&) {
        throw std::runtime_error(MESSAGE(context << ": the value of " << option << " (" << argument
                                                 << ") is not a valid duration, expected H[:MM[:SS]]"));
    }
}

///
/// @brief The form in which a date and time of a Repeat is saved as JSON.
///
/// The names and the levels of the JSON come from the types and from their versions, and the count is in nanoseconds,
/// whatever the unit in memory. This form is read by every version of ecFlow: it cannot change.
///
class SavedInstant {
public:
    ///
    /// @brief Creates the instant 1970-01-01T00:00:00, to be replaced by the one loaded.
    ///
    SavedInstant() = default;

    ///
    /// @brief Creates the saved form of an instant.
    ///
    /// @param[in] value The instant to save.
    ///
    explicit SavedInstant(ecf::Instant value)
        : value_(value.as_chrono()) {}

    ///
    /// @brief Returns the instant.
    ///
    /// @return The instant given or loaded.
    ///
    ecf::Instant get() const { return ecf::Instant(value_); }

    ///
    /// @brief Saves or loads the value.
    ///
    /// @tparam Archive The type of the archive.
    /// @param[in,out] ar The archive.
    ///
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/) {
        ar(value_);
    }

private:
    ecf::Instant::time_point_t value_; ///< The time since 1970, in the unit held in memory.
};

///
/// @brief The form in which the step of a Repeat is saved as JSON, in the same way as SavedInstant.
///
class SavedStep {
public:
    ///
    /// @brief Creates the saved form of a step.
    ///
    /// @param[in] value The step to save, cut to whole seconds.
    ///
    explicit SavedStep(ecf::Duration value)
        : value_(std::chrono::duration_cast<std::chrono::seconds>(value.as_chrono())) {}

    ///
    /// @brief Returns the step.
    ///
    /// @return The step given or loaded, in whole seconds.
    ///
    ecf::Duration get() const { return ecf::Duration(value_); }

    ///
    /// @brief Saves or loads the value.
    ///
    /// @tparam Archive The type of the archive.
    /// @param[in,out] ar The archive.
    ///
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/) {
        ar(value_);
    }

private:
    std::chrono::seconds value_; ///< The step; a fraction of a second is dropped when loading.
};

} // namespace

using namespace ecf;

const Repeat& Repeat::EMPTY() {
    static const Repeat REPEAT = Repeat();
    return REPEAT;
}

//=========================================================================

Repeat::Repeat() = default;

Repeat::Repeat(const RepeatDate& r)
    : type_(std::make_unique<RepeatDate>(r)) {
}

Repeat::Repeat(const RepeatDateTime& r)
    : type_(std::make_unique<RepeatDateTime>(r)) {
}

Repeat::Repeat(const RepeatDateList& r)
    : type_(std::make_unique<RepeatDateList>(r)) {
}

Repeat::Repeat(const RepeatDateTimeList& r)
    : type_(std::make_unique<RepeatDateTimeList>(r)) {
}

Repeat::Repeat(const RepeatInteger& r)
    : type_(std::make_unique<RepeatInteger>(r)) {
}

Repeat::Repeat(const RepeatEnumerated& r)
    : type_(std::make_unique<RepeatEnumerated>(r)) {
}

Repeat::Repeat(const RepeatString& r)
    : type_(std::make_unique<RepeatString>(r)) {
}

Repeat::Repeat(const RepeatDay& r)
    : type_(std::make_unique<RepeatDay>(r)) {
}

Repeat::~Repeat() = default;

Repeat::Repeat(const Repeat& rhs) {
    if (rhs.type_) {
        type_.reset(rhs.type_->clone());
    }
}

Repeat::Repeat(Repeat&& rhs)
    : type_(std::move(rhs.type_)) {
}

Repeat& Repeat::operator=(Repeat rhs) {
    using std::swap;
    swap(this->type_, rhs.type_);

    return *this;
}

bool Repeat::operator==(const Repeat& rhs) const {
    if (!type_ && rhs.type_) {
        return false;
    }
    if (type_ && !rhs.type_) {
        return false;
    }
    if (!type_ && !rhs.type_) {
        return true;
    }
    return type_->compare(rhs.type_.get());
}

const std::string& Repeat::name() const {
    return (type_.get()) ? type_->name() : ecf::string_constants::empty;
}

// =========================================================================
RepeatBase::~RepeatBase() = default;

void RepeatBase::incr_state_change_no() {
    state_change_no_ = Ecf::incr_state_change_no();

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "RepeatBase::incr_state_change_no()\n";
#endif
}

void RepeatBase::update_repeat_genvar() const {
    // **** reset name since generated variables are not persisted
    var_.set_name(name_);

    // valueAsString() use the last_valid_value() which should always be in range.
    // Note repeat::value() can be on e past the last valid value, at expiration of Repeat loop
    //      However Repeat::last_valid_value() will just return the last valid value.
    var_.set_value(valueAsString());
}

std::string RepeatBase::toString() const {
    return ecf::as_string(*this, PrintStyle::DEFS);
}

// =============================================================

RepeatDate::RepeatDate(const std::string& variable, int start, int end, int delta /* always in days*/
                       )
    : RepeatBase(variable),
      start_(start),
      end_(end),
      delta_(delta),
      value_(start) {
    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatDate::RepeatDate: Invalid name: " + variable);
    }

    if (delta == 0) {
        throw std::runtime_error(MESSAGE("Invalid Repeat date: the delta cannot be zero"
                                         << "repeat " << variable << " " << start << " " << end << " " << delta));
    }

    std::string theStart = ecf::convert_to<std::string>(start);
    if (theStart.size() != 8) {
        throw std::runtime_error(
            MESSAGE("Invalid Repeat date: The start is not a valid date. Please use yyyymmdd format."
                    << "repeat " << variable << " " << start << " " << end << " " << delta));
    }
    std::string theEnd = ecf::convert_to<std::string>(end);
    if (theEnd.size() != 8) {
        throw std::runtime_error(MESSAGE("Invalid Repeat date: The end is not a valid date. Please use yyyymmdd format."
                                         << "repeat " << variable << " " << start << " " << end << " " << delta));
    }

    if (!step_range(start, end, delta).is_ordered()) {
        if (delta_ > 0) {
            throw std::runtime_error(
                MESSAGE("Invalid Repeat date: The end must be greater than the start date, when delta is positive "
                        << "repeat " << variable << " " << start << " " << end << " " << delta));
        }
        throw std::runtime_error(
            MESSAGE("Invalid Repeat date: The start must be greater than the end date, when delta is negative "
                    << "repeat " << variable << " " << start << " " << end << " " << delta));
    }

    // Use date lib to check YMD
    try {
        (void)ecf::Date::from_iso_string(theStart);
        (void)ecf::Date::from_iso_string(theEnd);
    }
    catch (std::exception& e) {
        throw std::runtime_error(MESSAGE("Invalid Repeat date: The start/end is not a valid date."
                                         << "repeat " << variable << " " << start << " " << end << " " << delta));
    }
}

void RepeatDate::gen_variables(std::vector<Variable>& vec) const {
    vec.push_back(yyyy_);
    vec.push_back(mm_);
    vec.push_back(dom_);
    vec.push_back(dow_);
    vec.push_back(julian_);
    RepeatBase::gen_variables(vec);
}

const Variable& RepeatDate::find_gen_variable(const std::string& name) const {
    if (name == name_) {
        return var_;
    }
    if (name == julian_.name()) {
        return julian_;
    }
    if (name == dow_.name()) {
        return dow_;
    }
    if (name == dom_.name()) {
        return dom_;
    }
    if (name == mm_.name()) {
        return mm_;
    }
    if (name == yyyy_.name()) {
        return yyyy_;
    }
    return Variable::EMPTY();
}

void RepeatDate::update_repeat_genvar() const {
    RepeatBase::update_repeat_genvar();

    yyyy_.set_name(name_ + "_YYYY");
    yyyy_.set_value("<invalid>");
    mm_.set_name(name_ + "_MM");
    mm_.set_value("<invalid>");
    dom_.set_name(name_ + "_DD");
    dom_.set_value("<invalid>");
    dow_.set_name(name_ + "_DOW");
    dow_.set_value("<invalid>");
    julian_.set_name(name_ + "_JULIAN");
    julian_.set_value("<invalid>");

    yyyy_.set_name(name_ + "_YYYY");
    mm_.set_name(name_ + "_MM");
    dom_.set_name(name_ + "_DD");
    dow_.set_name(name_ + "_DOW");
    julian_.set_name(name_ + "_JULIAN");

    update_repeat_genvar_value();
}

void RepeatDate::update_repeat_genvar_value() const {
    std::string date_as_string = valueAsString();
    if (valid()) {
        try {
            auto the_date = ecf::Date::from_iso_string(date_as_string);
            auto year     = static_cast<int>(the_date.year());
            yyyy_.set_value(as_4_digits(year));

            auto month = the_date.month();
            mm_.set_value(as_2_digits(month));

            auto day_of_month = the_date.day();
            dom_.set_value(as_2_digits(day_of_month));

            auto day_of_week = the_date.day_of_week();
            dow_.set_value(std::to_string(day_of_week));

            auto last_value = last_valid_value();
            julian_.set_value(std::to_string(ecf::CalendarDate(last_value).as_julian_day().value()));
        }
        catch (std::exception& e) {
            log(Log::ERR,
                MESSAGE("RepeatDate::update_repeat_genvar_value : " << toString() << "\n The current date("
                                                                    << date_as_string
                                                                    << ") is not valid, due to: " << e.what()));
            return;
        }
    }
}

bool RepeatDate::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatDate*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

void RepeatDate::setToLastValue() {
    set_value(end_);
}

long RepeatDate::current_index() const {
    // Use Julian-day arithmetic so the index is correct even when the
    // date sequence crosses a month or year boundary.
    auto start_julian = ecf::CalendarDate(start_).as_julian_day().value();
    auto value_julian = ecf::CalendarDate(value_).as_julian_day().value();
    return (value_julian - start_julian) / delta_;
}

long RepeatDate::last_valid_value() const {
    return valid_value(value_);
}

long RepeatDate::valid_value(long value) const {
    return step_range(start_, end_, delta_).clamp(value);
}

long RepeatDate::last_valid_value_minus(int val) const {
    auto result = ecf::CalendarDate(last_valid_value()) - val;
    return result.value();
}

long RepeatDate::last_valid_value_plus(int val) const {
    auto result = ecf::CalendarDate(last_valid_value()) + val;
    return result.value();
}

void RepeatDate::reset() {
    set_value(start_);
}

std::string RepeatDate::dump() const {
    return MESSAGE(toString() << " value(" << value_ << ")");
}

bool RepeatDate::operator==(const RepeatDate& rhs) const {
    if (name_ != rhs.name_) {
        return false;
    }
    if (start_ != rhs.start_) {
        return false;
    }
    if (end_ != rhs.end_) {
        return false;
    }
    if (delta_ != rhs.delta_) {
        return false;
    }
    if (value_ != rhs.value_) {
        return false;
    }
    return true;
}

std::string RepeatDate::valueAsString() const {
    /// will throw an ecf::bad_conversion if value is not convertible to a string
    try {
        return ecf::convert_to<std::string>(last_valid_value());
    }
    catch (const ecf::bad_conversion&) {
        LOG_ASSERT(false, "RepeatDate::valueAsString(): could not convert value " << value_ << " to a string");
    }
    return std::string{};
}

std::string RepeatDate::value_as_string(int index) const {
    /// will throw an ecf::bad_conversion if value is not convertible to a string
    try {
        return ecf::convert_to<std::string>(index);
    }
    catch (const ecf::bad_conversion&) {
    }
    return std::string{};
}

std::string RepeatDate::next_value_as_string() const {
    auto result = ecf::CalendarDate(last_valid_value()) + delta_;
    long val    = result.value();

    try {
        return ecf::convert_to<std::string>(valid_value(val));
    }
    catch (const ecf::bad_conversion&) {
    }
    return std::string{};
}

std::string RepeatDate::prev_value_as_string() const {
    auto result = ecf::CalendarDate(last_valid_value()) - delta_;
    long val    = result.value();

    try {
        return ecf::convert_to<std::string>(valid_value(val));
    }
    catch (const ecf::bad_conversion&) {
    }
    return std::string{};
}

void RepeatDate::increment() {
    auto result = ecf::CalendarDate(last_valid_value()) + delta_;
    set_value(result.value());
}

void RepeatDate::change(const std::string& value) {
    if (is_option_string(value)) {
        const std::string context = MESSAGE("RepeatDate::change: " << definition_of(*this));
        auto options              = parse_options(value, context);
        if (!options.begin && !options.end && !options.step) {
            changeValue(option_as_date(*options.current, "--current", context)); // as a plain value
            return;
        }

        int start = options.begin ? option_as_date(*options.begin, "--begin", context) : start_;
        int end   = options.end ? option_as_date(*options.end, "--end", context) : end_;
        int delta = options.step ? option_as_int(*options.step, "--step", context) : delta_;

        // The resulting Repeat must be valid as a whole; the constructor checks it
        RepeatDate candidate(name_, start, end, delta);
        if (options.current) {
            candidate.changeValue(option_as_date(*options.current, "--current", context));
        }
        else {
            // the options change the begin, the end or the step
            auto julian_start = ecf::CalendarDate(start).as_julian_day().value();
            auto julian_value = ecf::CalendarDate(value_).as_julian_day().value();
            bool continues    = step_range(start, end, delta).contains(value_) &&
                             is_on_step_grid<long>(julian_value - julian_start, delta);
            if (!valid() && !continues) {
                // A finished Repeat stays finished: its value moves one step past the new last value
                auto julian_end = ecf::CalendarDate(end).as_julian_day().value();
                auto last       = (julian_end - julian_start) / delta * delta;
                candidate.set_value((ecf::CalendarDate(start) + static_cast<int>(last + delta)).value());
            }
            else {
                // Keep the value within the range, and on the step grid, moving it towards the start
                auto clamped        = step_range(start, end, delta).clamp(value_);
                auto julian_clamped = ecf::CalendarDate(clamped).as_julian_day().value();
                auto steps          = (julian_clamped - julian_start) / delta;
                candidate.set_value((ecf::CalendarDate(start) + static_cast<int>(steps * delta)).value());
            }
        }

        start_ = candidate.start_;
        end_   = candidate.end_;
        delta_ = candidate.delta_;
        set_value(candidate.value_);
        return;
    }

    if (value.size() != 8) {
        throw std::runtime_error(MESSAGE(
            "RepeatDate::change: " << toString()
                                   << " The new date is not valid, expected 8 characters in yyyymmdd format but found "
                                   << value));
    }

    long new_date = 0;
    try {
        new_date = ecf::convert_to<long>(value);
    }
    catch (const ecf::bad_conversion&) {
        throw std::runtime_error(MESSAGE("RepeatDate::change: " << toString() << " The new date(" << value
                                                                << ") is not convertible to an long"));
    }

    // Use date lib to check YMD
    try {
        (void)ecf::Date::from_iso_string(value);
    }
    catch (std::exception& e) {
        throw std::runtime_error(
            MESSAGE("RepeatDate::change: " << toString() << " The new date(" << value << ") is not valid"));
    }

    changeValue(new_date);
}

void RepeatDate::changeValue(long value) {
    if (!step_range(start_, end_, delta_).contains(value)) {
        throw std::runtime_error(
            MESSAGE("RepeatDate::changeValue: " << toString() << "\nThe new date should be in the range[" << start_
                                                << " : " << end_ << "] but found " << value));
    }

    // Check new value is in step. ECFLOW-325 repeat date 7
    long julian_new_date = ecf::CalendarDate(value).as_julian_day().value();
    long julian_start    = ecf::CalendarDate(start_).as_julian_day().value();
    long diff            = julian_new_date - julian_start;
    if (!is_on_step_grid<long>(diff, delta_)) {
        throw std::runtime_error(MESSAGE("RepeatDate::changeValue: " << toString() << "\nThe new date " << value
                                                                     << " is not in line with the delta/step"));
    }

    set_value(value);
}

void RepeatDate::set_value(long value) {
    // Note: the node is incremented one past, the last value
    // In Node we increment() then check for validity
    // hence the value may be outside the valid range.
    // This can occur when an incremental sync happens,
    // hence, allow memento to copy the value as is.
    value_ = value;
    update_repeat_genvar_value();
    incr_state_change_no();
}

// =============================================================

RepeatDateTime::RepeatDateTime(const std::string& variable,
                               const std::string& start,
                               const std::string& end,
                               const std::string& delta)
    : RepeatDateTime(variable,
                     ecf::repeat::parse_instant(start),
                     ecf::repeat::parse_instant(end),
                     ecf::repeat::parse_duration(delta)) {
}

RepeatDateTime::RepeatDateTime(const std::string& variable, Instant start, Instant end, Duration delta)
    : RepeatBase(variable),
      start_(ecf::repeat::whole_seconds(start)),
      end_(ecf::repeat::whole_seconds(end)),
      delta_(ecf::repeat::whole_seconds(delta)),
      value_(start_) {
    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatDateTime::RepeatDateTime: Invalid name: " + variable);
    }

    const std::string definition = MESSAGE("repeat " << variable << " " << ecf::repeat::format(start) << " "
                                                     << ecf::repeat::format(end) << " " << ecf::repeat::format(delta));

    if (delta_ == Duration()) {
        throw std::runtime_error(MESSAGE("Invalid Repeat datetime: the delta cannot be zero" << definition));
    }

    auto theStart = ecf::repeat::format(start);
    if (theStart.size() != 15) {
        throw std::runtime_error(
            MESSAGE("Invalid Repeat datetime: The start is not a valid date+time. Please use yyyymmddTMMHHSS format."
                    << definition));
    }
    auto theEnd = ecf::repeat::format(end);
    if (theEnd.size() != 15) {
        throw std::runtime_error(
            MESSAGE("Invalid Repeat datetime: The end is not a valid date+time. Please use yyyymmddTHHMMSS format."
                    << definition));
    }

    if (!step_range(start, end, delta).is_ordered()) {
        if (delta_ > Duration()) {
            throw std::runtime_error(MESSAGE(
                "Invalid Repeat datetime: The end must be greater than the start date+time, when delta is positive "
                << definition));
        }
        throw std::runtime_error(
            MESSAGE("Invalid Repeat datetime: The start must be greater than the end date+time, when delta is negative "
                    << definition));
    }

    const std::string context = MESSAGE("Invalid Repeat datetime: " << definition << ": ");
    ecf::repeat::require_savable(ecf::repeat::to_seconds(start), context + "the start");
    ecf::repeat::require_savable(ecf::repeat::to_seconds(end), context + "the end");
    const long step    = delta.total_seconds();
    const long largest = ecf::repeat::largest_saved_seconds.count();
    if (step < -largest || step > largest) {
        throw std::runtime_error(context + "the step is longer than 2562047:47:16, and cannot be saved");
    }
    // A completed Repeat has a value past the end, by one step at most. Forcing it complete again moves the value one
    // step further, which is not checked: it matters only within a few steps of the limits.
    ecf::repeat::require_savable(ecf::repeat::to_seconds(end) + step, context + "the value one step after the end");
}

void RepeatDateTime::gen_variables(std::vector<Variable>& vec) const {
    for (const auto& entry : generated_) {
        vec.push_back(entry);
    }
    RepeatBase::gen_variables(vec);
}

const Variable& RepeatDateTime::find_gen_variable(const std::string& name) const {
    if (name == name_) {
        return var_;
    }
    for (const auto& entry : generated_) {
        if (entry.name() == name) {
            return entry;
        }
    }
    return Variable::EMPTY();
}

void RepeatDateTime::update_repeat_genvar() const {
    RepeatBase::update_repeat_genvar();

    // Reset variables values
    generated_.set_value("<invalid>");

    update_repeat_genvar_value();
}

void RepeatDateTime::update_repeat_genvar_value() const {
    std::string date_as_string = valueAsString();
    if (valid()) {
        try {
            auto dt = ecf::Instant::from_iso_string(date_as_string);
            // Using ecf::Instant, since C++17 still does not include calendar types.

            auto d = dt.date();

            // Date

            generated_[name_ + "_DATE"].set_value(ecf::to_iso_string(d));

            // Date Components

            auto year = static_cast<int>(d.year());
            generated_[name_ + "_YYYY"].set_value(as_4_digits(year));

            auto month = d.month();
            generated_[name_ + "_MM"].set_value(as_2_digits(month));

            auto day = d.day();
            generated_[name_ + "_DD"].set_value(as_2_digits(day));

            auto julian = d.julian_day();
            generated_[name_ + "_JULIAN"].set_value(std::to_string(julian));

            auto t = dt.time_of_day();

            // Time

            generated_[name_ + "_TIME"].set_value(ecf::to_iso_string(t));

            // Time Components

            int hours = t.hours();
            generated_[name_ + "_HOURS"].set_value(as_2_digits(hours));

            int minutes = t.minutes();
            generated_[name_ + "_MINUTES"].set_value(as_2_digits(minutes));

            int seconds = t.seconds();
            generated_[name_ + "_SECONDS"].set_value(as_2_digits(seconds));
        }
        catch (std::exception& e) {
            log(Log::ERR,
                MESSAGE("RepeatDateTime::update_repeat_genvar_value : " << toString() << "\n The current date("
                                                                        << date_as_string
                                                                        << ") is not valid, due to: " << e.what()));
            return;
        }
    }
}

bool RepeatDateTime::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatDateTime*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

void RepeatDateTime::setToLastValue() {
    set_value(ecf::repeat::to_seconds(end_));
}

long RepeatDateTime::last_valid_value() const {
    Instant valid = valid_value(value_);
    return ecf::repeat::to_seconds(valid);
}

Instant RepeatDateTime::valid_value(const Instant& value) const {
    return step_range(start_, end_, delta_).clamp(value);
}

long RepeatDateTime::last_valid_value_minus(int val) const {
    Instant last_value    = ecf::repeat::from_seconds(last_valid_value());
    Instant updated_value = last_value - Duration::of_seconds(val);
    return ecf::repeat::to_seconds(updated_value);
}

long RepeatDateTime::last_valid_value_plus(int val) const {
    Instant last_value    = ecf::repeat::from_seconds(last_valid_value());
    Instant updated_value = last_value + Duration::of_seconds(val);
    return ecf::repeat::to_seconds(updated_value);
}

void RepeatDateTime::reset() {
    set_value(ecf::repeat::to_seconds(start_));
}

std::string RepeatDateTime::dump() const {
    return MESSAGE(toString() << " value(" << ecf::repeat::format(value_) << ")");
}

bool RepeatDateTime::operator==(const RepeatDateTime& rhs) const {
    if (name_ != rhs.name_) {
        return false;
    }
    if (start_ != rhs.start_) {
        return false;
    }
    if (end_ != rhs.end_) {
        return false;
    }
    if (delta_ != rhs.delta_) {
        return false;
    }
    if (value_ != rhs.value_) {
        return false;
    }
    return true;
}

std::string RepeatDateTime::valueAsString() const {
    long value      = last_valid_value();
    Instant instant = ecf::repeat::from_seconds(value);
    return ecf::repeat::format(instant);
}

std::string RepeatDateTime::value_as_string(int index) const {
    try {
        return ecf::convert_to<std::string>(index);
    }
    catch (ecf::bad_conversion&) {
    }
    return {};
}

std::string RepeatDateTime::next_value_as_string() const {
    Instant next = ecf::repeat::from_seconds(last_valid_value()) + delta_;

    return ecf::repeat::format(valid_value(next));
}

std::string RepeatDateTime::prev_value_as_string() const {
    Instant previous = ecf::repeat::from_seconds(last_valid_value()) - delta_;

    return ecf::repeat::format(valid_value(previous));
}

void RepeatDateTime::increment() {
    auto new_value = value_ + delta_;
    set_value(ecf::repeat::to_seconds(new_value));
}

void RepeatDateTime::change(const std::string& value) {
    if (is_option_string(value)) {
        const std::string context = MESSAGE("RepeatDateTime::change: " << definition_of(*this));
        auto options              = parse_options(value, context);
        if (!options.begin && !options.end && !options.step) {
            auto current = option_as_instant(*options.current, "--current", context); // as a plain value
            changeValue(ecf::repeat::to_seconds(current));
            return;
        }

        Instant start  = options.begin ? option_as_instant(*options.begin, "--begin", context) : start_;
        Instant end    = options.end ? option_as_instant(*options.end, "--end", context) : end_;
        Duration delta = options.step ? option_as_duration(*options.step, "--step", context) : delta_;

        // The resulting Repeat must be valid as a whole; the constructor checks it
        RepeatDateTime candidate(name_, start, end, delta);
        if (options.current) {
            auto current = option_as_instant(*options.current, "--current", context);
            candidate.changeValue(ecf::repeat::to_seconds(current));
        }
        else {
            // the options change the begin, the end or the step
            auto step      = delta.total_seconds();
            bool continues = step_range(start, end, delta).contains(value_) &&
                             is_on_step_grid((value_ - start).total_seconds(), step);
            if (!valid() && !continues) {
                // A finished Repeat stays finished: its value moves one step past the new last value
                auto last        = (end - start).total_seconds() / step * step;
                candidate.value_ = start + Duration::of_seconds(last + step);
            }
            else {
                // Keep the value within the range, and on the step grid, moving it towards the start
                auto clamped     = step_range(start, end, delta).clamp(value_);
                auto offset      = (clamped - start).total_seconds();
                candidate.value_ = start + Duration::of_seconds(offset / step * step);
            }
        }

        start_ = candidate.start_;
        end_   = candidate.end_;
        delta_ = candidate.delta_;
        set_value(ecf::repeat::to_seconds(candidate.value_));
        return;
    }

    long new_date;
    try {
        auto instant = ecf::repeat::parse_instant(value);
        new_date     = ecf::repeat::to_seconds(instant);
    }
    catch (std::exception& e) {
        throw std::runtime_error(
            MESSAGE("RepeatDateTime::change: " << toString() << " The new date(" << value << ") is not valid"));
    }

    changeValue(new_date);
}

void RepeatDateTime::changeValue(long value) {
    ecf::repeat::require_savable(value,
                                 MESSAGE("RepeatDateTime::changeValue: " << toString() << "\nThe new value " << value
                                                                         << " (seconds since 1970)"));

    auto new_date = ecf::repeat::from_seconds(value);
    if (!step_range(start_, end_, delta_).contains(new_date)) {
        // n.b. the value is reported as an instant for a positive step, and in seconds for a negative step
        if (delta_ > Duration()) {
            throw std::runtime_error(MESSAGE("RepeatDateTime::changeValue: "
                                             << toString() << "\nThe new date should be in the range["
                                             << ecf::repeat::format(start_) << " : " << ecf::repeat::format(end_)
                                             << "] but found " << ecf::repeat::format(new_date)));
        }
        throw std::runtime_error(
            MESSAGE("RepeatDateTime::changeValue: " << toString() << "\nThe new date should be in the range["
                                                    << ecf::repeat::format(start_) << " : " << ecf::repeat::format(end_)
                                                    << "] but found " << value));
    }

    // Ensure that new value is in step
    auto diff = new_date - start_;
    if (!is_on_step_grid(diff.total_seconds(), delta_.total_seconds())) {
        throw std::runtime_error(MESSAGE("RepeatDateTime::changeValue: " << toString() << "\nThe new date " << value
                                                                         << " is not in line with the delta/step"));
    }

    set_value(value);
}

void RepeatDateTime::set_value(long value) {
    // Note: the node is incremented one past, the last value
    // In Node we increment() then check for validity
    // hence the value may be outside the valid range.
    // This can occur when an incremental sync happens,
    // hence, allow memento to copy the value as is.
    value_ = ecf::repeat::from_seconds(value);
    update_repeat_genvar_value();
    incr_state_change_no();
}

//======================================================================================

RepeatDateList::RepeatDateList(const std::string& variable, const std::vector<int>& l)
    : RepeatBase(variable),
      list_(l) {
    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatDateList: Invalid name: " + variable);
    }
    if (list_.empty()) {
        throw std::runtime_error("RepeatDateList: " + variable + " is empty");
    }

    for (int i : list_) {
        std::string date_i = ecf::convert_to<std::string>(i);
        if (date_i.size() != 8) {
            throw std::runtime_error(
                MESSAGE("Invalid Repeat datelist : " << variable << " the date " << i
                                                     << " is not valid. Please use yyyymmdd format."));
        }

        try {
            (void)ecf::Date::from_iso_string(date_i);
        }
        catch (std::exception& e) {
            throw std::runtime_error(
                MESSAGE("Invalid Repeat datelist : " << variable << " the date " << i
                                                     << " is not valid. Please use yyyymmdd format."));
        }
    }
}

void RepeatDateList::gen_variables(std::vector<Variable>& vec) const {
    vec.push_back(yyyy_);
    vec.push_back(mm_);
    vec.push_back(dom_);
    vec.push_back(dow_);
    vec.push_back(julian_);
    RepeatBase::gen_variables(vec);
}

const Variable& RepeatDateList::find_gen_variable(const std::string& name) const {
    if (name == name_) {
        return var_;
    }
    if (name == yyyy_.name()) {
        return yyyy_;
    }
    if (name == mm_.name()) {
        return mm_;
    }
    if (name == dom_.name()) {
        return dom_;
    }
    if (name == dow_.name()) {
        return dow_;
    }
    if (name == julian_.name()) {
        return julian_;
    }
    return Variable::EMPTY();
}

void RepeatDateList::update_repeat_genvar() const {
    RepeatBase::update_repeat_genvar();

    yyyy_.set_name(name_ + "_YYYY");
    yyyy_.set_value("<invalid>");
    mm_.set_name(name_ + "_MM");
    mm_.set_value("<invalid>");
    dom_.set_name(name_ + "_DD");
    dom_.set_value("<invalid>");
    dow_.set_name(name_ + "_DOW");
    dow_.set_value("<invalid>");
    julian_.set_name(name_ + "_JULIAN");
    julian_.set_value("<invalid>");

    update_repeat_genvar_value();
}

void RepeatDateList::update_repeat_genvar_value() const {
    if (valid()) {
        std::string date_as_string = valueAsString();
        try {
            auto the_date = ecf::Date::from_iso_string(date_as_string);
            auto year     = static_cast<int>(the_date.year());
            yyyy_.set_value(as_4_digits(year));

            auto month = the_date.month();
            mm_.set_value(as_2_digits(month));

            auto day_of_month = the_date.day();
            dom_.set_value(as_2_digits(day_of_month));

            auto day_of_week = the_date.day_of_week();
            dow_.set_value(std::to_string(day_of_week));

            auto julian_day = CalendarDate(last_valid_value()).as_julian_day().value();
            julian_.set_value(std::to_string(julian_day));
        }
        catch (std::exception& e) {
            log(Log::ERR,
                MESSAGE("RepeatDateList::update_repeat_genvar_value(): "
                        << toString() << "\n invalid current date: " << date_as_string << ", due to: " << e.what()));
        }
    }
}

int RepeatDateList::start() const {
    if (list_.empty()) {
        return 0;
    }
    return list_[0];
}
int RepeatDateList::end() const {
    if (list_.empty()) {
        return 0;
    }
    return list_[list_.size() - 1];
}

bool RepeatDateList::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatDateList*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

std::string RepeatDateList::dump() const {
    return MESSAGE(toString() << " ordinal-value(" << value() << ") value-as-string(" << valueAsString() << ")");
}

void RepeatDateList::reset() {
    set_value(0);
}

void RepeatDateList::increment() {
    set_value(currentIndex_ + 1);
}

long RepeatDateList::value() const {
    if (list_.empty()) {
        return 0;
    }

    if (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())) {
        return list_[currentIndex_];
    }
    return 0;
}

long RepeatDateList::last_valid_value() const {
    if (list_.empty()) {
        return 0;
    }

    if (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())) {
        return list_[currentIndex_];
    }
    if (currentIndex_ < 0) {
        return list_[0];
    }
    if (currentIndex_ >= static_cast<int>(list_.size())) {
        return list_[list_.size() - 1];
    }
    return 0;
}

long RepeatDateList::last_valid_value_minus(int val) const {
    long last_value = last_valid_value();
    if (last_value == 0) {
        return 0;
    }

    return (CalendarDate(last_value) - val).value();
}

long RepeatDateList::last_valid_value_plus(int val) const {
    long last_value = last_valid_value();
    if (last_value == 0) {
        return 0;
    }

    return (CalendarDate(last_value) + val).value();
}

void RepeatDateList::setToLastValue() {
    if (list_.empty()) {
        return;
    }
    set_value(static_cast<int>(list_.size() - 1));
}

std::string RepeatDateList::valueAsString() const {
    return ecf::convert_to<std::string>(last_valid_value());
}

std::string RepeatDateList::value_as_string(int index) const {
    if (list_.empty()) {
        return std::string("0");
    }
    if (index >= 0 && index < static_cast<int>(list_.size())) {
        return ecf::convert_to<std::string>(list_[index]);
    }
    if (index < 0) {
        return ecf::convert_to<std::string>(list_[0]);
    }
    if (index >= static_cast<int>(list_.size())) {
        return ecf::convert_to<std::string>(list_[list_.size() - 1]);
    }
    return std::string{};
}

std::string RepeatDateList::next_value_as_string() const {
    if (list_.empty()) {
        return std::string("0");
    }

    int index = currentIndex_;
    index++;
    return value_as_string(index);
}

std::string RepeatDateList::prev_value_as_string() const {
    if (list_.empty()) {
        return std::string("0");
    }

    int index = currentIndex_;
    index--;
    return value_as_string(index);
}

void RepeatDateList::change(const std::string& value) {
    const std::string context    = MESSAGE("RepeatDateList::change: " << definition_of(*this));
    auto current                 = list_current_option(value);
    const std::string& selection = current ? *current : value;
    if (!current) {
        refuse_range_option_on_list(value, context, "datelist");
    }

    // See if it matches one of the dates
    int new_val = 0;
    try {
        new_val = ecf::convert_to<int>(selection);
    }
    catch (...) {
        throw std::runtime_error(MESSAGE(
            "RepeatDateList::change: " << toString() << "\nThe new value " << selection
                                       << " is must be convertible to integer, and correspond to an existing value\n"));
    }

    for (size_t i = 0; i < list_.size(); i++) {
        if (list_[i] == new_val) {
            set_value(i);
            return;
        }
    }

    throw std::runtime_error(MESSAGE("RepeatDateList::change: " << toString() << "\nThe new value " << selection
                                                                << " is not a valid member of the date list\n"));
}

void RepeatDateList::changeValue(long value) {
    if (list_.empty()) {
        return;
    }

    if (value < 0 || value >= static_cast<int>(list_.size())) {
        throw std::runtime_error(MESSAGE("RepeatDateList::changeValue:" << toString() << "\nThe new value '" << value
                                                                        << "' is not a valid index "
                                                                        << "expected range[0-" << list_.size() - 1
                                                                        << "] but found '" << value << "'"));
    }
    set_value(value);
}

void RepeatDateList::set_value(long value) {
    if (list_.empty()) {
        return;
    }

    // Note: the node is incremented one past, the last value
    // In Node we increment() then check for validity
    // hence the value may be outside the valid range.
    // This can occur when an incremental sync happens,
    // hence, allow memento to copy the value as is.
    currentIndex_ = value;
    update_repeat_genvar_value();
    incr_state_change_no();
}

bool RepeatDateList::operator==(const RepeatDateList& rhs) const {
    if (name_ != rhs.name_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatDateList::operator==( name_(" << name_ << ") != rhs.name_(" << rhs.name_ << "))\n";
        }
#endif
        return false;
    }
    if (list_ != rhs.list_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatDateList::operator==( list_ != rhs.list_ )\n";
        }
#endif
        return false;
    }
    if (currentIndex_ != rhs.currentIndex_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatDateList::operator==( currentIndex_(" << currentIndex_ << ") != rhs.currentIndex_("
                      << rhs.currentIndex_ << "))\n";
        }
#endif
        return false;
    }
    return true;
}

//======================================================================================

RepeatDateTimeList::RepeatDateTimeList(const std::string& variable, const std::vector<Instant>& l)
    : RepeatBase(variable),
      list_(l) {
    for (Instant& instant : list_) {
        instant = ecf::repeat::whole_seconds(instant);
    }

    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatDateTimeList: Invalid name: " + variable);
    }
    if (list_.empty()) {
        throw std::runtime_error("RepeatDateTimeList: " + variable + " is empty");
    }

    for (const Instant& i : list_) {
        auto ts = ecf::repeat::format(i);
        if (ts.size() != 15) {
            throw std::runtime_error(
                MESSAGE("Invalid Repeat datetimelist : " << variable << " the datetime " << ts
                                                         << " is not valid. Please use yyyymmddTHHMMSS format."));
        }
        ecf::repeat::require_savable(ecf::repeat::to_seconds(i),
                                     MESSAGE("Invalid Repeat datetimelist : " << variable << " the datetime " << ts));
    }
}

void RepeatDateTimeList::gen_variables(std::vector<Variable>& vec) const {
    for (const auto& entry : generated_) {
        vec.push_back(entry);
    }
    RepeatBase::gen_variables(vec);
}

const Variable& RepeatDateTimeList::find_gen_variable(const std::string& name) const {
    if (name == name_) {
        return var_;
    }
    for (const auto& entry : generated_) {
        if (entry.name() == name) {
            return entry;
        }
    }
    return Variable::EMPTY();
}

void RepeatDateTimeList::update_repeat_genvar() const {
    RepeatBase::update_repeat_genvar();

    // Reset variables values
    generated_.set_value("<invalid>");

    update_repeat_genvar_value();
}

void RepeatDateTimeList::update_repeat_genvar_value() const {
    if (valid()) {
        std::string date_as_string = valueAsString();
        try {
            auto dt = ecf::Instant::from_iso_string(date_as_string);

            auto d = dt.date();

            generated_[name_ + "_DATE"].set_value(ecf::to_iso_string(d));

            auto year = static_cast<int>(d.year());
            generated_[name_ + "_YYYY"].set_value(as_4_digits(year));

            auto month = d.month();
            generated_[name_ + "_MM"].set_value(as_2_digits(month));

            auto day = d.day();
            generated_[name_ + "_DD"].set_value(as_2_digits(day));

            auto julian = d.julian_day();
            generated_[name_ + "_JULIAN"].set_value(std::to_string(julian));

            auto t = dt.time_of_day();

            generated_[name_ + "_TIME"].set_value(ecf::to_iso_string(t));

            int hours = t.hours();
            generated_[name_ + "_HOURS"].set_value(as_2_digits(hours));

            int minutes = t.minutes();
            generated_[name_ + "_MINUTES"].set_value(as_2_digits(minutes));

            int seconds = t.seconds();
            generated_[name_ + "_SECONDS"].set_value(as_2_digits(seconds));
        }
        catch (std::exception& e) {
            log(Log::ERR,
                MESSAGE("RepeatDateTimeList::update_repeat_genvar_value : " << toString() << "\n The current datetime("
                                                                            << date_as_string
                                                                            << ") is not valid, due to: " << e.what()));
            return;
        }
    }
}

int RepeatDateTimeList::start() const {
    if (list_.empty()) {
        return 0;
    }
    return ecf::repeat::to_seconds(list_[0]);
}

int RepeatDateTimeList::end() const {
    if (list_.empty()) {
        return 0;
    }
    return ecf::repeat::to_seconds(list_[list_.size() - 1]);
}

long RepeatDateTimeList::value() const {
    if (list_.empty()) {
        return 0;
    }
    if (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())) {
        return ecf::repeat::to_seconds(list_[currentIndex_]);
    }
    return 0;
}

long RepeatDateTimeList::last_valid_value() const {
    if (list_.empty()) {
        return 0;
    }
    if (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())) {
        return ecf::repeat::to_seconds(list_[currentIndex_]);
    }
    if (currentIndex_ < 0) {
        return ecf::repeat::to_seconds(list_[0]);
    }
    if (currentIndex_ >= static_cast<int>(list_.size())) {
        return ecf::repeat::to_seconds(list_[list_.size() - 1]);
    }
    return 0;
}

long RepeatDateTimeList::last_valid_value_minus(int val) const {
    long lv = last_valid_value();
    if (lv == 0) {
        return 0;
    }
    Instant last    = ecf::repeat::from_seconds(lv);
    Instant updated = last - Duration::of_seconds(val);
    return ecf::repeat::to_seconds(updated);
}

long RepeatDateTimeList::last_valid_value_plus(int val) const {
    long lv = last_valid_value();
    if (lv == 0) {
        return 0;
    }
    Instant last    = ecf::repeat::from_seconds(lv);
    Instant updated = last + Duration::of_seconds(val);
    return ecf::repeat::to_seconds(updated);
}

bool RepeatDateTimeList::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatDateTimeList*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

std::string RepeatDateTimeList::dump() const {
    return MESSAGE(toString() << " ordinal-value(" << value() << ") value-as-string(" << valueAsString() << ")");
}

void RepeatDateTimeList::reset() {
    set_value(0);
}

void RepeatDateTimeList::increment() {
    set_value(currentIndex_ + 1);
}

void RepeatDateTimeList::setToLastValue() {
    if (list_.empty()) {
        return;
    }
    set_value(static_cast<int>(list_.size() - 1));
}

std::string RepeatDateTimeList::valueAsString() const {
    if (list_.empty()) {
        return {};
    }
    int index = currentIndex_;
    if (index < 0) {
        index = 0;
    }
    if (index >= static_cast<int>(list_.size())) {
        index = static_cast<int>(list_.size() - 1);
    }
    return ecf::repeat::format(list_[index]);
}

std::string RepeatDateTimeList::value_as_string(int index) const {
    if (list_.empty()) {
        return {};
    }
    if (index < 0) {
        index = 0;
    }
    if (index >= static_cast<int>(list_.size())) {
        index = static_cast<int>(list_.size() - 1);
    }
    return ecf::repeat::format(list_[index]);
}

std::string RepeatDateTimeList::next_value_as_string() const {
    if (list_.empty()) {
        return {};
    }
    return value_as_string(currentIndex_ + 1);
}

std::string RepeatDateTimeList::prev_value_as_string() const {
    if (list_.empty()) {
        return {};
    }
    return value_as_string(currentIndex_ - 1);
}

void RepeatDateTimeList::change(const std::string& value) {
    const std::string context    = MESSAGE("RepeatDateTimeList::change: " << definition_of(*this));
    auto current                 = list_current_option(value);
    const std::string& selection = current ? *current : value;
    if (!current) {
        refuse_range_option_on_list(value, context, "datetimelist");
    }

    Instant target;
    try {
        target = ecf::repeat::parse_instant(selection);
    }
    catch (std::exception&) {
        throw std::runtime_error(
            MESSAGE("RepeatDateTimeList::change: " << toString() << "\nThe new value " << selection
                                                   << " is not a valid datetime (yyyymmddTHHMMSS)"));
    }

    for (size_t i = 0; i < list_.size(); i++) {
        if (list_[i] == target) {
            set_value(static_cast<long>(i));
            return;
        }
    }

    throw std::runtime_error(MESSAGE("RepeatDateTimeList::change: " << toString() << "\nThe new value " << selection
                                                                    << " is not a valid member of the datetimelist\n"));
}

void RepeatDateTimeList::changeValue(long value) {
    if (list_.empty()) {
        return;
    }
    if (value < 0 || value >= static_cast<long>(list_.size())) {
        throw std::runtime_error(MESSAGE("RepeatDateTimeList::changeValue:" << toString() << "\nThe new value '"
                                                                            << value << "' is not a valid index "
                                                                            << "expected range[0-" << list_.size() - 1
                                                                            << "] but found '" << value << "'"));
    }
    set_value(value);
}

void RepeatDateTimeList::set_value(long value) {
    if (list_.empty()) {
        return;
    }
    currentIndex_ = value;
    update_repeat_genvar_value();
    incr_state_change_no();
}

bool RepeatDateTimeList::operator==(const RepeatDateTimeList& rhs) const {
    if (name_ != rhs.name_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatDateTimeList::operator==( name_(" << name_ << ") != rhs.name_(" << rhs.name_ << "))\n";
        }
#endif
        return false;
    }
    if (list_ != rhs.list_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatDateTimeList::operator==( list_ != rhs.list_ )\n";
        }
#endif
        return false;
    }
    if (currentIndex_ != rhs.currentIndex_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatDateTimeList::operator==( currentIndex_(" << currentIndex_ << ") != rhs.currentIndex_("
                      << rhs.currentIndex_ << "))\n";
        }
#endif
        return false;
    }
    return true;
}

//======================================================================================

RepeatInteger::RepeatInteger(const std::string& variable, int start, int end, int delta)
    : RepeatBase(variable),
      start_(start),
      end_(end),
      delta_(delta),
      value_(start) {
    // cout << toString() << "\n";
    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatInteger: Invalid name: " + variable);
    }
}
RepeatInteger::RepeatInteger() = default;

void RepeatInteger::validate(const std::string& variable, int start, int end, int delta) {
    if (delta == 0) {
        throw std::runtime_error(MESSAGE("Invalid Repeat integer: the step cannot be zero: repeat integer "
                                         << variable << " " << start << " " << end << " " << delta));
    }
    if (!step_range(start, end, delta).is_ordered()) {
        if (delta > 0) {
            throw std::runtime_error(
                MESSAGE("Invalid Repeat integer: the end cannot be less than the start, when the step is positive: "
                        << "repeat integer " << variable << " " << start << " " << end << " " << delta));
        }
        throw std::runtime_error(
            MESSAGE("Invalid Repeat integer: the start cannot be less than the end, when the step is negative: "
                    << "repeat integer " << variable << " " << start << " " << end << " " << delta));
    }
}

bool RepeatInteger::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatInteger*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

void RepeatInteger::reset() {
    value_ = start_;
    incr_state_change_no();
}

long RepeatInteger::last_valid_value() const {
    return valid_value(value_);
}

long RepeatInteger::valid_value(long value) const {
    return step_range(start_, end_, delta_).clamp(value);
}

void RepeatInteger::increment() {
    value_ += delta_;
    incr_state_change_no();
}

void RepeatInteger::change(const std::string& value) {
    if (is_option_string(value)) {
        const std::string context = MESSAGE("RepeatInteger::change: " << definition_of(*this));
        auto options              = parse_options(value, context);
        if (!options.begin && !options.end && !options.step) {
            changeValue(option_as_int(*options.current, "--current", context)); // as a plain value
            return;
        }

        int start = options.begin ? option_as_int(*options.begin, "--begin", context) : start_;
        int end   = options.end ? option_as_int(*options.end, "--end", context) : end_;
        int delta = options.step ? option_as_int(*options.step, "--step", context) : delta_;

        // The resulting Repeat must be valid as a whole
        validate(name_, start, end, delta);

        // The value completing the Repeat (one step past the last value) is written to checkpoints as an int
        long long last       = start + (static_cast<long long>(end) - start) / delta * delta;
        long long completion = last + delta;
        if (completion < std::numeric_limits<int>::min() || completion > std::numeric_limits<int>::max()) {
            throw std::runtime_error(MESSAGE(context << ": the value completing the Repeat (" << completion
                                                     << ") is out of the range of integers"));
        }

        RepeatInteger candidate(name_, start, end, delta, value_);
        if (options.current) {
            long current = option_as_int(*options.current, "--current", context);
            candidate.changeValue(current);
        }
        else {
            // the options change the begin, the end or the step
            bool continues =
                step_range(start, end, delta).contains(value_) && is_on_step_grid<long>(value_ - start, delta);
            if (!valid() && !continues) {
                // A finished Repeat stays finished: its value moves one step past the new last value
                candidate.value_ = static_cast<long>(completion);
            }
            else {
                // Keep the value within the range, and on the step grid, moving it towards the start
                long clamped     = step_range(start, end, delta).clamp(value_);
                candidate.value_ = start + (clamped - start) / delta * delta;
            }
        }

        start_ = candidate.start_;
        end_   = candidate.end_;
        delta_ = candidate.delta_;
        set_value(candidate.value_);
        return;
    }

    long new_value = 0;
    try {
        new_value = ecf::convert_to<long>(value);
    }
    catch (const ecf::bad_conversion&) {
        throw std::runtime_error(MESSAGE("RepeatInteger::change:" << toString() << " The new value(" << value
                                                                  << ") is not convertible to an long"));
    }
    changeValue(new_value);
}

void RepeatInteger::changeValue(long value) {
    if (!step_range(start_, end_, delta_).contains(value)) {
        throw std::runtime_error(
            MESSAGE("RepeatInteger::changeValue:" << toString() << ". The new value should be in the range[" << start_
                                                  << "-" << end_ << "] but found " << value));
    }

    // A zero step (possible in a Repeat restored from a checkpoint) defines no step grid
    if (delta_ != 0 && !is_on_step_grid<long>(value - start_, delta_)) {
        throw std::runtime_error(MESSAGE("RepeatInteger::changeValue:" << toString() << ". The new value " << value
                                                                       << " is not in line with the delta/step"));
    }
    set_value(value);
}

void RepeatInteger::set_value(long value) {
    // To be used by Memento only. as it does no checking
    // Note: the node is incremented one past, the last value
    // In Node we increment() then check for validity
    // hence value may be outside the valid range.
    // This can occur when an incremental sync happens,
    // hence, allow memento to copy the value as is.
    value_ = value;
    incr_state_change_no();
}

void RepeatInteger::setToLastValue() {
    value_ = end_;
    incr_state_change_no();
}

std::string RepeatInteger::dump() const {
    return MESSAGE(toString() << " value(" << value_ << ")");
}

bool RepeatInteger::operator==(const RepeatInteger& rhs) const {
    if (name_ != rhs.name_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatInteger::operator==( name_(" << name_ << ") != rhs.name_(" << rhs.name_ << "))"
                      << "\n";
        }
#endif
        return false;
    }
    if (start_ != rhs.start_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatInteger::operator==( start_(" << start_ << ") != rhs.start_(" << rhs.start_ << "))"
                      << "\n";
        }
#endif
        return false;
    }
    if (end_ != rhs.end_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatInteger::operator==( end_(" << end_ << ") != rhs.end_(" << rhs.end_ << "))"
                      << "\n";
        }
#endif
        return false;
    }
    if (delta_ != rhs.delta_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatInteger::operator==( delta_(" << delta_ << ") != rhs.delta_(" << rhs.delta_ << "))"
                      << "\n";
        }
#endif
        return false;
    }
    if (value_ != rhs.value_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatInteger::operator==( value_(" << value_ << ") != rhs.value_(" << rhs.value_ << "))"
                      << "\n";
        }
#endif
        return false;
    }
    return true;
}

std::string RepeatInteger::valueAsString() const {
    /// will throw an ecf::bad_conversion if value is not convertible to a string
    try {
        return ecf::convert_to<std::string>(last_valid_value());
    }
    catch (const ecf::bad_conversion&) {
        LOG_ASSERT(false, "");
    }
    return std::string{};
}

std::string RepeatInteger::value_as_string(int index) const {
    /// will throw an ecf::bad_conversion if value is not convertible to a string
    try {
        return ecf::convert_to<std::string>(index);
    }
    catch (const ecf::bad_conversion&) {
    }
    return std::string{};
}

std::string RepeatInteger::next_value_as_string() const {
    long val = last_valid_value();
    val += delta_;
    try {
        return ecf::convert_to<std::string>(valid_value(val));
    }
    catch (const ecf::bad_conversion&) {
    }
    return std::string{};
}

std::string RepeatInteger::prev_value_as_string() const {
    long val = last_valid_value();
    val -= delta_;
    try {
        return ecf::convert_to<std::string>(valid_value(val));
    }
    catch (const ecf::bad_conversion&) {
    }
    return std::string{};
}

//======================================================================================

RepeatEnumerated::RepeatEnumerated(const std::string& variable, const std::vector<std::string>& theEnums)
    : RepeatBase(variable),
      theEnums_(theEnums) {
    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatEnumerated: Invalid name: " + variable);
    }
    if (theEnums.empty()) {
        throw std::runtime_error("RepeatEnumerated: " + variable + " is empty");
    }
}

int RepeatEnumerated::end() const {
    if (theEnums_.empty()) {
        return 0;
    }
    return static_cast<int>(theEnums_.size() - 1);
}

bool RepeatEnumerated::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatEnumerated*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

std::string RepeatEnumerated::dump() const {
    return MESSAGE(toString() << " ordinal-value(" << value() << ")   value-as-string(" << valueAsString() << ")");
}

void RepeatEnumerated::reset() {
    currentIndex_ = 0;
    incr_state_change_no();
}

void RepeatEnumerated::increment() {
    currentIndex_++;
    incr_state_change_no();
}

long RepeatEnumerated::value() const {
    if (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(theEnums_.size())) {
        try {
            return ecf::convert_to<int>(theEnums_[currentIndex_]);
        }
        catch (const ecf::bad_conversion&) {
            // Ignore and return currentIndex_
        }
    }
    return currentIndex_;
}

long RepeatEnumerated::last_valid_value() const {
    if (!theEnums_.empty()) {
        if (currentIndex_ < 0) {
            try {
                return ecf::convert_to<int>(theEnums_[0]);
            }
            catch (const ecf::bad_conversion&) { /* Ignore and return first index */
            }
            return 0;
        }
        if (currentIndex_ >= static_cast<int>(theEnums_.size())) {

            try {
                return ecf::convert_to<int>(theEnums_[theEnums_.size() - 1]);
            }
            catch (const ecf::bad_conversion&) { /* Ignore and return last index */
            }
            return static_cast<long>(theEnums_.size() - 1);
        }

        // return current value as integer or as index
        return value();
    }
    return 0;
}

void RepeatEnumerated::setToLastValue() {
    currentIndex_ = static_cast<int>(theEnums_.size() - 1);
    if (currentIndex_ < 0) {
        currentIndex_ = 0;
    }
    incr_state_change_no();
}

std::string RepeatEnumerated::valueAsString() const {
    // This must always return a valid value
    if (!theEnums_.empty()) {

        // Returns the last valid value
        if (currentIndex_ < 0) {
            return theEnums_[0]; // return first
        }

        if (currentIndex_ >= static_cast<int>(theEnums_.size())) {
            return theEnums_[theEnums_.size() - 1]; // return last
        }

        return theEnums_[currentIndex_];
    }
    return std::string{};
}

std::string RepeatEnumerated::value_as_string(int index) const {
    if (index >= 0 && index < static_cast<int>(theEnums_.size())) {
        return theEnums_[index];
    }
    return std::string{};
}

std::string RepeatEnumerated::next_value_as_string() const {
    if (theEnums_.empty()) {
        return std::string{};
    }

    int index = currentIndex_;
    index++;
    if (index < 0) {
        return theEnums_[0]; // return first
    }
    if (index >= static_cast<int>(theEnums_.size())) {
        return theEnums_[theEnums_.size() - 1]; // return last
    }
    return theEnums_[index];
}

std::string RepeatEnumerated::prev_value_as_string() const {
    if (theEnums_.empty()) {
        return std::string{};
    }

    int index = currentIndex_;
    index--;
    if (index < 0) {
        return theEnums_[0]; // return first
    }
    if (index >= static_cast<int>(theEnums_.size())) {
        return theEnums_[theEnums_.size() - 1]; // return last
    }
    return theEnums_[index];
}

void RepeatEnumerated::change(const std::string& value) {
    const std::string context    = MESSAGE("RepeatEnumerated::change: " << definition_of(*this));
    auto current                 = list_current_option(value);
    const std::string& selection = current ? *current : value;

    // See if it matches one of the enums
    for (size_t i = 0; i < theEnums_.size(); i++) {
        if (theEnums_[i] == selection) {
            currentIndex_ = i;
            incr_state_change_no();
            return;
        }
    }
    if (!current) {
        refuse_range_option_on_list(value, context, "enumerated");
    }

    // If the value is convertible to an integer, treat as an index
    try {
        auto index = ecf::convert_to<long>(selection);
        changeValue(index); // can throw if out of range
        return;
    }
    catch (const ecf::bad_conversion&) {
    }

    throw std::runtime_error(
        MESSAGE("RepeatEnumerated::change:" << toString() << "\nThe new value " << selection
                                            << " is not a valid index or a member of the enumerated list\n"));
}

void RepeatEnumerated::changeValue(long value) {
    if (value < 0 || value >= static_cast<int>(theEnums_.size())) {
        throw std::runtime_error(MESSAGE("RepeatEnumerated::changeValue:" << toString() << "\nThe new value '" << value
                                                                          << "' is not a valid index "
                                                                          << "expected range[0-" << theEnums_.size() - 1
                                                                          << "] but found '" << value << "'"));
    }
    set_value(value);
}

void RepeatEnumerated::set_value(long value) {
    // Note: the node is incremented one past, the last value
    // In Node we increment() then check for validity
    // hence value may be outside the valid range.
    // This can occur when an incremental sync happens,
    // hence, allow memento to copy the value as is.
    currentIndex_ = value;
    incr_state_change_no();
}

bool RepeatEnumerated::operator==(const RepeatEnumerated& rhs) const {
    if (name_ != rhs.name_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatEnumerated::operator==( name_(" << name_ << ") != rhs.name_(" << rhs.name_ << "))\n";
        }
#endif
        return false;
    }
    if (theEnums_ != rhs.theEnums_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatEnumerated::operator==( theEnums_ != rhs.theEnums_ )\n";
        }
#endif
        return false;
    }
    if (currentIndex_ != rhs.currentIndex_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "RepeatEnumerated::operator==( currentIndex_(" << currentIndex_ << ") != rhs.currentIndex_("
                      << rhs.currentIndex_ << "))\n";
        }
#endif
        return false;
    }
    return true;
}

//======================================================================================

RepeatString::RepeatString(const std::string& variable, const std::vector<std::string>& theEnums)
    : RepeatBase(variable),
      theStrings_(theEnums) {
    if (!ecf::algorithm::is_valid_name(variable)) {
        throw std::runtime_error("RepeatString:: Invalid name: " + variable);
    }
    if (theEnums.empty()) {
        throw std::runtime_error("RepeatString : " + variable + " is empty");
    }
}

int RepeatString::end() const {
    if (theStrings_.empty()) {
        return 0;
    }
    return static_cast<int>(theStrings_.size() - 1);
}

bool RepeatString::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatString*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

std::string RepeatString::dump() const {
    return MESSAGE(toString() << " ordinal-value(" << value() << ")   value-as-string(" << valueAsString() << ")");
}

void RepeatString::reset() {
    currentIndex_ = 0;
    incr_state_change_no();
}

long RepeatString::last_valid_value() const {
    if (!theStrings_.empty()) {
        if (currentIndex_ < 0) {
            return 0;
        }
        if (currentIndex_ >= static_cast<int>(theStrings_.size())) {
            return static_cast<long>(theStrings_.size() - 1);
        }
        return currentIndex_;
    }
    return 0;
}

std::string RepeatString::next_value_as_string() const {
    if (!theStrings_.empty()) {
        int index = currentIndex_;
        index++;
        if (index < 0) {
            return theStrings_[0]; // return first
        }
        if (index >= static_cast<int>(theStrings_.size())) {
            return theStrings_[theStrings_.size() - 1]; // return last
        }
        return theStrings_[index];
    }
    return std::string{};
}

std::string RepeatString::prev_value_as_string() const {
    if (!theStrings_.empty()) {
        int index = currentIndex_;
        index--;
        if (index < 0) {
            return theStrings_[0]; // return first
        }
        if (index >= static_cast<int>(theStrings_.size())) {
            return theStrings_[theStrings_.size() - 1]; // return last
        }
        return theStrings_[index];
    }
    return std::string{};
}

void RepeatString::increment() {
    currentIndex_++;
    incr_state_change_no();
}

void RepeatString::setToLastValue() {
    currentIndex_ = static_cast<int>(theStrings_.size() - 1);
    if (currentIndex_ < 0) {
        currentIndex_ = 0;
    }
    incr_state_change_no();
}

std::string RepeatString::valueAsString() const {
    if (!theStrings_.empty()) {
        return theStrings_[last_valid_value()];
    }
    return std::string{};
}

std::string RepeatString::value_as_string(int index) const {
    if (index >= 0 && index < static_cast<int>(theStrings_.size())) {
        return theStrings_[index];
    }
    return std::string{};
}

void RepeatString::change(const std::string& value) {
    const std::string context    = MESSAGE("RepeatString::change: " << definition_of(*this));
    auto current                 = list_current_option(value);
    const std::string& selection = current ? *current : value;

    // See if it matches one of the strings
    for (size_t i = 0; i < theStrings_.size(); i++) {
        if (theStrings_[i] == selection) {
            currentIndex_ = i;
            incr_state_change_no();
            return;
        }
    }
    if (!current) {
        refuse_range_option_on_list(value, context, "string");
    }

    // If the value is convertible to an integer, treat as an index
    try {
        long index = ecf::convert_to<int>(selection);
        changeValue(index);
        return;
    }
    catch (const ecf::bad_conversion&) {
    }

    throw std::runtime_error(MESSAGE("RepeatString::change: " << toString() << "\nThe new value " << selection
                                                              << " is not a valid index or member of the string list"));
}

void RepeatString::changeValue(long value) {
    if (value < 0 || value >= static_cast<int>(theStrings_.size())) {
        throw std::runtime_error(MESSAGE("RepeatString::change: "
                                         << toString() << " The new the integer " << value << " is not a valid index "
                                         << "expected range[0-" << theStrings_.size() - 1 << "]'"));
    }
    set_value(value);
}

void RepeatString::set_value(long value) {
    // Note: the node is incremented one past, the last value
    // In Node we increment() then check for validity
    // hence value may be outside the valid range.
    // This can occur when an incremental sync happens,
    // hence, allow memento to copy the value as is.
    currentIndex_ = value;
    incr_state_change_no();
}

bool RepeatString::operator==(const RepeatString& rhs) const {
    if (name_ != rhs.name_) {
        return false;
    }
    if (theStrings_ != rhs.theStrings_) {
        return false;
    }
    if (currentIndex_ != rhs.currentIndex_) {
        return false;
    }
    return true;
}

//=======================================================================================

bool RepeatDay::compare(RepeatBase* rb) const {
    auto* rhs = dynamic_cast<RepeatDay*>(rb);
    if (!rhs) {
        return false;
    }
    return operator==(*rhs);
}

void RepeatDay::change(const std::string& value) {
    if (!is_option_string(value)) {
        return; // a repeat day has no current value: a plain value is ignored
    }

    const std::string context = MESSAGE("RepeatDay::change: " << definition_of(*this));
    auto options              = parse_options(value, context);
    refuse_option(options.begin, "--begin", context, "day");
    refuse_option(options.end, "--end", context, "day");
    refuse_option(options.current, "--current", context, "day");

    if (options.step) {
        step_ = option_as_int(*options.step, "--step", context);
        incr_state_change_no();
    }
}

std::string RepeatDay::dump() const {
    return toString();
}

bool RepeatDay::operator==(const RepeatDay& rhs) const {
    if (step_ != rhs.step_) {
        return false;
    }
    return true;
}

// =========================================================================================

template <class Archive>
void RepeatBase::serialize(Archive& ar) {
    ar(CEREAL_NVP(name_));
}

template <class Archive>
void RepeatDate::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<RepeatBase>(this),
       CEREAL_NVP(start_),
       CEREAL_NVP(end_),
       CEREAL_NVP(delta_),
       CEREAL_NVP(value_));
}

template <class Archive>
void RepeatDateTime::serialize(Archive& ar, std::uint32_t const version) {
    SavedInstant start(start_);
    SavedInstant end(end_);
    SavedStep delta(delta_);
    SavedInstant value(value_);
    ar(cereal::base_class<RepeatBase>(this),
       cereal::make_nvp("start_", start),
       cereal::make_nvp("end_", end),
       cereal::make_nvp("delta_", delta),
       cereal::make_nvp("value_", value));
    if constexpr (Archive::is_loading::value) {
        start_ = start.get();
        end_   = end.get();
        delta_ = delta.get();
        value_ = value.get();
    }
}

template <class Archive>
void RepeatInteger::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<RepeatBase>(this),
       CEREAL_NVP(start_),
       CEREAL_NVP(end_),
       CEREAL_NVP(delta_),
       CEREAL_NVP(value_));
}

template <class Archive>
void RepeatEnumerated::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<RepeatBase>(this), CEREAL_NVP(theEnums_), CEREAL_NVP(currentIndex_));
}

template <class Archive>
void RepeatDateList::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<RepeatBase>(this), CEREAL_NVP(list_), CEREAL_NVP(currentIndex_));
}

template <class Archive>
void RepeatDateTimeList::serialize(Archive& ar, std::uint32_t const version) {
    std::vector<SavedInstant> list(list_.begin(), list_.end());
    ar(cereal::base_class<RepeatBase>(this), cereal::make_nvp("list_", list), CEREAL_NVP(currentIndex_));
    if constexpr (Archive::is_loading::value) {
        list_.clear();
        for (const auto& instant : list) {
            list_.push_back(instant.get());
        }
    }
}

template <class Archive>
void RepeatString::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<RepeatBase>(this), CEREAL_NVP(theStrings_), CEREAL_NVP(currentIndex_));
}

template <class Archive>
void RepeatDay::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<RepeatBase>(this), CEREAL_NVP(step_));
}

template <class Archive>
void Repeat::serialize(Archive& ar, std::uint32_t const version) {
    ar(CEREAL_NVP(type_));
}

CEREAL_TEMPLATE_SPECIALIZE(RepeatBase);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatDate);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatDateTime);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatDateList);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatDateTimeList);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatInteger);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatEnumerated);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatString);
CEREAL_TEMPLATE_SPECIALIZE_V(RepeatDay);
CEREAL_TEMPLATE_SPECIALIZE_V(Repeat);

CEREAL_REGISTER_TYPE(RepeatDate)
CEREAL_REGISTER_TYPE(RepeatDateTime)
CEREAL_REGISTER_TYPE(RepeatDateList)
CEREAL_REGISTER_TYPE(RepeatDateTimeList)
CEREAL_REGISTER_TYPE(RepeatInteger)
CEREAL_REGISTER_TYPE(RepeatEnumerated)
CEREAL_REGISTER_TYPE(RepeatString)
CEREAL_REGISTER_TYPE(RepeatDay)
