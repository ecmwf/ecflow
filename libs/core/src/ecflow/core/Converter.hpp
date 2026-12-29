// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <charconv>
#include <ios>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace ecf {

///
/// @brief Exception thrown when a value fails to convert between types via convert_to.
///
/// @see convert_to
///
struct bad_conversion : public std::runtime_error
{
    ///
    /// @brief Constructs from a plain C-string error message.
    ///
    /// @param[in] m Description of the conversion failure.
    ///
    explicit bad_conversion(const char* m)
        : std::runtime_error(m) {}

    ///
    /// @brief Constructs from a std::string error message.
    ///
    /// @param[in] m Description of the conversion failure.
    ///
    explicit bad_conversion(const std::string& m)
        : std::runtime_error(m) {}
};

namespace detail {

///
/// @brief Selects the types that are read and written as numbers: every integral type, except bool and the character
///        types.
///
///
/// @tparam T The type to classify, without a reference or cv-qualifiers.
///
template <typename T>
inline constexpr bool is_integer_v =
    std::is_integral_v<T> && !std::is_same_v<T, bool> && !std::is_same_v<T, char> && !std::is_same_v<T, signed char> &&
    !std::is_same_v<T, unsigned char> && !std::is_same_v<T, wchar_t> && !std::is_same_v<T, char16_t> &&
    !std::is_same_v<T, char32_t>;

///
/// @brief Selects the types that give access to a text: std::string, std::string_view, and C-strings.
///
///
/// @tparam T The type to classify.
///
template <typename T>
inline constexpr bool is_text_v = std::is_convertible_v<const T&, std::string_view>;

///
/// @brief Reports a failed conversion, without the value in the message, as it can be confidential.
///
///
/// @throws bad_conversion always.
///
[[noreturn]] inline void refuse_conversion() {
    throw bad_conversion("bad conversion: the value cannot be represented in the requested type");
}

///
/// @brief Reads an integer from an optional sign followed by decimal digits, and nothing else, whatever the locale.
///
/// The magnitude has to fit the type. A negative value given to an unsigned type wraps around.
///
///
/// @tparam To The integer type to read; any other type does not compile.
/// @param[in] text The text to read, as a whole.
/// @return The integer.
/// @throws bad_conversion if the text has any other form, or the magnitude does not fit the type.
///
template <typename To>
To text_to_integer(std::string_view text) {
    static_assert(is_integer_v<To>, "Only the conversions to std::string and to an integer are available");

    using Magnitude = std::make_unsigned_t<To>;

    const bool negative = !text.empty() && text.front() == '-';
    if (negative || (!text.empty() && text.front() == '+')) {
        text.remove_prefix(1);
    }

    // No further sign is accepted, as the type is unsigned
    Magnitude magnitude    = 0;
    const char* const last = text.data() + text.size();
    const auto [end, ec]   = std::from_chars(text.data(), last, magnitude);
    if (ec != std::errc{} || end != last) {
        refuse_conversion();
    }

    if constexpr (std::is_signed_v<To>) {
        // The lowest value has a magnitude one above that of the highest value
        const auto highest = static_cast<Magnitude>(std::numeric_limits<To>::max());
        if (magnitude > highest && !(negative && magnitude - 1 == highest)) {
            refuse_conversion();
        }
    }
    return static_cast<To>(negative ? Magnitude{0} - magnitude : magnitude);
}

///
/// @brief Writes a value as text.
///
///
/// @tparam From The type of the value: a text, a char, an integer, or a class with a stream insertion operator. Any
///         other arithmetic type does not compile.
/// @param[in] v The value to write; a C-string must not be null.
/// @return A copy of a text; the character itself for a char; the decimal digits of an integer, whatever the locale; or
///         what the stream insertion operator of a class writes.
/// @throws bad_conversion if the stream insertion operator sets the stream to a failed state, or throws
///         std::ios_base::failure; any other exception of the operator is propagated.
///
template <typename From>
std::string to_text(const From& v) {
    if constexpr (is_text_v<From>) {
        return std::string{std::string_view{v}};
    }
    else if constexpr (std::is_same_v<From, char>) {
        return std::string(1, v);
    }
    else if constexpr (is_integer_v<From>) {
        return std::to_string(v);
    }
    else {
        static_assert(!std::is_arithmetic_v<From>, "The conversion from this arithmetic type is not available");
        std::ostringstream stream;
        try {
            stream << v;
        }
        catch (const std::ios_base::failure&) {
            refuse_conversion();
        }
        if (!stream) {
            refuse_conversion();
        }
        return stream.str();
    }
}

///
/// @brief Defines how convert_to converts a value, by default through text: as given by the source, or written from it.
///
/// This is the customisation point of convert_to: a specialisation provides the conversion between two other types.
///
///
/// @tparam From The source type, as deduced by convert_to: T for an rvalue, and T& or const T& for an lvalue.
/// @tparam To The target type.
///
template <typename From, typename To>
struct converter_traits
{
    ///
    /// @brief Converts a value.
    ///
    ///
    /// @param[in] v The value to convert.
    /// @return The converted value.
    /// @throws bad_conversion if the value cannot be converted.
    ///
    static To convert(const std::remove_reference_t<From>& v) {
        using Value = std::decay_t<decltype(v)>; // A pointer to constant characters, for any array of characters
        if constexpr (std::is_same_v<To, std::string>) {
            return to_text<Value>(v);
        }
        else if constexpr (is_text_v<Value>) {
            return text_to_integer<To>(v);
        }
        else {
            return text_to_integer<To>(to_text<Value>(v));
        }
    }
};

} // namespace detail

///
/// @brief Converts a value of type @p From to a value of type @p To.
///
/// The conversions available are:
///  - to std::string, from a text, a char, an integer, or any class with a stream insertion operator;
///  - to an integer, from any of these.
///
/// An integer is read from an optional sign and decimal digits, and nothing else, whatever the locale. A negative value
/// converted to an unsigned type wraps around. The conversions of bool and of the floating-point types do not compile.
///
/// A specialisation of detail::converter_traits provides any other conversion. Its first argument is @p From as
/// deduced: T for an rvalue, and T& or const T& for an lvalue.
///
/// @tparam To    The target type to convert to.
/// @tparam From  The source type to convert from.
/// @param[in] v  The value to convert.
/// @return The value of @p v converted to type @p To.
/// @throws bad_conversion if @p v cannot be converted to @p To.
///
template <typename To, typename From>
inline auto convert_to(From&& v) {
    return detail::converter_traits<From, To>::convert(std::forward<From>(v));
}

} // namespace ecf
