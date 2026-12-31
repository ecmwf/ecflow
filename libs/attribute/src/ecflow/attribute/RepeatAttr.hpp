// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief Repeat Attribute. Please note that for repeat string, enumeration
///        the positional index is used for evaluation.
///
/// Simulation: Simulation must not affect the real job submission in the server.
///   o Infinite repeats cause problems with simulation, hence we have
///     a mechanism to stop this, when reset is called, via server this is disabled
///

#include <cassert>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <type_traits>
#include <vector>

#include "ecflow/attribute/RepeatInstant.hpp"
#include "ecflow/attribute/Variable.hpp"
#include "ecflow/core/TypeTraits.hpp"

/////////////////////////////////////////////////////////////////////////
// Node can only have one repeat.
//
class RepeatBase {
public:
    explicit RepeatBase(const std::string& name)
        : name_(name) {}
    RepeatBase() = default;
    virtual ~RepeatBase();

    /// make non-virtual so that it can be in-lined. Called millions of times
    const std::string& name() const { return name_; }
    virtual int start() const = 0;
    virtual int end() const   = 0;
    virtual int step() const  = 0;

    ///
    /// @brief Retrieve the zero-based index of the current repeat position.
    ///
    /// @return the zero-based index of the current repeat position
    ///
    virtual long current_index() const = 0;

    ///
    /// @brief Retrieve the current repeat value
    ///
    /// @return the current repeat value as a human-readable string.
    ///
    virtual std::string current_value() const = 0;

    // Handle generated variables
    virtual void gen_variables(std::vector<Variable>& vec) const { vec.push_back(var_); }
    virtual const Variable& find_gen_variable(const std::string& name) const {
        return name == name_ ? var_ : Variable::EMPTY();
    }
    virtual void update_repeat_genvar() const;

    // After Repeat expiration the last call to increment() can cause
    // value to be beyond the last valid value
    // Depending on the kind of repeat the returned can be value or the current index
    // RepeatDate       -> value
    // RepeatDateTime   -> value
    // RepeatDateList   -> value
    // RepeatString     -> index into array of strings
    // RepeatInteger    -> value
    // RepeatEnumerated -> index | value return value at index if cast-able to integer, otherwise return index ******
    // RepeatDay        -> value
    virtual long value() const = 0;

    // Depending on the kind of repeat the returned can be value or *current* index
    // RepeatDate       -> value
    // RepeatDateTime   -> value
    // RepeatDateList   -> value
    // RepeatString     -> index  ( will always return an index)
    // RepeatInteger    -> value
    // RepeatEnumerated -> index  ( will always return an index)
    // RepeatDay        -> value
    virtual long index_or_value() const = 0;
    virtual void increment()            = 0;

    // returns a value with in the range start/end
    // Hence at Repeat expiration will return value associated with end()
    virtual long last_valid_value() const = 0;
    virtual long last_valid_value_minus(int val) const { return last_valid_value() - val; }
    virtual long last_valid_value_plus(int val) const { return last_valid_value() + val; }

    virtual RepeatBase* clone() const                    = 0;
    virtual bool compare(RepeatBase*) const              = 0;
    virtual bool valid() const                           = 0;
    virtual void setToLastValue()                        = 0;
    virtual std::string valueAsString() const            = 0; // uses last_valid_value
    virtual std::string value_as_string(int index) const = 0; // used in test only
    virtual std::string next_value_as_string() const     = 0;
    virtual std::string prev_value_as_string() const     = 0;
    virtual void reset()                                 = 0;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// The value is either a plain value, which becomes the current value, or one or more options, each followed by
    /// its argument and applied together: `--begin <v>`, `--end <v>`, `--step <v>` and `--current <v>`. The values
    /// and options accepted depend on the kind of Repeat, as described by each override. A refused change leaves the
    /// Repeat unchanged.
    ///
    /// @param value the plain value or the options, e.g. "20260115" or "--begin 20260101 --end 20261231"
    /// @throws std::runtime_error when the value is refused
    ///
    virtual void change(const std::string& value) = 0;

    ///
    /// @brief Changes the current value, checking it against the Repeat.
    ///
    /// @param value the new current value as a number (a date as yyyymmdd, an instant as seconds since the epoch, an
    ///        integer) or, for a Repeat over a list, the index of the new current member
    /// @throws std::runtime_error when the value lies outside the range or off the step grid, or the index is invalid
    ///
    virtual void changeValue(long value) = 0;

