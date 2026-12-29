// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <ios>
#include <ostream>
#include <string>
#include <string_view>

#include <boost/test/unit_test.hpp>

#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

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

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_Converter)

///
/// @brief Verifies the conversion of integers, of a character and of a C-string to text.
///
BOOST_AUTO_TEST_CASE(can_convert_from_numeric_to_string) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(0), "0");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(123), "123");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(123L), "123");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>('c'), "c");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>("s"), "s");
}

///
/// @brief Verifies the conversion of a text to signed and unsigned integers, including a negative value that wraps
///        around, and the refusal of a text or character that is not a number.
///
BOOST_AUTO_TEST_CASE(can_convert_from_string_to_numeric) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK_EQUAL(ecf::convert_to<int>("-0"), 0);
    BOOST_CHECK_EQUAL(ecf::convert_to<int>("-123"), -123);
    BOOST_CHECK_EXCEPTION(ecf::convert_to<int>("s"), ecf::bad_conversion, [](const auto& e) { return true; });
    BOOST_CHECK_EXCEPTION(ecf::convert_to<int>('c'), ecf::bad_conversion, [](const auto& e) { return true; });

    BOOST_CHECK_EQUAL(ecf::convert_to<unsigned int>("-0"), 0U);
    BOOST_CHECK_EQUAL(ecf::convert_to<unsigned int>("-123"), static_cast<unsigned int>(-123));
    BOOST_CHECK_EXCEPTION(ecf::convert_to<unsigned int>("s"), ecf::bad_conversion, [](const auto& e) { return true; });
    BOOST_CHECK_EXCEPTION(ecf::convert_to<unsigned int>('c'), ecf::bad_conversion, [](const auto& e) { return true; });

    BOOST_CHECK_EQUAL(ecf::convert_to<long>("-0"), 0);
    BOOST_CHECK_EQUAL(ecf::convert_to<long>(-123), -123);
    BOOST_CHECK_EXCEPTION(ecf::convert_to<long>("s"), ecf::bad_conversion, [](const auto& e) { return true; });
    BOOST_CHECK_EXCEPTION(ecf::convert_to<long>('c'), ecf::bad_conversion, [](const auto& e) { return true; });
}

BOOST_AUTO_TEST_CASE(can_convert_from_boost_object_to_string) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(boost::gregorian::greg_day{23}), "23");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(boost::gregorian::greg_month{2}), "Feb");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(boost::gregorian::greg_year{2000}), "2000");
}

///
/// @brief Verifies that a stream insertion operator that fails, by either means, is reported as a bad conversion.
///
BOOST_AUTO_TEST_CASE(refuses_object_that_cannot_be_written) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK_THROW(ecf::convert_to<std::string>(FailingWidget{}), ecf::bad_conversion);
    BOOST_CHECK_THROW(ecf::convert_to<std::string>(ThrowingWidget{}), ecf::bad_conversion);
}

///
/// @brief Verifies the conversion from every type that gives access to a text, including one without a null terminator.
///
BOOST_AUTO_TEST_CASE(can_convert_from_any_kind_of_text) {
    ECF_NAME_THIS_TEST();

    char array[]               = "42";
    const char constant[]      = "42";
    char* pointer              = array;
    const char* const_pointer  = array;
    const std::string_view all = "42 43";

    BOOST_CHECK_EQUAL(ecf::convert_to<int>("42"), 42);
    BOOST_CHECK_EQUAL(ecf::convert_to<int>(array), 42);
    BOOST_CHECK_EQUAL(ecf::convert_to<int>(constant), 42);
    BOOST_CHECK_EQUAL(ecf::convert_to<int>(pointer), 42);
    BOOST_CHECK_EQUAL(ecf::convert_to<int>(const_pointer), 42);
    BOOST_CHECK_EQUAL(ecf::convert_to<int>(all.substr(0, 2)), 42);

    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(array), "42");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(constant), "42");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(pointer), "42");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(const_pointer), "42");
    BOOST_CHECK_EQUAL(ecf::convert_to<std::string>(all), "42 43");
}

BOOST_AUTO_TEST_CASE(can_use_custom_conversion_traits) {
    ECF_NAME_THIS_TEST();

    // By compiling, the following expression confirms that a Widget can be converted to a Gizmo.
    ecf::convert_to<Gizmo>(Widget{});
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
