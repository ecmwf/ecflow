// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <limits>
#include <locale>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ecflow/core/Converter.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

///
/// These tests fix the behaviour of every conversion that ecFlow requests from ecf::convert_to, independently of the
/// implementation behind it:
///
///  - text to short, int, long and long long, and to the corresponding unsigned types;
///  - a single character to int;
///  - unsigned short, int, long, unsigned int and unsigned long to text.
///
/// The expected values are calculated digit by digit by the functions below, and use neither ecf::convert_to nor the
/// conversions of the standard library. The source is given as an rvalue, as an lvalue and as a constant lvalue,
/// because the converter can select a different implementation for each of them.
///

namespace {

using namespace std::string_literals;

///
/// @brief Writes the decimal digits of a magnitude, with a leading minus sign when requested.
///
/// @param[in] magnitude The magnitude to write.
/// @param[in] negative  Whether the value is negative.
/// @return The expected text.
///
std::string digits_of(unsigned long long magnitude, bool negative = false) {
    std::string text;
    do {
        text.insert(text.begin(), static_cast<char>('0' + magnitude % 10));
        magnitude /= 10;
    } while (magnitude != 0);
    return negative ? "-" + text : text;
}

///
/// @brief Provides the magnitude of an integer, including the lowest value of a signed type.
///
/// @tparam T The integral type.
/// @param[in] value The integer.
/// @return The magnitude.
///
template <typename T>
unsigned long long magnitude_of(T value) {
    const auto wide = static_cast<unsigned long long>(value);
    return value < T{0} ? 0ULL - wide : wide;
}

///
/// @brief Calculates the integer expected from a text.
///
/// The accepted text is an optional sign followed by one or more decimal digits, and nothing else. The magnitude has
/// to fit the type. A negative value given to an unsigned type wraps around.
///
/// @tparam To The integral type.
/// @param[in] text The text.
/// @return The expected value; none when the conversion has to be refused.
///
template <typename To>
std::optional<To> expected_integer(const std::string& text) {
    const bool negative = !text.empty() && text[0] == '-';
    const bool sign     = negative || (!text.empty() && text[0] == '+');

    unsigned long long limit = static_cast<unsigned long long>(std::numeric_limits<To>::max());
    if (std::is_signed_v<To> && negative) {
        ++limit;
    }

    if (text.size() == (sign ? 1U : 0U)) {
        return std::nullopt;
    }

    unsigned long long magnitude = 0;
    for (std::size_t i = sign ? 1 : 0; i != text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return std::nullopt;
        }
        const auto digit = static_cast<unsigned long long>(text[i] - '0');
        if (digit > limit || magnitude > (limit - digit) / 10) {
            return std::nullopt;
        }
        magnitude = magnitude * 10 + digit;
    }
    return static_cast<To>(negative ? 0ULL - magnitude : magnitude);
}

///
/// @brief Converts a value, reporting a refusal as an empty result.
///
/// Any exception other than ecf::bad_conversion is propagated, and fails the test.
///
/// @tparam To   The target type.
/// @tparam From The source type, including the value category.
/// @param[in] from The value to convert.
/// @return The converted value; none when the conversion was refused.
///
template <typename To, typename From>
std::optional<To> converted(From&& from) {
    static_assert(std::is_same_v<decltype(ecf::convert_to<To>(std::forward<From>(from))), To>);
    try {
        return ecf::convert_to<To>(std::forward<From>(from));
    }
    catch (const ecf::bad_conversion&) {
        return std::nullopt;
    }
}

///
/// @brief Converts a value given as a constant lvalue, as an lvalue and as an rvalue.
///
/// @tparam To   The target type.
/// @tparam From The source type.
/// @param[in] from The value to convert.
/// @return The three results, in that order.
///
template <typename To, typename From>
std::array<std::optional<To>, 3> converted_in_all_forms(From from) {
    const From constant = from;
    auto from_constant  = converted<To>(constant);
    auto from_lvalue    = converted<To>(from);
    auto from_rvalue    = converted<To>(std::move(from));
    return {from_constant, from_lvalue, from_rvalue};
}

