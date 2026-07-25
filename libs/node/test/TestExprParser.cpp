// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "ecflow/core/Converter.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/ExprDuplicate.hpp"
#include "ecflow/node/ExprParser.hpp"
#include "ecflow/node/Expression.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_ExprParser)

///
/// @brief Verifies that an expression without brackets is printed back as written once parsed, and has a why only when
///        it is false.
///
ECF_TEST_CASE(test_expression_parser_basic) {
    using namespace std::string_literals;

    // This must be nicely formatted, i.e. AST is nicely space formatted otherwise it will fail the test
    // This test ENSURES that the AST matches the expression. (i.e. by getting AST to print the expression)
    // Note: we can use NOT,eq,ne,le,ge or brackets
    //       we cannot use a:event_name  ==> a:event_name == set
    std::vector expressions = {
        "a == complete"s,
        "a != complete"s,
        "a:value == 10"s,
        "a:value != 10"s,
        "a:value >= 10"s,
        "a:value <= 10"s,
        "a:value > 10"s,
        "a:value < 10"s,
        "1 == 1"s,
        "1 == 0"s,
        "a:event_name == set"s,
        "a:event_name != set"s,
        "a:event_name == clear"s,
        "a:event_name != clear"s,
        "../a/b:eventname == set"s,
        "../a/b:eventname == clear"s,
        "../a/b:eventname != clear"s,
        "../a:event_name >= 10"s,
        ".. == unknown"s,
        "..:event_name == set"s,
        "a == unknown and b != complete"s,
        "a == unknown or b != complete"s,
        "a == complete and b == complete or c == complete"s,
        "! a == unknown"s,
        "/mc/main:YMD <= /mc/main/ref:MC_STOP"s,
        "! ../../../prod2diss/operation_is_late:yes == set or ! a == complete"s,
        "./a:YMD - ./b:YMD < 5"s,
        "./a:YMD + ./b:YMD < 5"s,
        "./a:YMD / ./b:YMD < 5"s,
        "./a:YMD * ./b:YMD < 5"s,
        "./a:YMD % ./b:YMD < 5"s,
        "inigroup:YMD == ! 1"s,
        "inigroup:YMD == ! 0"s,
        "comp == complete and notready == complete"s, // ECFLOW-493
        "comp == complete and not ready == complete"s,
        "comp == complete and ! ready == complete"s, // we now store the not from the parse, for test comparison
        "comp == complete and ~ ready == complete"s,
        ":VAR == 1"s,
        ":VAR == /mc/main/ref:MC_STOP"s,
        ":YMD - :YMD < 5"s,
        ":YMD + :YMD < 5"s,
        ":YMD / :YMD < 5"s,
        ":YMD * :YMD < 5"s,
        ":YMD % :YMD < 5"s,
        ":YYYYMMDDThhmmss == 20230101T000000"s,
        ":YYYYMMDDThhmmss >= 20230101T000000"s,
        ":YYYYMMDDThhmmss <= 20230101T000000"s,
        ":YYYYMMDDThhmmss + 3 <= 19700101T000000"s,
        ":YYYYMMDDThhmmss <= 19700101T000000 + 3"s,
        ":YYYYMMDDThhmmss >= 19700101T000000 + 3"s};

    for (const auto& expression : expressions) {

        PartExpression part(expression);
        std::string error;
        auto ast = part.parseExpressions(error);
        ECF_REQUIREM(ast.get(), {"Failed to parse\n", expression, "  ", error});

        std::ostringstream ss;
        ast->print_flat(ss);
        std::string actual_expression = ss.str();
        ECF_CHECKM(expression == actual_expression, {" Failed\n'", expression, "' != '", actual_expression, "'"});

        std::string why;
        ast->why(why);
        if (ast->evaluate()) {
            ECF_CHECKM(why.empty(), {"Expected why to be empty when expression evaluates: ", expression});
        }
        else {
            ECF_CHECKM(!why.empty(), {"When ast does not evaluate we expect to find why: ", expression});
        }
    }
}

///
/// @brief Verifies that the simple parser accepts one comparison with optional surrounding blanks, and rejects a
///        missing or an extra operand.
///
ECF_TEST_CASE(test_expression_simple_parser) {
    struct TestCase
    {
        std::string expression;
        bool parseable;
    };

    std::vector<TestCase> test_cases = {{"1 eq 2", true},
                                        {"1eq2 eq ", false},
                                        {" eq 1eq2", false},
                                        {"1eq2 eq complete", true},
                                        {"xeqz eq complete ", true},
                                        {"xeqz eq complete a", false},
                                        {"xeqz eq complete a ", false},
                                        {"a eq complete", true},
                                        {"a eq complete ", true},
                                        {" a eq complete", true},
                                        {" a == complete ", true},
                                        {"a eq complete a", false},
                                        {"a eq complete a ", false},
                                        {"1 == 2", true},
                                        {"1==2", true},
                                        {"1==2 == ", false},
                                        {"1==2==", false},
                                        {" == 3==4", false},
                                        {"==3==4", false}};

    for (const auto& tc : test_cases) {
        SimpleExprParser parser(tc.expression);
        auto parsed = parser.doParse();
        ECF_REQUIREM(parsed == tc.parseable,
                     {"Parsing '", tc.expression, "', expected ", tc.parseable, " found ", parsed});
    }
}

///
/// @brief Verifies that an expression is printed back with its brackets as written once parsed, and has a why only when
///        it is false.
///
ECF_TEST_CASE(test_expression_parser_basic_with_braces) {
    using namespace std::string_literals;

    // This must be nicely formatted, i.e. AST is nicely space formatted otherwise it will fail the test
    // This test ENSURES that the AST matches the expression. (i.e. by getting AST to print the expression)
    // Note: we can use NOT,eq,ne,le,ge,
    //       we cannot use a:event_name  ==> a:event_name == set
    std::vector expressions = {
        "((a == complete) and (b == complete))"s,
        "(((a == complete) or (b == complete)) and (c == complete))"s,
        "((a == complete) and ((b == complete) or (nodepath:eventname == set)))"s,
        "((a == complete) and ((b == complete) or ((a == complete) and (b == complete))))"s,
        "! ((a == unknown))"s,
        "((t:step + 20) >= (t:step1 - 20))"s,
        "(((/o/main/12/an/slwet == complete) and ((/o/main/12/an/4dvar/ifstraj:finalwave == set) or (/o/main/12/an/4dvar == complete))) or (/o/main/12/an == complete))"s,
        "((obs:YMD <= (main:YMD + 1)) and ((../make/setup == complete) and (obs:YMD <= /o/lag:YMD)))"s,
        "(((stage == complete) or (./stage:YMD > ./retrieve:YMD)) and ((./retrieve:YMD - ./load:YMD) < 5))"s,
        "((./a:YMD - ./b:YMD) < 5)"s,
        "((:YMD + :YMD) < 5)"s,
        "((:YMD + :YMD) < 5)"s,
        "((:VARIABLE == 19700101T123456) and (b == complete))"s,
        "((:VARIABLE < 19700101T123456) and (b == complete))"s,
        "((:VARIABLE >= (19700101T000000 + 3)) and (b == complete))"s};

    for (const auto& expression : expressions) {

        PartExpression part(expression);
        std::string error;
        std::unique_ptr<AstTop> ast = part.parseExpressions(error);
        ECF_REQUIREM(ast.get(), {"Failed to parse ", expression, "  ", error});

        std::ostringstream ss;
        ast->print_flat(ss, true /*add_brackets*/);
        std::string actual_expression = ss.str();
        ECF_CHECKM(expression == actual_expression, {" Failed '", expression, "' != '", actual_expression, "'"});

        std::string why;
        ast->why(why);
        if (ast->evaluate()) {
            ECF_CHECKM(why.empty(), {"Expected why to be empty when expression evaluates: ", expression});
        }
        else {
            ECF_CHECKM(!why.empty(), {"When ast does not evaluate we expect to find why: ", expression});
        }
    }
}

