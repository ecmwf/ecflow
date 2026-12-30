// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iostream>
#include <map>
#include <string>

#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/ExprDuplicate.hpp"
#include "ecflow/node/ExprParser.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

// DEBUG AID: to see the expression tree, invert the expected evaluation
//            so that test fail's

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_SingleExprParse)

///
/// @brief Verifies that comparisons with an undefined variable of the same node are parsed to the expected type of root
///        and evaluate as if the variable were zero.
///
ECF_TEST_CASE(test_single_expression) {
    // Duplicate AST are held in a static map. Delete them, to avoid ASAN complaining
    ExprDuplicate reclaim_cloned_ast_memory;

    // The map key = trigger expression,
    // value.first  = type of expected root abstract syntax tree
    // value.second = result of expected evaluation
    std::map<std::string, std::pair<std::string, bool>> exprMap;

    exprMap[":var == 0"] = std::make_pair(AstEqual::stype(), true);
    exprMap[":var != 1"] = std::make_pair(AstNotEqual::stype(), true);

    for (std::pair<std::string, std::pair<std::string, bool>> p : exprMap) {

        ExprParser theExprParser(p.first);
        std::string errorMsg;
        bool ok = theExprParser.doParse(errorMsg);
        ECF_REQUIREM(ok, errorMsg);

        std::string expectedRootType  = p.second.first;
        bool expectedEvaluationResult = p.second.second;

        Ast* top = theExprParser.getAst();
        ECF_REQUIREM(top, "No abstract syntax tree");
        ECF_REQUIREM(top->left(), "No root created");
        ECF_REQUIREM(top->left()->isRoot() || top->left()->is_attribute(),
                     "First child of top should be a root or attribute " + p.first);
        ECF_REQUIREM(top->left()->is_evaluateable(),
                     {"expected ast to be evaluatable. found: ", top->left()->type(), " ", p.first});
        ECF_REQUIREM(
            top->left()->type() == expectedRootType || top->left()->type() == "variable",
            {"expected root type ", expectedRootType, " or 'variable' but found ", top->left()->type(), " ", p.first});
        {
            std::ostringstream ss;
            top->print_flat(ss);
            std::string print_flat = ss.str();
            std::cout << print_flat << "\n";
            ECF_REQUIREM(expectedEvaluationResult == top->evaluate(),
                         {"evaluation not as expected for:\n",
                          p.first,
                          "\n",
                          print_flat,
                          "\n",
                          ecf::as_string(*top, PrintStyle::DEFS)});
        }
        std::cout << ecf::as_string(*top, PrintStyle::DEFS) << "\n";

        std::string why;
        top->why(why);
        std::cout << "why: " << why << "\n";
    }
}

// ECF_TEST_CASE( test_expression_read_from_file )
//{
//
//    std::string filename = "${ECF_TEST_DEFS_DIR}/triggers.list";
//    std::ifstream the_file(filename.c_str(),std::ios_base::in);
//    ECF_REQUIREM(the_file,{"file ", filename, "not found"});
//
//    int  i = 0;
//    string line;
//    while ( std::getline(the_file,line) ) {
//       i++;
//       // cout << i << ": " << line << "\n";
//       ExprParser theExprParser(line);
//       std::string errorMsg;
//       bool ok = theExprParser.doParse(errorMsg);
//       ECF_CHECKM(ok,{errorMsg, " line: ", i} );
//
//       if (ok) {
//          Ast* top = theExprParser.getAst();
//          ECF_REQUIREM( top ,"No abstract syntax tree " + line);
//          ECF_REQUIREM( top->left() ,"No root created " + line);
//          ECF_REQUIREM( top->left()->isRoot() || top->left()->is_attribute() ,"First child of top should be a
//          root or variable " + line);
//          //top->print_flat(ss);
//       }
//    }
//
//    ExprDuplicate reclaim_cloned_ast_memory;
//    cout << " read " << i << " expressions\n";
// }

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