///
/// @brief Shows a text in a message, with the characters that cannot be printed as numbers.
///
///
/// @param[in] text The text.
/// @return The text in quotes, with each character outside of printable ASCII as a backslash and its decimal code.
///
std::string shown(const std::string& text) {
    std::string out = "'";
    for (const char c : text) {
        if (c >= ' ' && c <= '~') {
            out += c;
        }
        else {
            out += "\\" + digits_of(static_cast<unsigned char>(c));
        }
    }
    return out + "'";
}

///
/// @brief Checks the conversion of a text to an integral type, against the calculated value.
///
/// @tparam To The integral type.
/// @param[in] text The text.
///
template <typename To>
void check_integer(const std::string& text) {
    const auto expected = expected_integer<To>(text);
    for (const auto& actual : converted_in_all_forms<To>(text)) {
        // Only the first mismatch is reported, since there are too many conversions to log each of them
        if (actual != expected) {
            BOOST_FAIL("Converting " << shown(text) << " to " << typeid(To).name() << ": expected "
                                     << (expected ? digits_of(magnitude_of(*expected), *expected < To{0}) : "refusal")
                                     << ", found "
                                     << (actual ? digits_of(magnitude_of(*actual), *actual < To{0}) : "refusal"));
        }
    }
}

///
/// @brief Checks the conversion of an integer to text, and of that text back to the integer.
///
/// @tparam From The integral type.
/// @param[in] value The integer.
///
template <typename From>
void check_text_of(From value) {
    const auto expected = digits_of(magnitude_of(value), value < From{0});
    for (const auto& actual : converted_in_all_forms<std::string>(value)) {
        if (actual != expected) {
            BOOST_FAIL("Converting " << expected << " of type " << typeid(From).name() << " to text: found "
                                     << (actual ? shown(*actual) : "refusal"));
        }
    }
    if (converted<From>(expected) != value) {
        BOOST_FAIL("Converting " << expected << " to type " << typeid(From).name() << " and back changes the value");
    }
}

///
/// @brief Provides the magnitudes around which an integral conversion can go wrong.
///
/// @return Each power of 2 and of 10 that fits 64 bits, with its neighbours at a distance of up to 2.
///
std::set<unsigned long long> critical_magnitudes() {
    std::set<unsigned long long> magnitudes;
    auto add = [&magnitudes](unsigned long long centre) {
        for (unsigned long long offset = 0; offset != 5; ++offset) {
            magnitudes.insert(centre - 2 + offset); // Wraps around at both ends, which is also of interest
        }
    };
    for (unsigned bit = 0; bit != 64; ++bit) {
        add(1ULL << bit);
    }
    unsigned long long power = 1;
    for (int exponent = 0; exponent != 20; ++exponent) {
        add(power);
        power *= 10;
    }
    return magnitudes;
}

///
/// @brief Groups the digits by thousands, separated by a comma, for a locale that changes how a stream writes an
///        integer.
///
struct GroupedDigits : std::numpunct<char>
{
protected:
    ///
    /// @brief Provides the separator of the groups.
    ///
    ///
    /// @return A comma.
    ///
    char do_thousands_sep() const override { return ','; }

    ///
    /// @brief Provides the size of the groups.
    ///
    ///
    /// @return A single size of 3 digits, which applies to every group.
    ///
    std::string do_grouping() const override { return "\3"; }
};

///
/// @brief Selects the global C++ locale, and restores the former one on destruction.
///
class WithGlobalLocale {
public:
    ///
    /// @brief Selects the locale.
    ///
    ///
    /// @param[in] selected The locale used by every stream created while this object exists.
    ///
    explicit WithGlobalLocale(const std::locale& selected)
        : former_{std::locale::global(selected)} {}

    ///
    /// @brief Restores the locale that was selected before.
    ///
    ~WithGlobalLocale() { std::locale::global(former_); }

    WithGlobalLocale(const WithGlobalLocale&)            = delete;
    WithGlobalLocale& operator=(const WithGlobalLocale&) = delete;

private:
    std::locale former_; ///< The global locale on construction
};

///
/// @brief Calls a function once for each of the given types.
///
///
/// @tparam Types The types; each of them has a default value.
/// @tparam Function The type of the function, usually a generic lambda.
/// @param[in] function The function, called with a default value of each type, from which it deduces the type.
///
template <typename... Types, typename Function>
void for_each_type(Function function) {
    (function(Types{}), ...);
}

