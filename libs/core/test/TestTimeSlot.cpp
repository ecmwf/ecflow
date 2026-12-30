// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/TimeSlot.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_TimeSlot)

///
/// @brief Verifies the comparison operators of time slots, and that a default slot is null while 00:00 is not.
///
ECF_TEST_CASE(test_time_slot) {
    // test timeslot operator
    {
        TimeSlot x;
        TimeSlot y;
        ECF_CHECKM(x.isNULL(), "Expected NULL");
        ECF_CHECKM(y.isNULL(), "Expected NULL");
        ECF_CHECKM(x == y, "Equality operator expected to succeed");
        ECF_CHECKM(!(x < y), "Less than operator expected to fail");
        ECF_CHECKM(!(x > y), "Greater than operator expected to fail");
        ECF_CHECKM(x <= y, "<= operator expected to succeed");
        ECF_CHECKM(x >= y, ">= operator expected to succeed");
        ECF_CHECKM(y <= x, "<= operator expected to succeed");
        ECF_CHECKM(y >= x, ">= operator expected to succeed");

        TimeSlot a(10, 12);
        TimeSlot b(10, 12);
        ECF_CHECKM(!a.isNULL(), "Expected NOT NULL");
        ECF_CHECKM(!b.isNULL(), "Expected NOT NULL");
        ECF_CHECKM(a == b, "Equality operator expected to succeed");
        ECF_CHECKM(!(a < b), "Less than operator expected to fail");
        ECF_CHECKM(!(a > b), "Greater than operator expected to fail");
        ECF_CHECKM(a <= b, "<= operator expected to succeed");
        ECF_CHECKM(a >= b, ">= operator expected to succeed");
        ECF_CHECKM(b <= a, "<= operator expected to succeed");
        ECF_CHECKM(b >= a, ">= operator expected to succeed");

        TimeSlot c(0, 0);
        TimeSlot d(0, 0);
        ECF_CHECKM(!c.isNULL(), "Expected NOT NULL");
        ECF_CHECKM(!d.isNULL(), "Expected NOT NULL");
        ECF_CHECKM(c == d, "Equality operator expected to succeed");
        ECF_CHECKM(!(c < d), "Less than operator expected to fail");
        ECF_CHECKM(!(c > d), "Greater than operator expected to fail");
        ECF_CHECKM(c <= d, "<= operator expected to succeed");
        ECF_CHECKM(c >= d, ">= operator expected to succeed");
        ECF_CHECKM(d <= c, "<= operator expected to succeed");
        ECF_CHECKM(d >= c, ">= operator expected to succeed");

        TimeSlot a1(10, 1);
        TimeSlot b1(10, 12);
        ECF_CHECKM(!a1.isNULL(), "Expected NOT NULL");
        ECF_CHECKM(!b1.isNULL(), "Expected NOT NULL");
        ECF_CHECKM(a1 != b1, "Equality operator expected to fail");
        ECF_CHECKM(a1 < b1, "Less than operator expected to succeed");
        ECF_CHECKM(!(a1 > b1), "Greater than operator expected to fail");
        ECF_CHECKM(!(a1 >= b1), ">= than operator expected to fail");
        ECF_CHECKM(b1 > a1, "Greater than operator expected to succeed");
        ECF_CHECKM(b1 >= a1, ">= expected to succeed");

        TimeSlot xx(10, 1);
        TimeSlot yy(23, 12);
        ECF_CHECKM(xx != yy, "Equality operator expected to fail");
        ECF_CHECKM(xx < yy, "Less than operator expected to succeed");
        ECF_CHECKM(xx <= yy, "<= operator expected to succeed");
        ECF_CHECKM(yy > xx, "Greater than operator expected to succeed");
        ECF_CHECKM(yy >= xx, ">= operator expected to succeed");
        ECF_CHECKM(!(xx > yy), "Greater than operator expected to fail");
        ECF_CHECKM(!(xx >= yy), ">= operator expected to fail");

        TimeSlot x1(11, 0);
        TimeSlot y1(10, 0);
        ECF_CHECKM(x1 != y1, "Equality operator expected to fail");
        ECF_CHECKM(!(x1 < y1), "Less than operator expected to fail");
        ECF_CHECKM(!(x1 <= y1), "<= operator expected to fail");
        ECF_CHECKM(x1 > y1, "Greater than operator expected to succced");
        ECF_CHECKM(x1 >= y1, ">= operator expected to succced");
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
