// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <QApplication>

#include "TestSuites.hpp"

///
/// @brief Runs every test class of ecFlowUI, in turn, in one application.
///
/// @details Functions selected on the command line (as Qt Test takes them, `name` or `name:data`) are given to the
///          class that holds them only, and a class holding none of them is not run; options reach every class.
///
int main(int argc, char** argv) {
    QApplication application(argc, argv);
    int failed = 0;
    for (const auto& suite : test_suites()) {
        if (auto arguments = arguments_for(suite, argc, argv); arguments) {
            failed += suite.run(static_cast<int>(arguments->size()), arguments->data());
        }
    }
    return failed;
}