///
/// @brief Verifies the root operator and the result of valid expressions, including the priority of and over or, and
///        that each passes the check.
///
ECF_TEST_CASE(test_parser_good_expressions) {
    // The map key  = trigger expression,
    // value.first  = type of the expected root abstract syntax tree
    // value.second = result of expected evaluation
    std::map<std::string, std::pair<std::string, bool>> exprMap;

    exprMap["a:value == 0"]  = std::make_pair(AstEqual::stype(), true);
    exprMap["a:value == 10"] = std::make_pair(AstEqual::stype(), false);
    exprMap["a:value eq 10"] = std::make_pair(AstEqual::stype(), false);
    exprMap["a:value != 10"] = std::make_pair(AstNotEqual::stype(), true);
    exprMap["a:value ne 10"] = std::make_pair(AstNotEqual::stype(), true);
    exprMap["a:value > 10"]  = std::make_pair(AstGreaterThan::stype(), false);
    exprMap["a:value gt 10"] = std::make_pair(AstGreaterThan::stype(), false);
    exprMap["a:value >= 10"] = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["a:value ge 10"] = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["a:value < 10"]  = std::make_pair(AstLessThan::stype(), true);
    exprMap["a:value lt 10"] = std::make_pair(AstLessThan::stype(), true);
    exprMap["a:value <= 10"] = std::make_pair(AstLessEqual::stype(), true);
    exprMap["a:value le 10"] = std::make_pair(AstLessEqual::stype(), true);

    exprMap["0 == a:value"]  = std::make_pair(AstEqual::stype(), true);
    exprMap["10 == a:value"] = std::make_pair(AstEqual::stype(), false);
    exprMap["10 eq a:value"] = std::make_pair(AstEqual::stype(), false);
    exprMap["10 != a:value"] = std::make_pair(AstNotEqual::stype(), true);
    exprMap["10 ne a:value"] = std::make_pair(AstNotEqual::stype(), true);
    exprMap["10 > a:value"]  = std::make_pair(AstGreaterThan::stype(), true);
    exprMap["10 gt a:value"] = std::make_pair(AstGreaterThan::stype(), true);
    exprMap["10 >= a:value"] = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["10 < a:value"]  = std::make_pair(AstLessThan::stype(), false);
    exprMap["10 lt a:value"] = std::make_pair(AstLessThan::stype(), false);
    exprMap["10 <= a:value"] = std::make_pair(AstLessEqual::stype(), false);
    exprMap["10 le a:value"] = std::make_pair(AstLessEqual::stype(), false);

    exprMap["a == complete"] = std::make_pair(AstEqual::stype(), false);
    exprMap["a==complete"]   = std::make_pair(AstEqual::stype(), false);
    exprMap["a eq complete"] = std::make_pair(AstEqual::stype(), false);
    exprMap["a ne complete"] = std::make_pair(AstNotEqual::stype(), true);

    exprMap["0 eq 1"]    = std::make_pair(AstEqual::stype(), false);
    exprMap["1000 eq 9"] = std::make_pair(AstEqual::stype(), false);
    exprMap["10 eq 10"]  = std::make_pair(AstEqual::stype(), true);
    exprMap["10 ge 4"]   = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["10 le 4"]   = std::make_pair(AstLessEqual::stype(), false);

    exprMap["0 == 0"]    = std::make_pair(AstEqual::stype(), true);
    exprMap["0 == 1"]    = std::make_pair(AstEqual::stype(), false);
    exprMap["0 != 1"]    = std::make_pair(AstNotEqual::stype(), true);
    exprMap["0 < 1"]     = std::make_pair(AstLessThan::stype(), true);
    exprMap["10 < 1"]    = std::make_pair(AstLessThan::stype(), false);
    exprMap["1000 == 9"] = std::make_pair(AstEqual::stype(), false);
    exprMap["10 == 10"]  = std::make_pair(AstEqual::stype(), true);
    exprMap["10 >= 4"]   = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["10 <= 4"]   = std::make_pair(AstLessEqual::stype(), false);
    exprMap["0 > 1"]     = std::make_pair(AstGreaterThan::stype(), false);
    exprMap["10 > 1"]    = std::make_pair(AstGreaterThan::stype(), true);

    // Integer is distinct from task/family names that are integers, since nodes with integer
    // names that occur in trigger/complete expression must have path ./0 ./1
    exprMap["./12:eventname"]             = std::make_pair(AstEqual::stype(), false);
    exprMap["./12:eventname == 0"]        = std::make_pair(AstEqual::stype(), true);
    exprMap["./12/b:eventname"]           = std::make_pair(AstEqual::stype(), false);
    exprMap["/12/b:eventname"]            = std::make_pair(AstEqual::stype(), false);
    exprMap["../12/b:eventname == set"]   = std::make_pair(AstEqual::stype(), false);
    exprMap["../12/b:eventname == clear"] = std::make_pair(AstEqual::stype(), true);
    exprMap["../12/b:eventname != clear"] = std::make_pair(AstNotEqual::stype(), false);
    exprMap["12:eventname == set"]        = std::make_pair(AstEqual::stype(), false);
    exprMap["12:eventname != set"]        = std::make_pair(AstNotEqual::stype(), true);
    exprMap["12:eventname == clear"]      = std::make_pair(AstEqual::stype(), true);
    exprMap["./12:eventname == set"]      = std::make_pair(AstEqual::stype(), false);
    exprMap["./12:eventname != set"]      = std::make_pair(AstNotEqual::stype(), true);
    exprMap["./12:eventname == clear"]    = std::make_pair(AstEqual::stype(), true);

    exprMap["a:eventname"]               = std::make_pair(AstEqual::stype(), false);
    exprMap["a:eventname == 0"]          = std::make_pair(AstEqual::stype(), true);
    exprMap["./a/b:eventname"]           = std::make_pair(AstEqual::stype(), false);
    exprMap["/a/b:eventname"]            = std::make_pair(AstEqual::stype(), false);
    exprMap["../a/b:eventname == set"]   = std::make_pair(AstEqual::stype(), false);
    exprMap["../a/b:eventname == clear"] = std::make_pair(AstEqual::stype(), true);
    exprMap["../a/b:eventname != clear"] = std::make_pair(AstNotEqual::stype(), false);
    exprMap["a:eventname == set"]        = std::make_pair(AstEqual::stype(), false);
    exprMap["a:eventname != set"]        = std::make_pair(AstNotEqual::stype(), true);
    exprMap["a:eventname == clear"]      = std::make_pair(AstEqual::stype(), true);

    exprMap["a:metername >= 100"]        = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["b:metername le 100"]        = std::make_pair(AstLessEqual::stype(), true);
    exprMap["./b:metername <= 100"]      = std::make_pair(AstLessEqual::stype(), true);
    exprMap["../a/b:metername ge 100"]   = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["../a/b/c:metername >= 100"] = std::make_pair(AstGreaterEqual::stype(), false);

    exprMap["!a:a  &&   b:b"]          = std::make_pair(AstAnd::stype(), false);
    exprMap["a:a   && ! b:b"]          = std::make_pair(AstAnd::stype(), false);
    exprMap["! a:a ||   b:b"]          = std::make_pair(AstOr::stype(), true);
    exprMap["a:a   || ! b:b"]          = std::make_pair(AstOr::stype(), true);
    exprMap["! a:a &&   b:b &&   c:c"] = std::make_pair(AstAnd::stype(), false);
    exprMap["! a:a &&   b:b ||   c:c"] = std::make_pair(AstOr::stype(), false);
    exprMap["a:a && !   b:b &&   c:c"] = std::make_pair(AstAnd::stype(), false);
    exprMap["a:a && !   b:b ||   c:c"] = std::make_pair(AstOr::stype(), false);
    exprMap["a:a ||     b:b && ! c:c"] = std::make_pair(AstOr::stype(), false);
    exprMap["a:a ||     b:b || ! c:c"] = std::make_pair(AstOr::stype(), true);

    exprMap["a:b && b:c && c:d && ../c:b && ./x:y && z:x"]             = std::make_pair(AstAnd::stype(), false);
    exprMap["! a:b && b:c && c:d && ../c:b && ./x:y && z:x"]           = std::make_pair(AstAnd::stype(), false);
    exprMap["! a:b || b:c && c:d && ../c:b && ./x:y && z:x"]           = std::make_pair(AstOr::stype(), true);
    exprMap["a:b || b:c && ! c:d && ../c:b && ./x:y && z:x"]           = std::make_pair(AstOr::stype(), false);
    exprMap["a:b && b:c && c:d && ../c:b && ./x:y && ! z:x"]           = std::make_pair(AstAnd::stype(), false);
    exprMap["x:x || a:b && b:c && c:d && ../c:b && ./x:y && z:x"]      = std::make_pair(AstOr::stype(), false);
    exprMap["x:x == 0 || a:b && b:c && c:d && ../c:b && ./x:y && z:x"] = std::make_pair(AstOr::stype(), true);
    exprMap["! a:a && ! b:b && ! c:c && ! d:d "]                       = std::make_pair(AstAnd::stype(), true);
    exprMap["! a:a || ! b:b || ! c:c || ! d:d "]                       = std::make_pair(AstOr::stype(), true);

    exprMap["./a == unknown"]      = std::make_pair(AstEqual::stype(), true);
    exprMap["./a/b != queued"]     = std::make_pair(AstNotEqual::stype(), true);
    exprMap["../a == complete"]    = std::make_pair(AstEqual::stype(), false);
    exprMap["../a/b == aborted"]   = std::make_pair(AstEqual::stype(), false);
    exprMap["../a/b/c != aborted"] = std::make_pair(AstNotEqual::stype(), true);

    exprMap["inigroup:YMD == ! 1"]                 = std::make_pair(AstEqual::stype(), true);
    exprMap["1 != ! 1"]                            = std::make_pair(AstNotEqual::stype(), true);
    exprMap["b == complete or nodepath:eventname"] = std::make_pair(AstOr::stype(), false);

    exprMap["a eq unknown and b ne complete"]    = std::make_pair(AstAnd::stype(), true);
    exprMap["a eq complete or b eq complete"]    = std::make_pair(AstOr::stype(), false);
    exprMap["a eq complete or b eq unknown"]     = std::make_pair(AstOr::stype(), true);
    exprMap["a eq complete and b eq complete"]   = std::make_pair(AstAnd::stype(), false);
    exprMap["(a eq complete and b == complete)"] = std::make_pair(AstAnd::stype(), false);

    exprMap["a == unknown && b != complete"]    = std::make_pair(AstAnd::stype(), true);
    exprMap["a == complete || b == complete"]   = std::make_pair(AstOr::stype(), false);
    exprMap["a == complete || b == unknown"]    = std::make_pair(AstOr::stype(), true);
    exprMap["a eq complete && b eq complete"]   = std::make_pair(AstAnd::stype(), false);
    exprMap["(a == complete && b == complete)"] = std::make_pair(AstAnd::stype(), false);

    // This should be interpreted as '(a == complete and b == complete) or c == complete'
    // because 'and' has a higher priority than the 'or'. Hence 'OR' must be at the root.
    exprMap["a == complete and b == complete or c == complete"]             = std::make_pair(AstOr::stype(), false);
    exprMap["a == complete &&  b == complete || c == complete"]             = std::make_pair(AstOr::stype(), false);
    exprMap["a == complete and b == complete or c == unknown"]              = std::make_pair(AstOr::stype(), true);
    exprMap["a == complete and (b == complete or c == complete)"]           = std::make_pair(AstAnd::stype(), false);
    exprMap["a == complete or b == complete and c == complete"]             = std::make_pair(AstOr::stype(), false);
    exprMap["((a == complete or b == complete)) and c == complete"]         = std::make_pair(AstAnd::stype(), false);
    exprMap["a == complete && b == complete and c == complete or x:a == 0"] = std::make_pair(AstOr::stype(), true);
    exprMap["a == complete || b == complete and c == complete and x:a == 0 || x == complete"] =
        std::make_pair(AstOr::stype(), false);
    exprMap["a == complete || b == complete and c == complete and x:a || x == complete"] =
        std::make_pair(AstOr::stype(), false);

    exprMap["(a != aborted and b == unknown or c != queued)"]          = std::make_pair(AstOr::stype(), true);
    exprMap["(a == complete and b == complete) or nodepath:eventname"] = std::make_pair(AstOr::stype(), false);
    exprMap["(a == complete and b == complete) or (a == complete and b == complete)"] =
        std::make_pair(AstOr::stype(), false);
    exprMap["a == complete and (b == complete or a == complete) and b == complete"] =
        std::make_pair(AstAnd::stype(), false);

    // Expression that initially fail to parse for the operational suites
    exprMap["(/skull/consumer/admin/leader:1 and (0 le /skull/consumer/produce1/produce:STEP)) or (not "
            "/skull/consumer/admin/leader:1)"] = std::make_pair(AstOr::stype(), true);
    exprMap["./pdb eq complete and  (  not ../../../prod2diss/operation_is_late:yes or ../000/q2diss eq complete)"] =
        std::make_pair(AstAnd::stype(), false);
    exprMap["! ../../../prod2diss//operation_is_late:yes"]                    = std::make_pair(AstNot::stype(), true);
    exprMap["not ../../../prod2diss//operation_is_late:yes"]                  = std::make_pair(AstNot::stype(), true);
    exprMap["not ../../../prod2diss/operation_is_late:yes"]                   = std::make_pair(AstNot::stype(), true);
    exprMap["not ../../../prod2diss/operation_is_late:yes or a == complete "] = std::make_pair(AstOr::stype(), true);
    exprMap["not ../../../prod2diss/operation_is_late:yes or not a == complete "] =
        std::make_pair(AstOr::stype(), true);
    exprMap["not ( a == complete )"]                      = std::make_pair(AstNot::stype(), true);
    exprMap["not ( a == unknown )"]                       = std::make_pair(AstNot::stype(), false);
    exprMap["~ ( a == unknown )"]                         = std::make_pair(AstNot::stype(), false);
    exprMap["~ ( a != unknown )"]                         = std::make_pair(AstNot::stype(), true);
    exprMap["! ( a == unknown )"]                         = std::make_pair(AstNot::stype(), false);
    exprMap["!( a == unknown )"]                          = std::make_pair(AstNot::stype(), false);
    exprMap["inigroup:YMD eq ~ 1"]                        = std::make_pair(AstEqual::stype(), true);
    exprMap["inigroup:YMD eq ~ 0"]                        = std::make_pair(AstEqual::stype(), false);
    exprMap["inigroup:YMD eq ! 0"]                        = std::make_pair(AstEqual::stype(), false);
    exprMap["/net/main:YMD le /net/cleanplus1:YMD and 1"] = std::make_pair(AstAnd::stype(), true);

    exprMap["! ../../../operation_is_late:yes == set"]                    = std::make_pair(AstNot::stype(), true);
    exprMap["2 == (((/seasplots/lag:YMD / 100 ) % 100) % 3)"]             = std::make_pair(AstEqual::stype(), false);
    exprMap["(((/seasplots/lag:YMD / 100 ) % 100) % 3) ==  2"]            = std::make_pair(AstEqual::stype(), false);
    exprMap["! ../../../a:yes == set or ! a == complete or y == aborted"] = std::make_pair(AstOr::stype(), true);

    exprMap["bins/wamabs eq complete and links eq complete"] = std::make_pair(AstAnd::stype(), false);
    exprMap["/mc/main:YMD le /mc/main/ref:MC_STOP"]          = std::make_pair(AstLessEqual::stype(), true);
    exprMap["/mc//main:YMD le /mc/main//ref:MC_STOP"]        = std::make_pair(AstLessEqual::stype(), true);
    exprMap["(  ( /o/main/12/an/slwet eq complete and  ( /o/main/12/an/4dvar/ifstraj:finalwave or /o/main/12/an/4dvar "
            "eq complete)) or /o/main/12/an eq complete)"]   = std::make_pair(AstOr::stype(), false);
    exprMap["../../sv/getsvs eq complete and  ( getae:1 or getae eq complete)"] =
        std::make_pair(AstAnd::stype(), false);
    exprMap["(  ( /o/lag:YMD gt /sync/o/o/lag:YMD) or  ( /o/main:YMD gt /sync/o/o/main:YMD) or 1 eq 0) and /sync/o ne "
            "active and /sync/o ne submitted"] = std::make_pair(AstAnd::stype(), false);

    exprMap["t:step + 20 le 19"]               = std::make_pair(AstLessEqual::stype(), false);
    exprMap["(t:step + 20) le 19"]             = std::make_pair(AstLessEqual::stype(), false);
    exprMap["t:step + 20 ge 120"]              = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["t:step - 20 ge 120"]              = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["t:step + 20 ge t:step1 - 20"]     = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(t:step + 20) ge (t:step1 - 20)"] = std::make_pair(AstGreaterEqual::stype(), true);

    // Note: t:step will evaluate to 0,  0 % number  == 0, however 20 % 0 is a runtime error, same as divide by zero
    exprMap["t:step % 20 < 19"]                = std::make_pair(AstLessThan::stype(), true);
    exprMap["t:step % 10 == 0"]                = std::make_pair(AstEqual::stype(), true);
    exprMap["t:step % 20 ge 19"]               = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["(t:step % 20) ge 19"]             = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["t:step % 20 ge 120"]              = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["t:step % 20 ge 120"]              = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["t:step % 20 ge t:step1 - 20"]     = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(t:step % 20) ge (t:step1 - 20)"] = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(t:step % 20) == (t:step1 % 10)"] = std::make_pair(AstEqual::stype(), true);

    exprMap["( obs:YMD le  ( main:YMD + 1)) and ../make/setup eq complete and  ( obs:YMD le /o/lag:YMD)"] =
        std::make_pair(AstAnd::stype(), false);
    exprMap["( stage eq complete or ./stage:YMD gt ./retrieve:YMD) and ( ./retrieve:YMD - ./load:YMD lt 5)"] =
        std::make_pair(AstAnd::stype(), false);
    exprMap["./a:YMD - ./b:YMD lt 5"] = std::make_pair(AstLessThan::stype(), true);

    exprMap["comp == complete and notready == complete"] = std::make_pair(AstAnd::stype(), false);

    exprMap["/s/f/t<flag>late"]                          = std::make_pair(AstFlag::stype(), false);
    exprMap["./s<flag>late"]                             = std::make_pair(AstFlag::stype(), false);
    exprMap["../s/f/t<flag>late"]                        = std::make_pair(AstFlag::stype(), false);
    exprMap["/s/f/t<flag>late == 0"]                     = std::make_pair(AstEqual::stype(), true);
    exprMap["0 == /s/f/t<flag>late"]                     = std::make_pair(AstEqual::stype(), true);
    exprMap["/s/f/t<flag>late and /s/f/t<flag>late"]     = std::make_pair(AstAnd::stype(), false);
    exprMap["! /s/f/t<flag>late and ! /s/f/t<flag>late"] = std::make_pair(AstAnd::stype(), true);
    exprMap["! /s/f/t<flag>late"]                        = std::make_pair(AstNot::stype(), true);
    exprMap["/s/f/t<flag>late + 2 >= 2"]                 = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(/s/f/t<flag>late or 1)"]                   = std::make_pair(AstOr::stype(), true);
    exprMap["/<flag>late"]                               = std::make_pair(AstFlag::stype(), false);

    exprMap["/s/f/t<flag>zombie"]                            = std::make_pair(AstFlag::stype(), false);
    exprMap["./s<flag>zombie"]                               = std::make_pair(AstFlag::stype(), false);
    exprMap["../s/f/t<flag>zombie"]                          = std::make_pair(AstFlag::stype(), false);
    exprMap["/s/f/t<flag>zombie == 0"]                       = std::make_pair(AstEqual::stype(), true);
    exprMap["0 == /s/f/t<flag>zombie"]                       = std::make_pair(AstEqual::stype(), true);
    exprMap["/s/f/t<flag>zombie and /s/f/t<flag>zombie"]     = std::make_pair(AstAnd::stype(), false);
    exprMap["/s/f/t<flag>zombie or /s/f/t<flag>zombie"]      = std::make_pair(AstOr::stype(), false);
    exprMap["! /s/f/t<flag>zombie and ! /s/f/t<flag>zombie"] = std::make_pair(AstAnd::stype(), true);
    exprMap["! /s/f/t<flag>zombie"]                          = std::make_pair(AstNot::stype(), true);
    exprMap["/s/f/t<flag>zombie + 2 >= 2"]                   = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(/s/f/t<flag>zombie or 1)"]                     = std::make_pair(AstOr::stype(), true);

    exprMap["/s/f/t<flag>archived"]                              = std::make_pair(AstFlag::stype(), false);
    exprMap["./s<flag>archived"]                                 = std::make_pair(AstFlag::stype(), false);
    exprMap["../s/f/t<flag>archived"]                            = std::make_pair(AstFlag::stype(), false);
    exprMap["/s/f/t<flag>archived == 0"]                         = std::make_pair(AstEqual::stype(), true);
    exprMap["0 == /s/f/t<flag>archived"]                         = std::make_pair(AstEqual::stype(), true);
    exprMap["/s/f/t<flag>archived and /s/f/t<flag>archived"]     = std::make_pair(AstAnd::stype(), false);
    exprMap["/s/f/t<flag>archived or /s/f/t<flag>archived"]      = std::make_pair(AstOr::stype(), false);
    exprMap["! /s/f/t<flag>archived and ! /s/f/t<flag>archived"] = std::make_pair(AstAnd::stype(), true);
    exprMap["! /s/f/t<flag>archived"]                            = std::make_pair(AstNot::stype(), true);
    exprMap["/s/f/t<flag>archived + 2 >= 2"]                     = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(/s/f/t<flag>archived or 1)"]                       = std::make_pair(AstOr::stype(), true);

    exprMap[":VAR == 0"]                    = std::make_pair(AstEqual::stype(), true);
    exprMap[":VAR == 1"]                    = std::make_pair(AstEqual::stype(), false);
    exprMap[":VAR == /mc/main/ref:MC_STOP"] = std::make_pair(AstEqual::stype(), true);
    exprMap[":YMD - :YMD <= 5"]             = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YMD + :YMD <= 5"]             = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YMD * :YMD <= 5"]             = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YMD + 1 == 1"]                = std::make_pair(AstEqual::stype(), true);

    //
    // Notice: in the following trigger expressions, when a variable is referred (e.g. :VAR), it is evaluated to 0.
    // In this case, because of the DateTime instant nature of the comparison, value 0 represents 19700101T000000.
    //

    exprMap[":YYYYMMDDThhmmss == 19691231T235959"] = std::make_pair(AstEqual::stype(), false);
    exprMap[":YYYYMMDDThhmmss == 19700101T000000"] = std::make_pair(AstEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss == 19700101T000001"] = std::make_pair(AstEqual::stype(), false);

    exprMap["19691231T235959 == :YYYYMMDDThhmmss"] = std::make_pair(AstEqual::stype(), false);
    exprMap["19700101T000000 == :YYYYMMDDThhmmss"] = std::make_pair(AstEqual::stype(), true);
    exprMap["19700101T000001 == :YYYYMMDDThhmmss"] = std::make_pair(AstEqual::stype(), false);

    exprMap[":YYYYMMDDThhmmss <= 19691231T235959"] = std::make_pair(AstLessEqual::stype(), false);
    exprMap[":YYYYMMDDThhmmss <= 19700101T000000"] = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss <= 19700101T000001"] = std::make_pair(AstLessEqual::stype(), true);

    exprMap["19691231T235959 <= :YYYYMMDDThhmmss"] = std::make_pair(AstLessEqual::stype(), true);
    exprMap["19700101T000000 <= :YYYYMMDDThhmmss"] = std::make_pair(AstLessEqual::stype(), true);
    exprMap["19700101T000001 <= :YYYYMMDDThhmmss"] = std::make_pair(AstLessEqual::stype(), false);

    exprMap[":YYYYMMDDThhmmss >= 19691231T235959"] = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss >= 19700101T000000"] = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss >= 19700101T000001"] = std::make_pair(AstGreaterEqual::stype(), false);

    exprMap["19691231T235959 >= :YYYYMMDDThhmmss"] = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["19700101T000000 >= :YYYYMMDDThhmmss"] = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["19700101T000001 >= :YYYYMMDDThhmmss"] = std::make_pair(AstGreaterEqual::stype(), true);

    exprMap[":YYYYMMDDThhmmss + 1 == 19700101T000001"]   = std::make_pair(AstEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss - 1 == 19691231T235959"]   = std::make_pair(AstEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss + 1) == 19700101T000001"] = std::make_pair(AstEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss - 1) == 19691231T235959"] = std::make_pair(AstEqual::stype(), true);

    exprMap[":YYYYMMDDThhmmss + 1 == 19700101T000000 + 1"]     = std::make_pair(AstEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss - 1 == 19700101T000000 - 1"]     = std::make_pair(AstEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss + 1) == (19700101T000000 + 1)"] = std::make_pair(AstEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss - 1) == (19700101T000000 - 1)"] = std::make_pair(AstEqual::stype(), true);

    exprMap[":YYYYMMDDThhmmss + 1 >= 19700101T000000"]         = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss + 1 >= 19700101T000002"]         = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap[":YYYYMMDDThhmmss + 1 >= 19700101T000000 + 2"]     = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["(:YYYYMMDDThhmmss + 1) >= 19700101T000000"]       = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss + 1) >= 19700101T000002"]       = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["(:YYYYMMDDThhmmss + 1) >= (19700101T000000 + 2)"] = std::make_pair(AstGreaterEqual::stype(), false);

    exprMap[":YYYYMMDDThhmmss <= 19700101T000001 + 60"]          = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss >= 19700101T000001 + 60"]          = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap[":YYYYMMDDThhmmss <= (19700101T000001 + 60)"]        = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss >= (19700101T000001 + 60)"]        = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap[":YYYYMMDDThhmmss + 60 <= 19700101T000001"]          = std::make_pair(AstLessEqual::stype(), false);
    exprMap[":YYYYMMDDThhmmss + 60 >= 19700101T000001"]          = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss + 60) <= 19700101T000001"]        = std::make_pair(AstLessEqual::stype(), false);
    exprMap["(:YYYYMMDDThhmmss + 60) >= 19700101T000001"]        = std::make_pair(AstGreaterEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss + 60 <= 19700101T000001 + 60"]     = std::make_pair(AstLessEqual::stype(), true);
    exprMap[":YYYYMMDDThhmmss + 60 >= 19700101T000001 + 60"]     = std::make_pair(AstGreaterEqual::stype(), false);
    exprMap["(:YYYYMMDDThhmmss + 60) <= (19700101T000001 + 60)"] = std::make_pair(AstLessEqual::stype(), true);
    exprMap["(:YYYYMMDDThhmmss + 60) >= (19700101T000001 + 60)"] = std::make_pair(AstGreaterEqual::stype(), false);

    int parse_failure = 0;
    int ast_failure   = 0;
    // std::pair<string, std::pair<string,bool> > p;
    for (const auto& p : exprMap) {

        // cout << "parsing: " << p.first << "\n";
        ExprParser theExprParser(p.first);
        std::string errorMsg;
        bool ok = theExprParser.doParse(errorMsg);
        if (!ok) {
            parse_failure++;
        }
        ECF_CHECKM(ok, errorMsg + "failed for " + p.first);

        if (ok) {
            std::string expectedRootType  = p.second.first;
            bool expectedEvaluationResult = p.second.second;

            Ast* top = theExprParser.getAst();
            if (!top) {
                ast_failure++;
            }
            ECF_CHECKM(top, "No abstract syntax tree " + p.first);
            if (top) {
                ECF_CHECKM(top->left(), "No root created " + p.first);
                ECF_CHECKM(top->left()->isRoot() || top->left()->is_attribute(),
                           "First child of top should be a root or attribute " + p.first);
                ECF_CHECKM(top->left()->is_evaluateable(),
                           {"expected ast to be evaluatable. found: ", top->left()->type(), " ", p.first});
                ECF_CHECKM(top->left()->type() == expectedRootType || top->left()->type() == "variable",
                           {"expected root type '",
                            expectedRootType,
                            "' or 'variable' but found '",
                            top->left()->type(),
                            "' ",
                            p.first});
                ECF_CHECKM(
                    expectedEvaluationResult == top->evaluate(),
                    {"evaluation not as expected for:\n", p.first, "\n", ecf::as_string(*top, PrintStyle::DEFS)});

                std::string error_msg;
                ECF_CHECKM(top->check(error_msg),
                           {error_msg, ":  Check failed for ", ecf::as_string(*top, PrintStyle::DEFS)});

                std::string why;
                top->why(why);
                // cout << "why: " << p.first << " -> " << why << "\n";
                if (top->evaluate()) {
                    ECF_CHECKM(why.empty(), {"Expected why to be empty when expression evaluates: ", p.first});
                }
                else {
                    ECF_CHECKM(!why.empty(), {"When ast does not evaluate we expect to find why: ", p.first});
                }
            }
        }
    }
    ECF_REQUIREM(parse_failure == 0 && ast_failure == 0,
                 {"Found failures parse_failure:", parse_failure, " ast failure:", ast_failure});
}

