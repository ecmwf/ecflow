// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>

#include "ecflow/attribute/DateAttr.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_DateAttr)

///
/// @brief Verifies that a default date attribute has day, month and year zero, and that a date built from numbers
///        equals the one parsed from text, wildcards included.
///
ECF_TEST_CASE(test_date) {
    {
        DateAttr empty;
        DateAttr empty2;
        ECF_CHECKM(empty == empty2, "Equality failed");
        ECF_CHECKM(empty.day() == 0 && empty.month() == 0 && empty.year() == 0, "");
    }
    {
        for (int day = 0; day < 28; day++) {
            for (int month = 0; month < 13; month++) {
                int year = 2017;
                if (month == 0) {
                    year = 0;
                }
                std::ostringstream ss;
                if (day == 0) {
                    ss << "*";
                }
                else {
                    ss << day;
                }
                ss << ".";
                if (month == 0) {
                    ss << "*";
                }
                else {
                    ss << month;
                }
                ss << ".";
                if (year == 0) {
                    ss << "*";
                }
                else {
                    ss << year;
                }

                DateAttr date1(day, month, year);
                DateAttr date2(ss.str());
                ECF_CHECKM(date1 == date2, "Equality failed");
                ECF_CHECKM(date1.name() == date2.name(), "name failed");
            }
        }
    }
}

static DateAttr print_and_parse_attr(DateAttr& date) {

    std::string output;
    ecf::write_t(output, date, PrintStyle::MIGRATE);
    output.erase(output.begin() + output.size() - 1); // remove trailing newline

    std::vector<std::string> tokens;
    ecf::algorithm::split_at(tokens, output);

    return DateAttr::create(tokens, true /*read state*/);
}

///
/// @brief Verifies that a date attribute, free or not, is unchanged after being written with its state and parsed back.
///
ECF_TEST_CASE(test_date_parsing) {
    {
        DateAttr date("12.12.2019");
        date.setFree();
        DateAttr parsed_date = print_and_parse_attr(date);

        ECF_CHECKM(date == parsed_date, {"Parse failed expected ", date.dump(), " but found ", parsed_date.dump()});
    }
    {
        DateAttr date("12.12.2019");
        date.setFree();
        DateAttr parsed_date = print_and_parse_attr(date);

        ECF_CHECKM(date == parsed_date, {"Parse failed expected ", date.dump(), " but found ", parsed_date.dump()});
    }
    {
        DateAttr date("12.12.2019");
        DateAttr parsed_date = print_and_parse_attr(date);

        ECF_CHECKM(date == parsed_date, {"Parse failed expected ", date.dump(), " but found ", parsed_date.dump()});
    }
}

///
/// @brief Verifies that a date with a day or month outside the valid range is refused.
///
ECF_TEST_CASE(test_date_errors) {
    {
        ECF_REQUIRE_THROW(DateAttr("-1.2.*"), std::runtime_error);
        ECF_REQUIRE_THROW(DateAttr("32.2.*"), std::runtime_error);
        ECF_REQUIRE_THROW(DateAttr("1.-1.*"), std::runtime_error);
        ECF_REQUIRE_THROW(DateAttr("1.13.*"), std::runtime_error);
        ECF_REQUIRE_THROW(DateAttr("1.13.-1"), std::runtime_error);
        ECF_REQUIRE_THROW(DateAttr("1.13.99999999"), std::runtime_error);
    }
}

///
/// @brief Verifies that a date attribute accepts the year 9999 and refuses later ones, given as numbers or as text.
///
ECF_TEST_CASE(test_years_after_the_last_one_are_refused) {
    ECF_CHECK_EQUAL(DateAttr(31, 12, 9999).year(), 9999);

    // 70000 is not taken for 4464, its value when cut to 16 bits
    for (int year : {10000, 70000}) {
        ECF_TEST_CONTEXT("year " << year) {
            ECF_CHECK_THROW(DateAttr(1, 1, year), std::out_of_range);
            ECF_CHECK_THROW(DateAttr("1.1." + std::to_string(year)), std::out_of_range);
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
