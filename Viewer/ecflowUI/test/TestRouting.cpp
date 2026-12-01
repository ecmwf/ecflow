// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <optional>
#include <string>
#include <vector>

#include <QtTest>

#include "TestSuites.hpp"

///
/// @brief Checks how the arguments of the test executable are given to its test classes.
///
class TestRouting : public QObject {
    Q_OBJECT

private:
    ///
    /// @brief Returns the arguments given to the class holding a test function, for a command line.
    ///
    /// @param[in] function A test function of the class.
    /// @param[in] line The arguments of the command line, after the name of the executable.
    /// @return The arguments given to the class, after the name of the executable; no value when it is not run.
    ///
    static std::optional<std::vector<std::string>> routed(const char* function, std::vector<std::string> line) {
        line.insert(line.begin(), "u_ui");
        std::vector<char*> argv;
        for (auto& argument : line) {
            argv.push_back(argument.data());
        }
        for (const auto& suite : test_suites()) {
            if (suite.meta->indexOfSlot((std::string(function) + "()").c_str()) >= 0) {
                if (auto arguments = arguments_for(suite, static_cast<int>(argv.size()), argv.data()); arguments) {
                    return std::vector<std::string>(arguments->begin() + 1, arguments->end());
                }
                return std::nullopt;
            }
        }
        QTest::qFail((std::string("No class holds ") + function).c_str(), __FILE__, __LINE__);
        return std::nullopt;
    }

    using Arguments = std::optional<std::vector<std::string>>;

private Q_SLOTS:
    void every_class_runs_without_a_selection() {
        QCOMPARE(routed("labels_are_found_by_type_name_and_value", {}), Arguments(std::vector<std::string>{}));
        QCOMPARE(routed("the_type_is_registered", {"-silent"}), Arguments(std::vector<std::string>{"-silent"}));
    }

    void a_selected_function_reaches_its_class_only() {
        QCOMPARE(routed("the_type_is_registered", {"the_type_is_registered"}),
                 Arguments(std::vector<std::string>{"the_type_is_registered"}));
        QCOMPARE(routed("labels_are_found_by_type_name_and_value", {"the_type_is_registered"}), Arguments());
        QCOMPARE(routed("the_type_is_registered", {"the_type_is_registered:data", "-v2"}),
                 Arguments(std::vector<std::string>{"the_type_is_registered:data", "-v2"}));
    }

    void the_value_of_an_option_is_not_a_selection() {
        // A log file named as a test function selects nothing: every class runs, each with the option
        for (const char* option :
             {"-o", "-maxwarnings", "-eventdelay", "-keydelay", "-mousedelay", "-seed", "-platform"}) {
            const Arguments expected(std::vector<std::string>{option, "the_type_is_registered"});
            QCOMPARE(routed("labels_are_found_by_type_name_and_value", {option, "the_type_is_registered"}), expected);
            QCOMPARE(routed("the_type_is_registered", {option, "the_type_is_registered"}), expected);
        }
        // ... and a selection after it still selects
        QCOMPARE(routed("labels_are_found_by_type_name_and_value", {"-o", "out.txt", "the_type_is_registered"}),
                 Arguments());
    }
};

int run_test_routing(int argc, char** argv) {
    TestRouting test;
    return QTest::qExec(&test, argc, argv);
}

const QMetaObject* meta_test_routing() {
    return &TestRouting::staticMetaObject;
}

#include "TestRouting.moc"