///
/// @brief Verifies the root operator, the result and the value of arithmetic expressions, with an undefined variable
///        taken as zero.
///
ECF_TEST_CASE(test_parser_arithmetic_expressions) {
    // map key      = expression
    // map value[0] = expected type of the root abstract syntax tree
    // map value[1] = expected evaluation result
    // map value[2] = expected value

    std::map<std::string, std::tuple<std::string, bool, int>> expressions;

    expressions["10 + 1"]  = std::make_tuple(AstPlus::stype(), true, 11);
    expressions["10 - 1"]  = std::make_tuple(AstMinus::stype(), true, 9);
    expressions["10 * 10"] = std::make_tuple(AstMultiply::stype(), true, 100);
    expressions["10 / 10"] = std::make_tuple(AstDivide::stype(), true, 1);
    expressions["11 % 10"] = std::make_tuple(AstModulo::stype(), true, 1);

    // Note: in the following expressions, `:VAR` is considered a nonexistent variable and evaluates to 0
    expressions[":VAR + 1"]  = std::make_tuple(AstPlus::stype(), true, 1);
    expressions[":VAR - 1"]  = std::make_tuple(AstMinus::stype(), true, -1);
    expressions[":VAR * 10"] = std::make_tuple(AstMultiply::stype(), true, 0);
    expressions[":VAR / 10"] = std::make_tuple(AstDivide::stype(), true, 0);
    expressions[":VAR % 10"] = std::make_tuple(AstModulo::stype(), true, 0);

    int parse_failure = 0;
    int ast_failure   = 0;
    for (const auto& p : expressions) {
        auto expression = p.first;

        ExprParser parser(expression);

        std::string errorMsg;
        if (bool ok = parser.doParse(errorMsg); !ok) {
            parse_failure++;
            ECF_CHECKM(ok, errorMsg + "failed for " + expression);
        }
        else {
            auto expected_type   = std::get<0>(p.second);
            auto expected_result = std::get<1>(p.second);
            auto expected_value  = std::get<2>(p.second);

            if (Ast* top = parser.getAst(); !top) {
                ast_failure++;
                ECF_CHECKM(top, "No abstract syntax tree for " + expression);
            }
            else {
                ECF_CHECKM(top->left(), "No root created for " + expression);
                ECF_CHECKM(top->left()->isRoot() || top->left()->is_attribute(),
                           "First child of top should be a root or attribute for " + expression);
                ECF_CHECKM(top->left()->is_evaluateable(),
                           {"expected ast to be evaluatable. found: ", top->left()->type(), " ", expression});
                ECF_CHECKM(top->left()->type() == expected_type || top->left()->type() == "variable",
                           {"expected root type '",
                            expected_type,
                            "' or 'variable' but found '",
                            top->left()->type(),
                            "' ",
                            expression});

                auto actual_result = top->evaluate();
                ECF_CHECKM(expected_result == actual_result,
                           {"evaluation result for: ",
                            expression,
                            "\n  expected: ",
                            expected_result,
                            "\n  actual: ",
                            actual_result,
                            "\n\n",
                            ecf::as_string(*top, PrintStyle::DEFS)});

                auto actual_value = top->value();
                ECF_CHECKM(expected_value == actual_value,
                           {"evaluation value for: ",
                            expression,
                            "\n  expected: ",
                            expected_value,
                            "\n  obtained: ",
                            actual_value});

                std::string error_msg;
                ECF_CHECKM(top->check(error_msg),
                           {error_msg, ":  Check failed for ", ecf::as_string(*top, PrintStyle::DEFS)});

                std::string why;
                top->why(why);
                if (top->evaluate()) {
                    ECF_CHECKM(why.empty(), {"Expected why to be empty when expression evaluates: ", p.first});
                }
                else {
                    ECF_CHECKM(!why.empty(), {"When ast does not evaluate we expect to find why: ", p.first});
                }
            }
        }
    }
    ECF_REQUIREM(parse_failure == 0 && ast_failure == 0,
                 {"Found failures parse_failure:", parse_failure, " ast failure:", ast_failure});
}

