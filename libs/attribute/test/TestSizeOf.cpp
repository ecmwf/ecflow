// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iostream>

#include "ecflow/attribute/DayAttr.hpp"
#include "ecflow/core/TimeSeries.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

#define STRINGIFY(x) #x

template <typename T>
inline const char* typeName() {
    return "unknown";
}

#define TYPE_STRING(T)                 \
    template <>                        \
    inline const char* typeName<T>() { \
        return STRINGIFY(T);           \
    }

TYPE_STRING(std::ofstream)
TYPE_STRING(std::string)
TYPE_STRING(std::vector<int>)
TYPE_STRING(std::vector<std::string>)
TYPE_STRING(std::weak_ptr<int>)
TYPE_STRING(std::nullptr_t)
TYPE_STRING(std::unique_ptr<int>)
TYPE_STRING(double)
TYPE_STRING(long)
TYPE_STRING(int)
TYPE_STRING(unsigned int)
TYPE_STRING(bool)
TYPE_STRING(ecf::TimeSeries)
TYPE_STRING(DayAttr)

template <typename T>
void inspect_size_of(T t = T{}) {
#if PRINT_SIZEOF_RESULTS
    ECF_TEST_DBG("   * sizeof(" << typeName<T>() << ") = " << sizeof(T));
#endif
    ECF_REQUIRE_EQUAL(sizeof(T), sizeof(T));
}

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_SizeOf)

///
/// @brief Compares the size of each standard and ecFlow type with itself, without checking any expected size.
///
ECF_TEST_CASE(test_size_of) {
    inspect_size_of<std::ofstream>();
    inspect_size_of<std::string>();
    inspect_size_of<std::vector<int>>();
    inspect_size_of<std::vector<std::string>>();
    inspect_size_of<std::weak_ptr<int>>();
    inspect_size_of<std::nullptr_t>();
    inspect_size_of(nullptr);
    inspect_size_of<std::unique_ptr<int>>();
    inspect_size_of<double>();
    inspect_size_of<long>();
    inspect_size_of<int>();
    inspect_size_of<unsigned int>();
    inspect_size_of<bool>();
    inspect_size_of<ecf::TimeSeries>();
    inspect_size_of<DayAttr>();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