    ///
    /// @brief Sets the current value, given as for changeValue(), without any check.
    ///
    /// The value can lie past the last value, as after the increment() that completes the Repeat, and is restored as
    /// is from checkpoints and synchronisations.
    ///
    /// @param value the new current value, or index
    ///
    virtual void set_value(long value) = 0;

    ///
    /// @brief Checks that the Repeat is consistent, as required of the definitions given by users.
    ///
    /// The Repeats restored from a checkpoint, or received by a synchronisation, are never checked.
    ///
    /// @throws std::runtime_error describing the inconsistency
    ///
    virtual void validate() const {}

    std::string toString() const;
    virtual std::string dump() const = 0;

    unsigned int state_change_no() const { return state_change_no_; }

    /// Simulator functions:
    virtual bool isInfinite() const = 0;

    virtual bool is_repeat_day() const { return false; }

    virtual bool isDate() const { return false; }
    virtual bool isDateTime() const { return false; }
    virtual bool isDateList() const { return false; }
    virtual bool isDateTimeList() const { return false; }
    virtual bool isInteger() const { return false; }
    virtual bool isEnumerated() const { return false; }
    virtual bool isString() const { return false; }
    virtual bool isDay() const { return false; }

protected:
    void incr_state_change_no();

    mutable Variable var_; // *not* persisted
    std::string name_;
    unsigned int state_change_no_{0}; // *not* persisted, only used on server side

private:
    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar);
};

///
/// The date has no meaning in a physical sense, only used as a for loop over dates
class RepeatDate final : public RepeatBase {
public:
    RepeatDate(const std::string& variable, int start, int end, int delta = 1 /* always in days*/);
    RepeatDate() = default;

    void gen_variables(std::vector<Variable>& vec) const override;
    const Variable& find_gen_variable(const std::string& name) const override;
    void update_repeat_genvar() const override;

    int start() const override { return start_; }
    int end() const override { return end_; }
    int step() const override { return delta_; }
    long value() const override { return value_; }
    long index_or_value() const override { return value_; }
    long last_valid_value() const override;
    long last_valid_value_minus(int value) const override;
    long last_valid_value_plus(int value) const override;

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override;

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current date formatted as a yyyymmdd string.
    ///
    std::string current_value() const override { return std::to_string(value_); }

    void delta(int d) { delta_ = d; }
    int delta() const { return delta_; }
    bool operator==(const RepeatDate& rhs) const;
    bool operator<(const RepeatDate& rhs) const { return name() < rhs.name(); }