///
/// @brief Verifies that cal::date_to_julian and cal::julian_to_date convert dates in triggers, also a date with the
///        hour and an unresolved one.
///
ECF_TEST_CASE(test_trigger_functions) {
    // The map key  = trigger expression,
    // value.first  = type of the expected root abstract syntax tree
    // value.second = result of expected evaluation
    std::map<std::string, std::pair<std::string, bool>> exprMap;

    exprMap["cal::date_to_julian(A:x) == 0"]                          = std::make_pair(AstEqual::stype(), true);
    exprMap["cal::date_to_julian( 0 ) == cal::date_to_julian( 0 )"]   = std::make_pair(AstEqual::stype(), true);
    exprMap["cal::date_to_julian( 0 ) == cal::date_to_julian( A:x )"] = std::make_pair(AstEqual::stype(), true);
    exprMap["2457620 == cal::date_to_julian( 20160819 )"]             = std::make_pair(AstEqual::stype(), true);
    exprMap["20160819 == cal::julian_to_date( 2457620 )"]             = std::make_pair(AstEqual::stype(), true);

    // test 10 digit integer, ie yyyymmddhh
    exprMap["2457620 == cal::date_to_julian( 2016081912 )"] = std::make_pair(AstEqual::stype(), true);

    int parse_failure = 0;
    int ast_failure   = 0;
    for (std::pair<std::string, std::pair<std::string, bool>> p : exprMap) {

        // cout << "parsing: " << p.first << "\n";
        ExprParser theExprParser(p.first);
        std::string errorMsg;
        bool ok = theExprParser.doParse(errorMsg);
        if (!ok) {
            parse_failure++;
        }
        ECF_CHECKM(ok, errorMsg + "failed for " + p.first);

        if (ok) {
            std::string expectedRootType  = p.second.first;
            bool expectedEvaluationResult = p.second.second;

            Ast* top = theExprParser.getAst();
            if (!top) {
                ast_failure++;
            }
            ECF_CHECKM(top, "No abstract syntax tree " + p.first);
            if (top) {
                ECF_CHECKM(top->left(), "No root created " + p.first);
                ECF_CHECKM(top->left()->isRoot() || top->left()->is_attribute(),
                           "First child of top should be a root or attribute " + p.first);
                ECF_CHECKM(top->left()->is_evaluateable(),
                           {"expected ast to be evaluatable. found: ", top->left()->type(), " ", p.first});
                ECF_CHECKM(top->left()->type() == expectedRootType || top->left()->type() == "variable",
                           {"expected root type '",
                            expectedRootType,
                            "' or 'variable' but found '",
                            top->left()->type(),
                            "' ",
                            p.first});
                ECF_CHECKM(
                    expectedEvaluationResult == top->evaluate(),
                    {"evaluation not as expected for:\n", p.first, "\n", ecf::as_string(*top, PrintStyle::DEFS)});

                std::string error_msg;
                ECF_CHECKM(top->check(error_msg),
                           {error_msg, ":  Check failed for ", ecf::as_string(*top, PrintStyle::DEFS)});

                std::string why;
                top->why(why);
                // cout << "why: " << p.first << " -> " << why << "\n";
                if (top->evaluate()) {
                    ECF_CHECKM(why.empty(), {"Expected why to be empty when expression evaluates: ", p.first});
                }
                else {
                    ECF_CHECKM(!why.empty(), {"When ast does not evaluate we expect to find why: ", p.first});
                }
            }
        }
    }
    ECF_REQUIREM(parse_failure == 0 && ast_failure == 0,
                 {"Found failures parse_failure:", parse_failure, " ast failure:", ast_failure});
}

