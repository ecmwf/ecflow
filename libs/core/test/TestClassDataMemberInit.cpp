// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <vector>

#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

// #define DEBUG_ME 1

class MyType {
public:
    explicit MyType(std::string str)
        : mName(std::move(str)) {
#ifdef DEBUG_ME
        ECF_TEST_DBG("MyType::MyType " << mName << " my_int:" << my_int_);
#endif
    }

    ~MyType() {
#ifdef DEBUG_ME
        ECF_TEST_DBG("MyType::~MyType " << mName << " my_int:" << my_int_);
#endif
    }

    MyType(const MyType& other)
        : mName(other.mName) {
#ifdef DEBUG_ME
        ECF_TEST_DBG("MyType::MyType(const MyType&) " << mName << " my_int:" << my_int_);
#endif
    }

    MyType(MyType&& other) noexcept
        : mName(std::move(other.mName)) { // vector needs noexcept to call move copy constructor during resize.
#ifdef DEBUG_ME
        ECF_TEST_DBG("MyType::MyType(MyType&&) " << mName << " my_int:" << my_int_);
#endif
    }

    MyType& operator=(const MyType& other) {
        if (this != &other) {
            mName = other.mName;
        }
#ifdef DEBUG_ME
        ECF_TEST_DBG("MyType::operator=(const MyType&) " << mName << " my_int:" << my_int_);
#endif
        return *this;
    }

    MyType& operator=(MyType&& other) noexcept {
        if (this != &other) {
            mName = std::move(other.mName);
        }
#ifdef DEBUG_ME
        ECF_TEST_DBG("MyType::operator=(MyType&&) " << mName << " my_int:" << my_int_);
#endif
        return *this;
    }

    int my_int() const { return my_int_; }
    int* my_ptr() const { return my_ptr_; }

private:
    std::string mName;
    int my_int_{3};        //  show be applied for all constructor types
    int* my_ptr_{nullptr}; //  show be applied for all constructor types
};

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_ClassDataMemberInit)

///
/// @brief Verifies that default member initialisers apply to objects created by copy or move, and that assignment keeps
///        these values.
///
ECF_TEST_CASE(test_class_data_member_init) {
    {
        MyType type("ABC");
        auto tmoved = std::move(type);
        ECF_CHECKM(tmoved.my_int() == 3, "Error found");
        ECF_CHECKM(tmoved.my_ptr() == nullptr, "Error found");
    }
    {
        MyType type("ABC");
        auto tcopied = MyType(type);
        ECF_CHECKM(tcopied.my_int() == 3, "Error found");
        ECF_CHECKM(tcopied.my_ptr() == nullptr, "Error found");
    }
    {
        MyType tassigned("XYZ");
        MyType type("ABC");
        tassigned = type;
        ECF_CHECKM(tassigned.my_int() == 3, "Error found");
        ECF_CHECKM(tassigned.my_ptr() == nullptr, "Error found");
    }
    {
        MyType tassigned("XYZ");
        MyType temp("ABC");
        tassigned = std::move(temp);
        ECF_CHECKM(tassigned.my_int() == 3, "Error found");
        ECF_CHECKM(tassigned.my_ptr() == nullptr, "Error found");
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
