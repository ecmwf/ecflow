// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/Defs.hpp"
#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_ExprRepeatDateListArithmetic)

///
/// @brief Verifies that a trigger adds and subtracts days on a date list repeat as calendar dates, also across the
///        start of a year.
///
ECF_TEST_CASE(test_repeat_date_list_arithmetic) {
    Defs theDefs;
    task_ptr t2, t1;
    {
        suite_ptr s1 = theDefs.add_suite("s1");
        t1           = s1->add_task("t1");
        t1->addRepeat(RepeatDateList("YMD", {20090101, 20091231}));
        t2 = s1->add_task("t2");
        t2->add_trigger("t1:YMD ge 20080601");
    }
    theDefs.beginAll();

    // Check trigger expressions
    std::string errorMsg, warningMsg;
    ECF_REQUIREM(theDefs.check(errorMsg, warningMsg), {"Expected triggers expressions to parse ", errorMsg});

    // Get the trigger AST
    AstTop* trigger = t2->triggerAst();
    ECF_REQUIREM(trigger, "Expected trigger");

    // check evaluation
    ECF_CHECKM(trigger->evaluate(), "Expected trigger to evaluate i.e 20090101 >= 20080601");

    // Check date arithmetic. Basics, end of months
    t2->changeTrigger("t1:YMD - 1 eq 20081231"); // 20090101 - 1  == 20081231
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic for evaluation");

    t2->changeTrigger("t1:YMD + 1 eq 20090102"); // 20090101 + 1  == 20090102
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic for evaluation");
}

///
/// @brief Verifies that one day added in a trigger to a date list repeat at the end of each month gives the first day
///        of the next month.
///
ECF_TEST_CASE(test_repeat_date_list_arithmetic_add_to_end_of_month) {
    Defs theDefs;
    task_ptr t2, t1;
    {
        suite_ptr s1 = theDefs.add_suite("s1");
        t1           = s1->add_task("t1");
        t1->addRepeat(RepeatDateList("YMD", {20090101, 20091231}));
        t2 = s1->add_task("t2");
        t2->add_trigger("t1:YMD ge 20080601");
    }
    theDefs.beginAll();

    // Check trigger expressions
    std::string errorMsg, warningMsg;
    ECF_REQUIREM(theDefs.check(errorMsg, warningMsg), {"Expected triggers expressions to parse ", errorMsg});

    // Check the end of each month + 1
    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090131, 20101231})); // jan
    t2->changeTrigger("t1:YMD + 1 eq 20090201");                // 20090131 + 1  == 20090201
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090228, 20101231})); // feb
    t2->changeTrigger("t1:YMD + 1 eq 20090301");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090331, 20101231})); // mar
    t2->changeTrigger("t1:YMD + 1 eq 20090401");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090430, 20101231})); // apr
    t2->changeTrigger("t1:YMD + 1 eq 20090501");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090531, 20101231})); // may
    t2->changeTrigger("t1:YMD + 1 eq 20090601");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090630, 20101231})); // June
    t2->changeTrigger("t1:YMD + 1 eq 20090701");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090731, 20101231})); // July
    t2->changeTrigger("t1:YMD + 1 eq 20090801");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090831, 20101231})); // Aug
    t2->changeTrigger("t1:YMD + 1 eq 20090901");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090930, 20101231})); // Sept
    t2->changeTrigger("t1:YMD + 1 eq 20091001");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20091031, 20101231})); // Oct
    t2->changeTrigger("t1:YMD + 1 eq 20091101");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20091130, 20101231})); // Nov
    t2->changeTrigger("t1:YMD + 1 eq 20091201");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20091231, 20101231})); // Dec
    t2->changeTrigger("t1:YMD + 1 eq 20100101");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");
}

///
/// @brief Verifies that one day subtracted in a trigger from a date list repeat at the start of each month gives the
///        last day of the previous month.
///
ECF_TEST_CASE(test_repeat_date_list_arithmetic_take_from_end_of_month) {
    Defs theDefs;
    task_ptr t2, t1;
    {
        suite_ptr s1 = theDefs.add_suite("s1");
        t1           = s1->add_task("t1");
        t1->addRepeat(RepeatDateList("YMD", {20090101, 20091231}));
        t2 = s1->add_task("t2");
        t2->add_trigger("t1:YMD ge 20080601");
    }
    theDefs.beginAll();

    // Check trigger expressions
    std::string errorMsg, warningMsg;
    ECF_REQUIREM(theDefs.check(errorMsg, warningMsg), {"Expected triggers expressions to parse ", errorMsg});

    // Check the end of each month - 1
    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090201, 20101231})); // jan
    t2->changeTrigger("t1:YMD - 1 eq 20090131");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090301, 20101231})); // feb
    t2->changeTrigger("t1:YMD - 1 eq 20090228");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090401, 20101231})); // mar
    t2->changeTrigger("t1:YMD - 1 eq 20090331");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090501, 20101231})); // apr
    t2->changeTrigger("t1:YMD - 1 eq 20090430");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090601, 20101231})); // may
    t2->changeTrigger("t1:YMD - 1 eq 20090531");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090701, 20101231})); // June
    t2->changeTrigger("t1:YMD - 1 eq 20090630");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090801, 20101231})); // July
    t2->changeTrigger("t1:YMD - 1 eq 20090731");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20090901, 20101231})); // Aug
    t2->changeTrigger("t1:YMD - 1 eq 20090831");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20091001, 20101231})); // Sept
    t2->changeTrigger("t1:YMD - 1 eq 20090930");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20091101, 20101231})); // Oct
    t2->changeTrigger("t1:YMD - 1 eq 20091031");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20091201, 20101231})); // Nov
    t2->changeTrigger("t1:YMD - 1 eq 20091130");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");

    t1->deleteRepeat();
    t1->addRepeat(RepeatDateList("YMD", {20100101, 20101231})); // Dec
    t2->changeTrigger("t1:YMD - 1 eq 20091231");
    ECF_CHECKM(t2->triggerAst()->evaluate(), "Expected trigger to use date arithmetic");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