///
/// @brief Verifies that cal::date_to_julian in a trigger accepts the date repeat of a suite, leaving no reason for the
///        task to be held.
///
ECF_TEST_CASE(test_date_to_julian_with_repeat_YMD) {
    Defs theDefs;
    suite_ptr suite = theDefs.add_suite("s1");
    suite->addRepeat(RepeatDate("YMD", 20170101, 20180101, 1));
    task_ptr t1 = suite->add_task("t1");
    t1->add_trigger("2457755 == cal::date_to_julian( /s1:YMD )");
    theDefs.beginAll();

    std::string err_msg, warn_msg;
    theDefs.check(err_msg, warn_msg);
    ECF_REQUIREM(err_msg.empty() && warn_msg.empty(),
                 {"Expected no errors but found ", err_msg, "\nexpected no warnings but found: ", warn_msg});

    // make sure we can resolve /s1:YMD if this the case bottom_up_why should return vector of size 0
    std::vector<std::string> theReasonWhy;
    t1->bottom_up_why(theReasonWhy);
    ECF_CHECKM(theReasonWhy.empty(), "When all is well expected empty reason vec");

    // be more flexible, of vector is returned we should not get: variable-not-found
    for (auto& i : theReasonWhy) {
        std::cout << i << "\n";
        ECF_CHECKM(i.find("variable-not-found") == std::string::npos, {"Variable YMD not found: ", i});
    }
}