///
/// @brief Calls a function once for each integral type to which the conversion of a text is tested.
///
///
/// @tparam Function The type of the function, usually a generic lambda.
/// @param[in] function The function, called with a default value of each type, from which it deduces the type.
///
template <typename Function>
void for_each_type_from_text(Function function) {
    for_each_type<short, unsigned short, int, unsigned int, long, unsigned long, long long, unsigned long long>(
        function);
}

///
/// @brief Calls a function once for each integral type that ecFlow converts to text.
///
///
/// @tparam Function The type of the function, usually a generic lambda.
/// @param[in] function The function, called with a default value of each type, from which it deduces the type.
///
template <typename Function>
void for_each_type_to_text(Function function) {
    for_each_type<unsigned short, int, unsigned int, long, unsigned long>(function);
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_ConverterCasts)

///
/// @brief Verifies the functions that calculate the expected values, on which the other tests rely.
///
BOOST_AUTO_TEST_CASE(expected_values_are_calculated_correctly) {
    ECF_NAME_THIS_TEST();

    // A few values written by hand, to verify the functions on which the other tests rely

    BOOST_CHECK_EQUAL(digits_of(0), "0");
    BOOST_CHECK_EQUAL(digits_of(magnitude_of(std::numeric_limits<int>::min()), true), "-2147483648");
    BOOST_CHECK_EQUAL(digits_of(std::numeric_limits<unsigned long long>::max()), "18446744073709551615");

    BOOST_CHECK(expected_integer<int>("+5") == 5);
    BOOST_CHECK(expected_integer<int>("2147483647") == 2147483647);
    BOOST_CHECK(!expected_integer<int>("2147483648"));
    BOOST_CHECK(expected_integer<int>("-2147483648") == std::numeric_limits<int>::min());
    BOOST_CHECK(!expected_integer<int>("-2147483649"));
    BOOST_CHECK(expected_integer<unsigned int>("-1") == 4294967295U);
    BOOST_CHECK(expected_integer<unsigned short>("-65535") == 1);
    BOOST_CHECK(!expected_integer<unsigned short>("-65536"));
    BOOST_CHECK(!expected_integer<unsigned long long>("18446744073709551616"));
    BOOST_CHECK(!expected_integer<int>(""));
    BOOST_CHECK(!expected_integer<int>("-"));
    BOOST_CHECK(!expected_integer<int>("5 "));
}

///
/// @brief Verifies the conversion to each integral type of every text of up to 3 characters, taken from the digits, the
///        signs, and the characters most likely to be accepted by mistake.
///
BOOST_AUTO_TEST_CASE(can_convert_every_short_text_to_integer) {
    ECF_NAME_THIS_TEST();

    for_each_type_from_text([](auto type) {
        using To = decltype(type);

        // Every text of up to 3 characters made of digits, signs, and the characters most likely to be accepted by
        // mistake
        const std::string alphabet = "019+- .,xe\t\0"s;

        std::vector<std::string> texts{""};
        for (std::size_t first = 0, length = 0; length <= 3; ++length) {
            const auto last = texts.size();
            for (std::size_t i = first; i != last; ++i) {
                const auto text = texts[i];
                check_integer<To>(text);
                if (length != 3) {
                    for (const char c : alphabet) {
                        texts.push_back(text + c);
                    }
                }
            }
            first = last;
        }
        BOOST_CHECK_EQUAL(texts.size(), 1U + 12U + 144U + 1728U);
    });
}

///
/// @brief Verifies that no character other than a digit or a leading sign is accepted, whatever its position in the
///        text.
///
BOOST_AUTO_TEST_CASE(can_convert_text_with_any_character_to_integer) {
    ECF_NAME_THIS_TEST();

    for_each_type_from_text([](auto type) {
        using To = decltype(type);

        for (int code = 0; code != 256; ++code) {
            const std::string c(1, static_cast<char>(code));
            for (const auto& text : {c, c + "7", "7" + c, "7" + c + "7", "-" + c + "7"}) {
                check_integer<To>(text);
            }
        }
    });
}