    RepeatDate* clone() const override { return new RepeatDate(name_, start_, end_, delta_, value_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return (delta_ > 0) ? (value_ <= end_) : (value_ >= end_); }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;

    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Without `--current`, the current value is moved into the new range and onto its step grid, towards the begin;
    /// a completed Repeat stays completed, unless the new range continues it.
    ///
    /// @param value either a plain date (yyyymmdd), which becomes the current value, or one or more of the options
    ///        `--begin <yyyymmdd>`, `--end <yyyymmdd>`, `--step <days>` and `--current <yyyymmdd>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is a date, as yyyymmdd.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is a date, as yyyymmdd.
    void set_value(long value) override;

    std::string dump() const override;
    bool isDate() const override { return true; }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    long valid_value(long value) const;

    RepeatDate(const std::string& name, int start, int end, int delta, long value)
        : RepeatBase(name),
          start_(start),
          end_(end),
          delta_(delta),
          value_(value) {}

    void update_repeat_genvar_value() const;

private:
    int start_{0};
    int end_{0};
    int delta_{0};
    long value_{0};

    mutable Variable yyyy_;   // *not* persisted
    mutable Variable mm_;     // *not* persisted
    mutable Variable dom_;    // *not* persisted
    mutable Variable dow_;    // *not* persisted
    mutable Variable julian_; // *not* persisted

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

class RepeatDateTime final : public RepeatBase {
public:
    RepeatDateTime(const std::string& variable,
                   const std::string& start,
                   const std::string& end,
                   const std::string& delta = "24:00:00");

    ///
    /// @brief Creates a repeat over the instants from a start to an end, by a step; each one is cut to whole seconds.
    ///
    /// @param[in] variable The name of the repeat.
    /// @param[in] start The first value.
    /// @param[in] end The limit of the values: not before the start for a positive step, not after it for a negative
    /// one.
    /// @param[in] delta The step, which cannot be zero.
    /// @throws std::runtime_error when an argument is not valid, or when the start, the end, the step, or the value one
    /// step after the end cannot be saved.
    ///
    RepeatDateTime(const std::string& variable, ecf::Instant start, ecf::Instant end, ecf::Duration delta);

    RepeatDateTime() = default;

    void gen_variables(std::vector<Variable>& vec) const override;
    const Variable& find_gen_variable(const std::string& name) const override;
    void update_repeat_genvar() const override;

    const ecf::Instant& start_instant() const { return start_; }
    const ecf::Instant& end_instant() const { return end_; }
    const ecf::Duration& step_duration() const { return delta_; }
    const ecf::Instant& value_instant() const { return value_; }

    int start() const override { return ecf::repeat::to_seconds(start_); }
    int end() const override { return ecf::repeat::to_seconds(end_); }
    int step() const override { return delta_.total_seconds(); }
    long value() const override { return ecf::repeat::to_seconds(value_); }
    long index_or_value() const override { return ecf::repeat::to_seconds(value_); }
    long last_valid_value() const override;
    long last_valid_value_minus(int value) const override;
    long last_valid_value_plus(int value) const override;

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override { return (value() - start()) / step(); }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current value formatted as a yyyymmddTHHMMSS string.
    ///
    std::string current_value() const override { return ecf::repeat::format(value_); }

    void delta(const ecf::Duration& d) { delta_ = ecf::repeat::whole_seconds(d); }
    bool operator==(const RepeatDateTime& rhs) const;
    bool operator<(const RepeatDateTime& rhs) const { return name() < rhs.name(); }

    RepeatDateTime* clone() const override { return new RepeatDateTime(name_, start_, end_, delta_, value_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override {
        return (delta_ > ecf::Duration::of_seconds(0)) ? (value_ <= end_) : (value_ >= end_);
    }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;

    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Without `--current`, the current value is moved into the new range and onto its step grid, towards the begin;
    /// a completed Repeat stays completed, unless the new range continues it.
    ///
    /// @param value either a plain instant (yyyymmddTHHMMSS), which becomes the current value, or one or more of
    ///        the options `--begin <yyyymmddTHHMMSS>`, `--end <yyyymmddTHHMMSS>`, `--step <H[:MM[:SS]]>` and
    ///        `--current <yyyymmddTHHMMSS>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is an instant, as seconds since the epoch.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is an instant, as seconds since the epoch.
    void set_value(long value) override;

    std::string dump() const override;
    bool isDateTime() const override { return true; }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    ecf::Instant valid_value(const ecf::Instant& value) const;

    RepeatDateTime(const std::string& name,
                   ecf::Instant start,
                   ecf::Instant end,
                   ecf::Duration delta,
                   ecf::Instant value)
        : RepeatBase(name),
          start_(start),
          end_(end),
          delta_(delta),
          value_(value) {}

    void update_repeat_genvar_value() const;

private:
    ecf::Instant start_{ecf::repeat::from_seconds(0)};
    ecf::Instant end_{ecf::repeat::from_seconds(0)};
    ecf::Duration delta_;
    ecf::Instant value_{ecf::repeat::from_seconds(0)};

    // *not* persisted
    mutable VariableMap generated_{
        // clang-format off
        // Date
        Variable::new_variable(name_ + "_DATE", "<invalid>"),
        // Date Components
        Variable::new_variable(name_ + "_YYYY", "<invalid>"),
        Variable::new_variable(name_ + "_MM", "<invalid>"),
        Variable::new_variable(name_ + "_DD", "<invalid>"),
        Variable::new_variable(name_ + "_JULIAN", "<invalid>"),
        // Time
        Variable::new_variable(name_ + "_TIME", "<invalid>"),
        // Time Components4
        Variable::new_variable(name_ + "_HOURS", "<invalid>"),
        Variable::new_variable(name_ + "_MINUTES", "<invalid>"),
        Variable::new_variable(name_ + "_SECONDS", "<invalid>")
        // clang-format on
    };

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

class RepeatDateList final : public RepeatBase {
public:
    RepeatDateList(const std::string& variable, const std::vector<int>&); // will throw for empty list
    RepeatDateList() = default;

    void gen_variables(std::vector<Variable>& vec) const override;
    const Variable& find_gen_variable(const std::string& name) const override;
    void update_repeat_genvar() const override;

    bool operator==(const RepeatDateList& rhs) const;
    bool operator<(const RepeatDateList& rhs) const { return name() < rhs.name(); }

    int start() const override;
    int end() const override;
    int step() const override { return 1; }
    long value() const override; // return value at index   otherwise return 0
    long value_at(size_t i) const {
        assert(i < list_.size());
        return list_[i];
    }
    long index_or_value() const override { return currentIndex_; }
    long last_valid_value() const override;
    long last_valid_value_minus(int value) const override;
    long last_valid_value_plus(int value) const override;

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override { return currentIndex_; }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current value formatted as a yyyymmdd string, or "" if out of bounds.
    ///
    std::string current_value() const override {
        return currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())
                   ? std::to_string(list_[currentIndex_])
                   : "";
    }

    RepeatBase* clone() const override { return new RepeatDateList(name_, list_, currentIndex_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())); }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;

    const std::vector<int>& values() const { return list_; }

    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Only the current value can change: the options `--begin`, `--end` and `--step` do not apply to a list, and
    /// are refused.
    ///
    /// @param value either a date of the list (yyyymmdd), or the option `--current <yyyymmdd>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is the index of a date of the list.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is the index of a date of the list.
    void set_value(long value) override;
    std::string dump() const override;
    bool isDateList() const override { return true; }
    int indexNum() const { return static_cast<int>(list_.size()); }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    RepeatDateList(const std::string& variable, const std::vector<int>& l, int index)
        : RepeatBase(variable),
          currentIndex_(index),
          list_(l) {}

    void update_repeat_genvar_value() const;

private:
    int currentIndex_{0};
    std::vector<int> list_;

    mutable Variable yyyy_;   // *not* persisted
    mutable Variable mm_;     // *not* persisted
    mutable Variable dom_;    // *not* persisted
    mutable Variable dow_;    // *not* persisted
    mutable Variable julian_; // *not* persisted

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

class RepeatDateTimeList final : public RepeatBase {
public:
    ///
    /// @brief Creates a repeat over a list of instants, each one cut to whole seconds.
    ///
    /// @param[in] variable The name of the repeat.
    /// @param[in] list The values, in the order in which they are used.
    /// @throws std::runtime_error when the name is not valid, the list is empty, or a value is not valid or cannot be
    /// saved.
    ///
    RepeatDateTimeList(const std::string& variable, const std::vector<ecf::Instant>& list);

    RepeatDateTimeList() = default;

    void gen_variables(std::vector<Variable>& vec) const override;
    const Variable& find_gen_variable(const std::string& name) const override;
    void update_repeat_genvar() const override;

    bool operator==(const RepeatDateTimeList& rhs) const;
    bool operator<(const RepeatDateTimeList& rhs) const { return name() < rhs.name(); }

    int start() const override;
    int end() const override;
    int step() const override { return 1; }
    long value() const override;
    long index_or_value() const override { return currentIndex_; }
    long last_valid_value() const override;
    long last_valid_value_minus(int value) const override;
    long last_valid_value_plus(int value) const override;

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override { return currentIndex_; }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current value formatted as a yyyymmddTHHMMSS string, or "" if out of bounds.
    ///
    std::string current_value() const override {
        return currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())
                   ? ecf::repeat::format(list_[currentIndex_])
                   : "";
    }

    RepeatBase* clone() const override { return new RepeatDateTimeList(name_, list_, currentIndex_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(list_.size())); }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;

    const std::vector<ecf::Instant>& values() const { return list_; }

    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Only the current value can change: the options `--begin`, `--end` and `--step` do not apply to a list, and
    /// are refused.
    ///
    /// @param value either an instant of the list (yyyymmddTHHMMSS), or the option `--current <yyyymmddTHHMMSS>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is the index of an instant of the list.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is the index of an instant of the list.
    void set_value(long value) override;
    std::string dump() const override;
    bool isDateTimeList() const override { return true; }
    int indexNum() const { return static_cast<int>(list_.size()); }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    RepeatDateTimeList(const std::string& variable, const std::vector<ecf::Instant>& l, int index)
        : RepeatBase(variable),
          currentIndex_(index),
          list_(l) {}

    void update_repeat_genvar_value() const;

private:
    int currentIndex_{0};
    std::vector<ecf::Instant> list_;

    // *not* persisted
    mutable VariableMap generated_{
        // clang-format off
        Variable::new_variable(name_ + "_DATE", "<invalid>"),
        Variable::new_variable(name_ + "_YYYY", "<invalid>"),
        Variable::new_variable(name_ + "_MM", "<invalid>"),
        Variable::new_variable(name_ + "_DD", "<invalid>"),
        Variable::new_variable(name_ + "_JULIAN", "<invalid>"),
        Variable::new_variable(name_ + "_TIME", "<invalid>"),
        Variable::new_variable(name_ + "_HOURS", "<invalid>"),
        Variable::new_variable(name_ + "_MINUTES", "<invalid>"),
        Variable::new_variable(name_ + "_SECONDS", "<invalid>")
        // clang-format on
    };

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

class RepeatInteger final : public RepeatBase {
public:
    RepeatInteger(const std::string& variable, int start, int end, int delta = 1);
    RepeatInteger();

    ///
    /// @brief Checks that an integer Repeat is consistent: its step is not zero, and its end lies in the direction
    ///        of the step from its start, or equals it.
    ///
    /// @param[in] variable the name of the Repeat
    /// @param[in] start the first value
    /// @param[in] end the last value
    /// @param[in] delta the step
    /// @throws std::runtime_error describing the inconsistency
    ///
    static void validate(const std::string& variable, int start, int end, int delta);

    void validate() const override { validate(name_, start_, end_, delta_); }

    bool operator==(const RepeatInteger& rhs) const;
    bool operator<(const RepeatInteger& rhs) const { return name() < rhs.name(); }

    int start() const override { return start_; }
    int end() const override { return end_; }
    int step() const override { return delta_; }
    long value() const override { return value_; }
    long index_or_value() const override { return value_; }
    long last_valid_value() const override;
    int delta() const { return delta_; }

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// A zero step, which only a checkpoint can restore, keeps the Repeat at the first index.
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override { return delta_ == 0 ? 0 : (value_ - start_) / delta_; }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current value as a decimal string.
    ///
    std::string current_value() const override { return std::to_string(value_); }

    RepeatInteger* clone() const override { return new RepeatInteger(name_, start_, end_, delta_, value_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return (delta_ > 0) ? (value_ <= end_) : (value_ >= end_); }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;
    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Without `--current`, the current value is moved into the new range and onto its step grid, towards the begin;
    /// a completed Repeat stays completed, unless the new range continues it.
    ///
    /// @param value either a plain integer, which becomes the current value, or one or more of the options
    ///        `--begin <integer>`, `--end <integer>`, `--step <integer>` and `--current <integer>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is an integer.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is an integer.
    void set_value(long value) override;
    std::string dump() const override;
    bool isInteger() const override { return true; }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    long valid_value(long value) const;

    RepeatInteger(const std::string& name, int start, int end, int delta, long value)
        : RepeatBase(name),
          start_(start),
          end_(end),
          delta_(delta),
          value_(value) {}

private:
    int start_{0};
    int end_{0};
    int delta_{0};
    long value_{0};

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

// Note:: Difference between RepeatEnumerated and  RepeatString, is that
// RepeatEnumerated::value() will return the value at the index if cast-able to integer,
// whereas RepeatString::value() will always return the index.
class RepeatEnumerated final : public RepeatBase {
public:
    RepeatEnumerated(const std::string& variable, const std::vector<std::string>& theEnums);
    RepeatEnumerated() = default;

    bool operator==(const RepeatEnumerated& rhs) const;
    bool operator<(const RepeatEnumerated& rhs) const { return name() < rhs.name(); }

    int start() const override { return 0; }
    int end() const override;
    int step() const override { return 1; }
    long value() const override; // return value at index if cast-able to integer, otherwise return index
    long index_or_value() const override { return currentIndex_; }
    long last_valid_value() const override;

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override { return currentIndex_; }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current string value, or "" if out of bounds.
    ///
    std::string current_value() const override {
        return currentIndex_ >= 0 && currentIndex_ < static_cast<int>(theEnums_.size()) ? theEnums_[currentIndex_] : "";
    }

    const std::vector<std::string>& values() const { return theEnums_; }

    RepeatBase* clone() const override { return new RepeatEnumerated(name_, theEnums_, currentIndex_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(theEnums_.size())); }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;

    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Only the current value can change: the options `--begin`, `--end` and `--step` do not apply to a list, and
    /// are refused. A value equal to a member selects that member, even when it reads as an option or an index.
    ///
    /// @param value either a member or the index of a member, or the option `--current <member or index>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is the index of a member.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is the index of a member.
    void set_value(long value) override;
    std::string dump() const override;
    bool isEnumerated() const override { return true; }
    int indexNum() const { return static_cast<int>(theEnums_.size()); }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    RepeatEnumerated(const std::string& variable, const std::vector<std::string>& theEnums, int index)
        : RepeatBase(variable),
          currentIndex_(index),
          theEnums_(theEnums) {}

private:
    int currentIndex_{0};
    std::vector<std::string> theEnums_;

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

class RepeatString final : public RepeatBase {
public:
    RepeatString(const std::string& variable, const std::vector<std::string>& theEnums);
    RepeatString() = default;

    bool operator==(const RepeatString& rhs) const;
    bool operator<(const RepeatString& rhs) const { return name() < rhs.name(); }

    int start() const override { return 0; }
    int end() const override;
    int step() const override { return 1; }
    long value() const override { return currentIndex_; }
    long index_or_value() const override { return currentIndex_; }
    long last_valid_value() const override; // returns the index

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the zero-based index into the repeat sequence
    ///
    long current_index() const override { return currentIndex_; }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current string value, or "" if out of bounds.
    ///
    std::string current_value() const override {
        return currentIndex_ >= 0 && currentIndex_ < static_cast<int>(theStrings_.size()) ? theStrings_[currentIndex_]
                                                                                          : "";
    }

    RepeatBase* clone() const override { return new RepeatString(name_, theStrings_, currentIndex_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return (currentIndex_ >= 0 && currentIndex_ < static_cast<int>(theStrings_.size())); }
    std::string valueAsString() const override;
    std::string value_as_string(int index) const override;
    std::string next_value_as_string() const override;
    std::string prev_value_as_string() const override;

    const std::vector<std::string>& values() const { return theStrings_; }

    void setToLastValue() override;
    void reset() override;
    void increment() override;

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Only the current value can change: the options `--begin`, `--end` and `--step` do not apply to a list, and
    /// are refused. A value equal to a member selects that member, even when it reads as an option or an index.
    ///
    /// @param value either a member or the index of a member, or the option `--current <member or index>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    /// @brief See RepeatBase::changeValue(); the value is the index of a member.
    void changeValue(long value) override;
    /// @brief See RepeatBase::set_value(); the value is the index of a member.
    void set_value(long value) override;
    std::string dump() const override;
    bool isString() const override { return true; }
    int indexNum() const { return static_cast<int>(theStrings_.size()); }

    /// Simulator functions:
    bool isInfinite() const override { return false; }

private:
    RepeatString(const std::string& variable, const std::vector<std::string>& theEnums, int index)
        : RepeatBase(variable),
          currentIndex_(index),
          theStrings_(theEnums) {}

private:
    int currentIndex_{0};
    std::vector<std::string> theStrings_;

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

/// The current repeat day is not that well-defined or deterministic.
///  **** Currently I have not come across any suites that use an end-date ****
///   o If the suite has defined a real clock
///     then number of repeats is deterministic
///     However if the end-date is less than suite clock this should be reported as error
///   o Currently under the hybrid clock the date is not updated, this raises
///     a whole-lot of issues. (We do not want a separate calendar, just for this).
///   o If there is _no_ suite clock, then we must use the current day
///     now the number of repeats  varies, and if end-date is less than the current
///     day we need to report an error
///  It is not clear what behaviour is required here, hence I will not implement
///  the end-date functionality. Until there is clear requirement is this area.
///  end-date will be treated as a parser error.
///  The minimum deterministic functionality here is to implement the infinite
///  repeat that has no end date
///
/// RepeatDay do not really have a name: However we need maintain invariant that all NON-empty repeats
/// have a name. Hence, the name will be as day
/// Note: this applies to the clone as well
class RepeatDay final : public RepeatBase {
public:
    RepeatDay()
        : RepeatBase("day") {}

    // Enable implicit conversion from integer
    RepeatDay(int step)
        : RepeatBase("day"),
          step_(step) {}

    bool operator==(const RepeatDay& rhs) const;
    bool operator<(const RepeatDay& rhs) const { return step_ < rhs.step(); }

    int start() const override { return 0; }
    int end() const override { return 0; }
    int step() const override { return step_; }
    void increment() override { /* do nothing */ }
    long value() const override { return step_; }
    long index_or_value() const override { return step_; }
    long last_valid_value() const override { return step_; }

    ///
    /// @brief Retrieve the current index
    ///
    /// For RepeatDay the index is not really meaningful, but we return the step value for consistency with other Repeat
    /// types.
    ///
    /// @return the current index
    ///
    long current_index() const override { return step_; }

    ///
    /// @brief Retrieve the current value
    ///
    /// For RepeatDay the value is not really meaningful, but we return the step value as a string for consistency with
    /// other Repeat types.
    ///
    /// @return the current value as a decimal string.
    ///
    std::string current_value() const override { return std::to_string(step_); }

    RepeatBase* clone() const override { return new RepeatDay(step_, valid_); }
    bool compare(RepeatBase*) const override;
    bool valid() const override { return valid_; }
    std::string valueAsString() const override { return std::string{}; }
    std::string value_as_string(int) const override { return std::string{}; }
    std::string next_value_as_string() const override { return std::string{}; }
    std::string prev_value_as_string() const override { return std::string{}; }

    void setToLastValue() override { /* do nothing  ?? */ }
    void reset() override { valid_ = true; }

    ///
    /// @brief Changes the Repeat, as requested by `--alter change repeat`.
    ///
    /// Only the step can change, with the option `--step <days>`; the options `--begin`, `--end` and `--current` do
    /// not apply, and are refused. A plain value is ignored, since a repeat day has no current value.
    ///
    /// @param value the option `--step <days>`
    /// @throws std::runtime_error when the value is refused, leaving the Repeat unchanged
    ///
    void change(const std::string& value) override;
    void changeValue(long /*value*/) override { /* do nothing: no current value */ }
    void set_value(long /*value*/) override { /* do nothing: no current value */ }
    std::string dump() const override;
    bool isDay() const override { return true; }

    /// Simulator functions:
    bool isInfinite() const override { return true; }

    bool is_repeat_day() const override { return true; }

private:
    RepeatDay(int step, bool valid)
        : RepeatBase("day"),
          step_(step),
          valid_(valid) {}

private:
    int step_{1};
    bool valid_{true}; // not persisted since only used in simulator

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

class Repeat {
public:
    Repeat(); // for serialisation

    // Enable implicit conversion to Repeat
    Repeat(const RepeatDate&);
    Repeat(const RepeatDateTime&);
    Repeat(const RepeatDateList&);
    Repeat(const RepeatDateTimeList&);
    Repeat(const RepeatInteger&);
    Repeat(const RepeatEnumerated&);
    Repeat(const RepeatString&);
    Repeat(const RepeatDay&);

    // Enable copy & move semantics
    Repeat(const Repeat&);
    Repeat(Repeat&& rhs);
    Repeat& operator=(Repeat rhs);

    ~Repeat();

    bool operator==(const Repeat& rhs) const;
    bool operator<(const Repeat& rhs) const { return name() < rhs.name(); }

    bool empty() const { return (type_) ? false : true; }
    void clear() { type_.reset(nullptr); }

    const std::string& name() const;

    void gen_variables(std::vector<Variable>& vec) const {
        if (type_) {
            type_->gen_variables(vec);
        }
    }
    const Variable& find_gen_variable(const std::string& name) const {
        return (type_) ? type_->find_gen_variable(name) : Variable::EMPTY();
    }
    void update_repeat_genvar() const {
        if (type_) {
            type_->update_repeat_genvar();
        }
    }

    int start() const { return (type_) ? type_->start() : 0; }
    int end() const { return (type_) ? type_->end() : 0; }
    int step() const { return (type_) ? type_->step() : 0; }
    long value() const { return (type_) ? type_->value() : 0; }
    long index_or_value() const { return (type_) ? type_->index_or_value() : 0; }
    long last_valid_value() const { return (type_) ? type_->last_valid_value() : 0; }
    long last_valid_value_minus(int val) const { return (type_) ? type_->last_valid_value_minus(val) : -val; }
    long last_valid_value_plus(int val) const { return (type_) ? type_->last_valid_value_plus(val) : val; }

    ///
    /// @brief Retrieve the current zero-based index
    ///
    /// @return the current index, or 0 if not holding a specific Repeat type.
    ///
    long current_index() const { return (type_) ? type_->current_index() : 0; }

    ///
    /// @brief Retrieve the current value
    ///
    /// @return the current string value, or "" if not holding a specific Repeat type.
    ///
    std::string current_value() const { return (type_) ? type_->current_value() : std::string{}; }

    bool valid() const { return (type_) ? type_->valid() : false; }
    void setToLastValue() {
        if (type_) {
            type_->setToLastValue();
        }
    }
    std::string valueAsString() const { return (type_) ? type_->valueAsString() : std::string{}; }
    std::string value_as_string(int index) const { return (type_) ? type_->value_as_string(index) : std::string{}; }
    std::string next_value_as_string() const { return (type_) ? type_->next_value_as_string() : std::string{}; }
    std::string prev_value_as_string() const { return (type_) ? type_->prev_value_as_string() : std::string{}; }

    void reset() {
        if (type_) {
            type_->reset();
        }
    }
    void increment() {
        if (type_) {
            type_->increment();
        }
    }
    /// @brief See RepeatBase::change(); the value can hold several options.
    void change(const std::string& value) {
        if (type_) {
            type_->change(value);
        }
    }
    /// @brief See RepeatBase::changeValue().
    void changeValue(long value) {
        if (type_) {
            type_->changeValue(value);
        }
    }
    /// @brief See RepeatBase::set_value().
    void set_value(long value) {
        if (type_) {
            type_->set_value(value);
        }
    }
    std::string toString() const { return (type_) ? type_->toString() : std::string{}; }

    ///
    /// @brief Checks that the Repeat is consistent, as required of the definitions given by users.
    ///
    /// @throws std::runtime_error describing the inconsistency
    ///
    void validate() const {
        if (type_) {
            type_->validate();
        }
    }
    std::string dump() const { return (type_) ? type_->dump() : std::string{}; } // additional state
    unsigned int state_change_no() const { return (type_) ? type_->state_change_no() : 0; }

    /// simulator functions:
    bool isInfinite() const { return (type_) ? type_->isInfinite() : false; }

    // Allows Repeat's to be returned by reference
    static const Repeat& EMPTY();

    bool is_repeat_day() const { return (type_) ? type_->is_repeat_day() : false; }

    /// Expose base for the GUI only, use with caution
    RepeatBase* repeatBase() { return type_.get(); }
    const RepeatBase* repeatBase() const { return type_.get(); }

    template <typename T>
    const T& as() const {
        return dynamic_cast<const T&>(*repeatBase());
    }

private:
    std::unique_ptr<RepeatBase> type_;

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const version);
};

namespace ecf {

namespace repeat {
template <typename Result, typename RepeatType>
inline std::optional<Result> current_value_of(const RepeatType& repeat) {
    //
    // This primary template is intentionally reached for combinations where the
    // Result type does not match the native type of RepeatType — for example,
    // current_value_of<std::string>(const RepeatDate&) has no specialisation and
    // should return nullopt silently (RepeatDate yields int, not string).
    //
    // If RepeatType is a completely unknown type (e.g. a new RepeatBase subtype with no
    // specialisations at all), that is a programming error caught here at compile time.
    //
    static_assert(
        ecf::is_one_of_v<RepeatType,
                         RepeatDate,
                         RepeatDateTime,
                         RepeatDateList,
                         RepeatDateTimeList,
                         RepeatInteger,
                         RepeatEnumerated,
                         RepeatString,
                         RepeatDay>,
        "current_value_of: RepeatType is an unknown Repeat subtype. "
        "Add explicit specialisation of current_value_of<int/std::string>(const RepeatType&) in RepeatAttr.hpp.");
    return std::nullopt;
}

template <>
inline std::optional<int> current_value_of(const RepeatDate& repeat) {
    return repeat.value();
}

template <>
inline std::optional<int> current_value_of(const RepeatDateList& repeat) {
    return repeat.value();
}

template <>
inline std::optional<std::string> current_value_of(const RepeatDateTime& repeat) {
    return repeat.current_value();
}

template <>
inline std::optional<std::string> current_value_of(const RepeatDateTimeList& repeat) {
    return repeat.current_value();
}

template <>
inline std::optional<int> current_value_of(const RepeatInteger& repeat) {
    return repeat.value();
}

template <>
inline std::optional<std::string> current_value_of(const RepeatEnumerated& repeat) {
    return repeat.current_value();
}

template <>
inline std::optional<std::string> current_value_of(const RepeatString& repeat) {
    return repeat.current_value();
}

template <>
inline std::optional<int> current_value_of(const RepeatDay& repeat) {
    return repeat.value();
}

template <typename Result>
inline std::optional<Result> current_value_as(const RepeatBase& base) {
    if (base.isDate()) {
        auto& repeat = static_cast<const RepeatDate&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isDateTime()) {
        auto& repeat = static_cast<const RepeatDateTime&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isDateList()) {
        auto& repeat = static_cast<const RepeatDateList&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isDateTimeList()) {
        auto& repeat = static_cast<const RepeatDateTimeList&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isInteger()) {
        auto& repeat = static_cast<const RepeatInteger&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isEnumerated()) {
        auto& repeat = static_cast<const RepeatEnumerated&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isString()) {
        auto& repeat = static_cast<const RepeatString&>(base);
        return current_value_of<Result>(repeat);
    }
    else if (base.isDay()) {
        auto& repeat = static_cast<const RepeatDay&>(base);
        return current_value_of<Result>(repeat);
    }
    else {
        return std::nullopt;
    }
}

template <typename T>
std::optional<T> current_value_as(const Repeat& repeat) {
    auto base = repeat.repeatBase();
    return (base) ? current_value_as<T>(*base) : std::nullopt;
}

} // namespace repeat

} // namespace ecf