///
/// @brief Verifies that the Julian day functions of triggers agree with Boost from 1 January to 30 December 2017, for
///        dates with and without the hour.
///
ECF_TEST_CASE(test_trigger_functions_with_boost_date) {
    // The map key  = trigger expression,
    // value.first  = type of the expected root abstract syntax tree
    // value.second = result of expected evaluation
    std::map<std::string, std::pair<std::string, bool>> exprMap;

    auto startDate = boost::gregorian::date(2017, 1, 1);
    auto endDate   = boost::gregorian::date(2017, 12, 31);
    while (startDate != endDate) {
        long julian_day                    = startDate.julian_day();
        std::string str_julian_day         = ecf::convert_to<std::string>(julian_day);
        std::string eight_digit_iso_string = to_iso_string(startDate);
        std::string expr = str_julian_day + " ==  cal::date_to_julian(" + eight_digit_iso_string + ")";
        exprMap[expr]    = std::make_pair(AstEqual::stype(), true);

        std::string ten_digit_string = eight_digit_iso_string + "12";
        expr                         = str_julian_day + " ==  cal::date_to_julian(" + ten_digit_string + ")";
        exprMap[expr]                = std::make_pair(AstEqual::stype(), true);

        std::string expr2 = to_iso_string(startDate) + " == cal::julian_to_date(" + str_julian_day + ")";
        exprMap[expr2]    = std::make_pair(AstEqual::stype(), true);
        startDate += boost::gregorian::days(1);
    }

    int parse_failure = 0;
    int ast_failure   = 0;
    for (std::pair<std::string, std::pair<std::string, bool>> p : exprMap) {

        // cout << "parsing: " << p.first << "\n";
        ExprParser theExprParser(p.first);
        std::string errorMsg;
        bool ok = theExprParser.doParse(errorMsg);
        if (!ok) {
            parse_failure++;
        }
        ECF_CHECKM(ok, errorMsg + "failed for " + p.first);

        if (ok) {
            std::string expectedRootType  = p.second.first;
            bool expectedEvaluationResult = p.second.second;

            Ast* top = theExprParser.getAst();
            if (!top) {
                ast_failure++;
            }
            ECF_CHECKM(top, "No abstract syntax tree " + p.first);
            if (top) {
                ECF_CHECKM(top->left(), "No root created " + p.first);
                ECF_CHECKM(top->left()->isRoot() || top->left()->is_attribute(),
                           "First child of top should be a root or attribute " + p.first);
                ECF_CHECKM(top->left()->is_evaluateable(),
                           {"expected ast to be evaluatable. found: ", top->left()->type(), " ", p.first});
                ECF_CHECKM(top->left()->type() == expectedRootType || top->left()->type() == "variable",
                           {"expected root type '",
                            expectedRootType,
                            "' or 'variable' but found '",
                            top->left()->type(),
                            "' ",
                            p.first});
                ECF_CHECKM(
                    expectedEvaluationResult == top->evaluate(),
                    {"evaluation not as expected for:\n", p.first, "\n", ecf::as_string(*top, PrintStyle::DEFS)});

                std::string error_msg;
                ECF_CHECKM(top->check(error_msg),
                           {error_msg, ":  Check failed for ", ecf::as_string(*top, PrintStyle::DEFS)});
            }
        }
    }
    ECF_REQUIREM(parse_failure == 0 && ast_failure == 0,
                 {"Found failures parse_failure:", parse_failure, " ast failure:", ast_failure});
}