///
/// @brief Verifies the conversion to each integral type around its limits, with signs, leading zeros and trailing
///        characters, and that a magnitude beyond 64 bits is refused.
///
BOOST_AUTO_TEST_CASE(can_convert_text_around_the_limits_to_integer) {
    ECF_NAME_THIS_TEST();

    for_each_type_from_text([](auto type) {
        using To = decltype(type);

        for (const auto magnitude : critical_magnitudes()) {
            const auto digits = digits_of(magnitude);
            for (const auto& sign : {""s, "+"s, "-"s}) {
                check_integer<To>(sign + digits);
                check_integer<To>(sign + "000" + digits);
                check_integer<To>(sign + std::string(400, '0') + digits);
                check_integer<To>(sign + digits + "0");
                check_integer<To>(sign + digits + " ");
            }
        }

        // Beyond 64 bits
        for (const auto& text : {"18446744073709551616"s, "18446744073709551617"s, "99999999999999999999"s}) {
            BOOST_CHECK(!converted<To>(text));
            BOOST_CHECK(!converted<To>("-" + text));
        }
        BOOST_CHECK(!converted<To>(std::string(400, '9')));
    });
}

///
/// @brief Verifies every value of the 16-bit types, in both directions, and the refusal of the values beyond their
///        limits.
///
BOOST_AUTO_TEST_CASE(can_convert_every_16_bit_integer_to_and_from_text) {
    ECF_NAME_THIS_TEST();

    // Beyond both limits of the 16-bit types, so that every accepted value and the first refused ones are covered
    for (int value = -70000; value <= 70000; ++value) {
        const auto text = digits_of(magnitude_of(value), value < 0);
        check_integer<short>(text);
        check_integer<unsigned short>(text);
    }

    for (int value = 0; value <= std::numeric_limits<unsigned short>::max(); ++value) {
        check_text_of(static_cast<unsigned short>(value));
    }
}

///
/// @brief Verifies that the text of an integer has the expected digits, and is converted back to the same integer.
///
BOOST_AUTO_TEST_CASE(can_convert_integer_to_text_and_back) {
    ECF_NAME_THIS_TEST();

    for_each_type_to_text([](auto type) {
        using From = decltype(type);

        check_text_of(std::numeric_limits<From>::min());
        check_text_of(std::numeric_limits<From>::max());

        for (const auto magnitude : critical_magnitudes()) {
            if (magnitude <= static_cast<unsigned long long>(std::numeric_limits<From>::max())) {
                const auto value = static_cast<From>(magnitude);
                check_text_of(value);
                if constexpr (std::is_signed_v<From>) {
                    check_text_of(static_cast<From>(-value));
                }
            }
        }

        // The range of ordinary counters, sizes and identifiers
        for (int value = 0; value != 10000; ++value) {
            check_text_of(static_cast<From>(value));
        }
    });
}

///
/// @brief Verifies that a global locale that groups the digits changes neither the text written nor the text accepted.
///
BOOST_AUTO_TEST_CASE(conversion_does_not_depend_on_the_locale) {
    ECF_NAME_THIS_TEST();

    const WithGlobalLocale grouped{std::locale{std::locale::classic(), new GroupedDigits}};

    // Verifies that the locale is in use
    std::ostringstream stream;
    stream << 1234;
    BOOST_REQUIRE_EQUAL(stream.str(), "1,234");

    for_each_type_from_text([](auto type) {
        using To = decltype(type);
        check_integer<To>("1234");
        check_integer<To>("1,234");
    });
    for_each_type_to_text([](auto type) { check_text_of(static_cast<decltype(type)>(1234)); });
}

///
/// @brief Verifies that a single character is converted as the digit it represents, and refused when it is not a digit.
///
BOOST_AUTO_TEST_CASE(can_convert_every_character_to_int) {
    ECF_NAME_THIS_TEST();

    // The character is read as a digit, and not as its numeric code
    for (int code = 0; code != 256; ++code) {
        const char c        = static_cast<char>(code);
        const auto expected = (c >= '0' && c <= '9') ? std::optional<int>{c - '0'} : std::nullopt;
        for (const auto& actual : converted_in_all_forms<int>(c)) {
            BOOST_CHECK_MESSAGE(actual == expected, "Unexpected conversion of the character with code " << code);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
