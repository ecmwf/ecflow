// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestSuites.hpp"

#include <array>

#include <QByteArray>

int run_test_attributes(int argc, char** argv);
int run_test_menus(int argc, char** argv);
int run_test_persona(int argc, char** argv);
int run_test_routing(int argc, char** argv);
const QMetaObject* meta_test_attributes();
const QMetaObject* meta_test_menus();
const QMetaObject* meta_test_persona();
const QMetaObject* meta_test_routing();

const std::vector<TestSuite>& test_suites() {
    static const std::vector<TestSuite> suites{{meta_test_attributes(), run_test_attributes},
                                               {meta_test_menus(), run_test_menus},
                                               {meta_test_persona(), run_test_persona},
                                               {meta_test_routing(), run_test_routing}};
    return suites;
}

namespace {

/// Whether an option of Qt Test takes the next argument as its value (the options of QTest::qExec, and -platform of
/// the application)
bool takes_value(const char* argument) {
    static constexpr std::array options = {"-o",
                                           "-maxwarnings",
                                           "-eventdelay",
                                           "-keydelay",
                                           "-mousedelay",
                                           "-seed",
                                           "-platform",
                                           "-perfcounter",
                                           "-minimumvalue",
                                           "-minimumtotal",
                                           "-iterations",
                                           "-median"};
    for (const char* option : options) {
        if (QByteArray(argument) == option) {
            return true;
        }
    }
    return false;
}

/// Whether a class holds the test function named by an argument (`name` or `name:data`)
bool holds(const QMetaObject* meta, const char* argument) {
    QByteArray name(argument);
    if (const auto colon = name.indexOf(':'); colon >= 0) {
        name.truncate(colon);
    }
    return !name.isEmpty() && meta->indexOfSlot((name + "()").constData()) >= 0;
}

} // namespace

std::optional<std::vector<char*>> arguments_for(const TestSuite& suite, int argc, char** argv) {
    std::vector<char*> arguments{argv[0]};
    bool selected = false;
    bool mine     = false;
    for (int i = 1; i < argc; ++i) {
        if (takes_value(argv[i])) {
            // The option and its value, which is never a selection, given to every class
            arguments.push_back(argv[i]);
            if (i + 1 < argc) {
                arguments.push_back(argv[++i]);
            }
            continue;
        }
        bool function = false;
        for (const auto& other : test_suites()) {
            function = function || holds(other.meta, argv[i]);
        }
        if (!function) {
            arguments.push_back(argv[i]);
        }
        else {
            selected = true;
            if (holds(suite.meta, argv[i])) {
                mine = true;
                arguments.push_back(argv[i]);
            }
        }
    }
    if (selected && !mine) {
        return std::nullopt;
    }
    return arguments;
}