///
/// @brief Verifies that a division or modulo by zero in a trigger evaluates to zero, and is reported as an error by the
///        check.
///
ECF_TEST_CASE(test_trigger_expression_divide_by_zero) {
    // The map key  = trigger expression,
    // value.first  = type of the expected root abstract syntax tree
    // value.second = result of expected evaluation
    std::map<std::string, std::pair<std::string, bool>> exprMap;

    // Divide by zero or modulo by zero would lead to run-time crash
    // However the Ast::evaluate() checks for this, and return zero for the whole expression i.e ./a:YMD % 0 returns 0
    exprMap["./a:YMD % 0 == 0"] = std::make_pair(AstEqual::stype(), true);
    exprMap["./a:YMD / 0 == 0"] = std::make_pair(AstEqual::stype(), true);
    exprMap[":YMD % 0 == 0"]    = std::make_pair(AstEqual::stype(), true);
    exprMap[":YMD / 0 == 0"]    = std::make_pair(AstEqual::stype(), true);

    // std::pair<string, std::pair<string,bool> > p;
    for (const auto& p : exprMap) {

        ExprParser theExprParser(p.first);
        std::string errorMsg;
        bool ok = theExprParser.doParse(errorMsg);
        ECF_REQUIREM(ok, errorMsg);

        std::string expectedRootType  = p.second.first;
        bool expectedEvaluationResult = p.second.second;

        Ast* top = theExprParser.getAst();
        ECF_REQUIREM(top, "No abstract syntax tree");
        ECF_CHECKM(top->left(), "No root created");
        ECF_CHECKM(top->left()->isRoot(), "First child of top should be a root");
        ECF_CHECKM(top->left()->type() == expectedRootType,
                   {"expected root type ", expectedRootType, " but found ", top->left()->type()});
        ECF_CHECKM(expectedEvaluationResult == top->evaluate(),
                   {"evaluation not as expected for ", ecf::as_string(*top, PrintStyle::DEFS)});

        // expect check to fail, due to divide/modulo by zero
        std::string error_msg;
        ECF_CHECKM(!top->check(error_msg), {error_msg, ":  Check failed for ", ecf::as_string(*top, PrintStyle::DEFS)});
    }
}

