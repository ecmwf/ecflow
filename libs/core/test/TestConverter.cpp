// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <ios>
#include <ostream>
#include <string>
#include <string_view>

#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

/*
 * The following dummy classes are defined to support test `can_use_custom_conversion_traits` and confirms that
 * customization point ::ecf::converter_traits<From, To>::convert(...) can be provided.
 */
struct Widget
{
};
struct Gizmo
{
};

///
/// @brief A class that cannot be written: its stream insertion operator sets the stream to a failed state.
///
struct FailingWidget
{
};

///
/// @brief A class that cannot be written: its stream insertion operator throws.
///
struct ThrowingWidget
{
};

///
/// @brief Fails to write the object, by setting the state of the stream.
///
///
/// @param[in,out] os The stream, left in a failed state.
/// @return The stream.
///
static std::ostream& operator<<(std::ostream& os, const FailingWidget&) {
    os.setstate(std::ios_base::failbit);
    return os;
}

///
/// @brief Fails to write the object, by throwing.
///
///
/// @return Never returns.
/// @throws std::ios_base::failure always.
///
static std::ostream& operator<<(std::ostream&, const ThrowingWidget&) {
    throw std::ios_base::failure("unable to write");
}

template <>
struct ecf::detail::converter_traits<Widget, Gizmo>
{
    inline static Gizmo convert(const Widget&) { return Gizmo{}; }
};

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Converter)

///
/// @brief Verifies the conversion of integers, of a character and of a C-string to text.
///
ECF_TEST_CASE(can_convert_from_numeric_to_string) {
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(0), "0");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(123), "123");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(123L), "123");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>('c'), "c");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>("s"), "s");
}

///
/// @brief Verifies the conversion of a text to signed and unsigned integers, including a negative value that wraps
///        around, and the refusal of a text or character that is not a number.
///
ECF_TEST_CASE(can_convert_from_string_to_numeric) {
    ECF_CHECK_EQUAL(ecf::convert_to<int>("-0"), 0);
    ECF_CHECK_EQUAL(ecf::convert_to<int>("-123"), -123);
    ECF_CHECK_EXCEPTION(ecf::convert_to<int>("s"), ecf::bad_conversion, [](const auto& e) { return true; });
    ECF_CHECK_EXCEPTION(ecf::convert_to<int>('c'), ecf::bad_conversion, [](const auto& e) { return true; });

    ECF_CHECK_EQUAL(ecf::convert_to<unsigned int>("-0"), 0U);
    ECF_CHECK_EQUAL(ecf::convert_to<unsigned int>("-123"), static_cast<unsigned int>(-123));
    ECF_CHECK_EXCEPTION(ecf::convert_to<unsigned int>("s"), ecf::bad_conversion, [](const auto& e) { return true; });
    ECF_CHECK_EXCEPTION(ecf::convert_to<unsigned int>('c'), ecf::bad_conversion, [](const auto& e) { return true; });

    ECF_CHECK_EQUAL(ecf::convert_to<long>("-0"), 0);
    ECF_CHECK_EQUAL(ecf::convert_to<long>(-123), -123);
    ECF_CHECK_EXCEPTION(ecf::convert_to<long>("s"), ecf::bad_conversion, [](const auto& e) { return true; });
    ECF_CHECK_EXCEPTION(ecf::convert_to<long>('c'), ecf::bad_conversion, [](const auto& e) { return true; });
}

///
/// @brief Verifies that the Boost types for day, month and year convert to text, with the month as its short name.
///
ECF_TEST_CASE(can_convert_from_boost_object_to_string) {
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(boost::gregorian::greg_day{23}), "23");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(boost::gregorian::greg_month{2}), "Feb");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(boost::gregorian::greg_year{2000}), "2000");
}

///
/// @brief Verifies that a stream insertion operator that fails, by either means, is reported as a bad conversion.
///
ECF_TEST_CASE(refuses_object_that_cannot_be_written) {
    ECF_CHECK_THROW(ecf::convert_to<std::string>(FailingWidget{}), ecf::bad_conversion);
    ECF_CHECK_THROW(ecf::convert_to<std::string>(ThrowingWidget{}), ecf::bad_conversion);
}

///
/// @brief Verifies the conversion from every type that gives access to a text, including one without a null terminator.
///
ECF_TEST_CASE(can_convert_from_any_kind_of_text) {
    char array[]               = "42";
    const char constant[]      = "42";
    char* pointer              = array;
    const char* const_pointer  = array;
    const std::string_view all = "42 43";

    ECF_CHECK_EQUAL(ecf::convert_to<int>("42"), 42);
    ECF_CHECK_EQUAL(ecf::convert_to<int>(array), 42);
    ECF_CHECK_EQUAL(ecf::convert_to<int>(constant), 42);
    ECF_CHECK_EQUAL(ecf::convert_to<int>(pointer), 42);
    ECF_CHECK_EQUAL(ecf::convert_to<int>(const_pointer), 42);
    ECF_CHECK_EQUAL(ecf::convert_to<int>(all.substr(0, 2)), 42);

    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(array), "42");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(constant), "42");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(pointer), "42");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(const_pointer), "42");
    ECF_CHECK_EQUAL(ecf::convert_to<std::string>(all), "42 43");
}

///
/// @brief Verifies that a conversion between two unrelated types can be added by specialising converter_traits; the
///        check is that the code compiles.
///
ECF_TEST_CASE(can_use_custom_conversion_traits) {
    // By compiling, the following expression confirms that a Widget can be converted to a Gizmo.
    ecf::convert_to<Gizmo>(Widget{});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