///
/// @brief Verifies that malformed expressions are rejected, such as those with a wrong operator, an invalid path or an
///        unbalanced bracket.
///
ECF_TEST_CASE(test_parser_bad_expressions) {
    using namespace std::string_literals;
    std::vector expressions = {"/s/f/t<flag>restored"s,
                               "a <= complete"s,
                               "a >= complete"s,
                               "a = complete"s,
                               "a e complete"s,
                               "a=complete"s,
                               "a ! complete"s,
                               "a==complet e"s,
                               "a eq complet e"s,
                               "a::eventname"s,
                               "a:eventname =  set"s,
                               "a:eventname == "s,
                               "a:eventname !  set"s,
                               "a:eventname ! = set"s,
                               "a:eventname %"s,
                               "a:event <= set"s,
                               "a:event >= set"s,
                               "a:event >= clear"s,
                               "a:event >= fred"s,
                               "a:metername  100"s,
                               ". == complete"s,
                               "/ == complete"s,
                               ". == error"s,
                               "./ == error"s,
                               ".a == error"s,
                               ".a == unknown"s,
                               ".a/. == unknown"s,
                               ".a/b == queued"s,
                               "./a/b/ == active"s,
                               "..a == complete"s,
                               ".../a == complete"s,
                               "../.../a == complete"s,
                               ".. /a == complete"s,
                               "../.. /a == complete"s,
                               "../../.a == complete"s,
                               "..a/b == aborted"s,
                               "..a/b/c == aborted"s,
                               "a == complete and"s,
                               "a %"s,
                               "(a == complete   b == complete)"s,
                               "a == complete and  b == complete)"s,
                               "(a == complete and  b == complete"s,
                               "(a = complete and b = complete or c = complete)"s,
                               "(a erro complete and b == complete) or nodepath:eventname"s,
                               "(a == complete and b == complete or (a == complete and b == complete)"s,
                               // triggers that do not make sense in the operational suites
                               "../../../legA/fc/pf/01 eq complete eq complete"s,
                               "/mofc/mon/hind/14/back == complete or %s:DOW ne 5"s, // ECFLOW-888
                               ":VAR eq 20001332T257890"s};

    for (const auto& expression : expressions) {

        ExprParser theExprParser(expression);
        std::string error;
        auto actual = theExprParser.doParse(error);
        ECF_CHECKM(!actual, {expression, " expected to fail "});
    }
}

///
/// @brief Verifies that an expression is rejected when a word operator, such as and, or, eq or ge, is attached to an
///        operand.
///
ECF_TEST_CASE(test_parser_with_attached_tokens) {
    // ECFLOW-2112:
    // A word operator (and/or/eq/ne/ge/gt/le/lt) must be a token in its own right, i.e. surrounded by
    // whitespace/brackets. When it is "attached"/glued to an adjacent operand it forms a single identifier
    // (e.g. 'completeand', '515and', 'andb') which silently changes the meaning of the expression.
    // These expressions must be rejected by the parser.

    using namespace std::string_literals;
    std::vector expressions = {
        // ---- The exact malformed expressions observed in operational checkpoints (ECFLOW-2112) ----
        ":TIME ge 515and :ECF_DATE gt :YMD"s,
        ":TIME ge 1115and :ECF_DATE gt :YMD"s,
        "input eq completeand ( ( ../lag:YMD + 5) ge ../prep:YMD)"s,

        // ---- 'and' attached to the preceding operand ----
        "a == completeand b == complete"s, // node state glued to 'and'
        "a eq completeand b eq complete"s, // word operators + state glued to 'and'
        "1 == 1and 2 == 2"s,               // integer glued to 'and'
        "a:value == 10and b:value == 20"s, // integer glued to 'and'

        // ---- 'and' attached to the following operand ----
        "a == complete andb == complete"s, // 'and' glued to node
        "a == complete and2 == 2"s,        // 'and' glued to integer

        // ---- 'or' attached to an operand ----
        "a == completeor b == complete"s, // node state glued to 'or'
        "a == complete orb == complete"s, // 'or' glued to node
        "1 == 1or 2 == 2"s,               // integer glued to 'or'

        // ---- word comparison operators glued to an operand ----
        "aeq complete"s,                      // 'eq' glued to left operand
        "a eqcomplete"s,                      // 'eq' glued to right operand
        ":TIME ge515 and :ECF_DATE gt :YMD"s, // 'ge' glued to integer
        "a ne completeand b == complete"s,    // 'ne'/state glued to 'and'

        // ---- symbolic '==' interacting with a glued word operator ----
        "a == completeand"s,                  // trailing glued 'and' after equality
        "a == b == completeor c == complete"s // 'or' glued to state after chained '=='
    };

    for (const auto& expression : expressions) {

        ExprParser theExprParser(expression);
        std::string error;
        auto actual = theExprParser.doParse(error);
        ECF_CHECKM(!actual, {expression, " expected to fail (ECFLOW-2112 attached tokens)"});
    }
}

///
/// @brief Expressions parsed by several threads at once, while the cache of parsed expressions is cleared (as a
///        restore of definitions does), are each parsed whole.
///
ECF_TEST_CASE(test_concurrent_parsing) {
    ExprDuplicate reclaim_cloned_ast_memory;

    const std::vector<std::string> expressions{"a == complete",
                                               "/s/f/t == complete and ./b:ev",
                                               "(a:m ge 3 or b == aborted) and not c == active",
                                               "cal::date_to_julian(20261215) > 0"};
    std::atomic<int> failures{0};
    std::atomic<bool> parsing{true};

    std::thread clearer([&parsing] {
        while (parsing) {
            ExprDuplicate clear; // cleared on destruction
        }
    });
    std::vector<std::thread> parsers;
    for (int p = 0; p < 4; ++p) {
        parsers.emplace_back([&expressions, &failures] {
            for (int i = 0; i < 300; ++i) {
                for (const auto& expression : expressions) {
                    ExprParser parser(expression);
                    std::string error;
                    if (!parser.doParse(error) || parser.getAst() == nullptr || parser.getAst()->left() == nullptr) {
                        ++failures;
                    }
                }
            }
        });
    }
    for (auto& parser : parsers) {
        parser.join();
    }
    parsing = false;
    clearer.join();

    ECF_CHECK_EQUAL(failures.load(), 0);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
