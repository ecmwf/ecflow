// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <iostream>
#include <string>

#include <boost/program_options.hpp>

#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_ProgramOptions)

///
/// @brief Verifies that a program option with an empty implicit value is empty when given without a value, and
///        otherwise takes the value given.
///
ECF_TEST_CASE(test_program_options_implicit_value) {
    namespace po = boost::program_options;

    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help", "produce help message")(
        "arg1", po::value<std::string>()->implicit_value(std::string{}), "optional arg1 description");

    {
        std::array argv = {"test_program_options_implicit_value", "--help", "--arg1"};

        po::variables_map vm;
        po::store(po::parse_command_line(argv.size(), argv.data(), desc), vm); // populate variable map
        po::notify(vm);                                                        // raise any errors

        ECF_CHECKM(vm.count("help"), "Expected help");
        ECF_CHECKM(vm.count("arg1"), "Expected arg1");
        ECF_CHECKM(vm["arg1"].as<std::string>() == "", "Expected arg1 to be empty");
    }
    {
        std::array argv = {"test_program_options_implicit_value", "--arg1=11"};

        po::variables_map vm;
        po::store(po::parse_command_line(argv.size(), argv.data(), desc), vm);
        po::notify(vm);

        ECF_CHECKM(vm.count("arg1"), "Expected arg1");
        ECF_CHECKM(vm["arg1"].as<std::string>() == "11",
                   {"Expected arg1 with value of 11 but found ", vm["arg1"].as<std::string>()});
    }
}

///
/// @brief Verifies that a multitoken program option collects all the values that follow it.
///
ECF_TEST_CASE(test_program_options_multitoken) {
    namespace po = boost::program_options;

    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help", "produce help message")(
        "arg1", po::value<std::vector<std::string>>()->multitoken(), "arg1 description");

    std::array argv = {"test_program_options_multitoken", "--help", "--arg1", "a", "b"};

    po::variables_map vm;
    po::store(po::parse_command_line(argv.size(), argv.data(), desc), vm);
    po::notify(vm);

    ECF_CHECKM(vm.count("help"), "Expected help");
    ECF_CHECKM(vm.count("arg1"), "Expected arg1");

    std::vector<std::string> expected;
    expected.emplace_back("a");
    expected.emplace_back("b");
    ECF_CHECKM(vm["arg1"].as<std::vector<std::string>>() == expected, "multi-token not as expected");
}

///
/// @brief Verifies that a multitoken program option collects values starting with a dash, such as -1 and -w, when short
///        options are disabled.
///
ECF_TEST_CASE(test_program_options_multitoken_with_negative_values) {
    namespace po = boost::program_options;

    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help", "produce help message")(
        "arg1", po::value<std::vector<std::string>>()->multitoken(), "arg1 description");

    std::array argv{"test_program_options_multitoken_1", "--help", "--arg1", "-1", "-w"};

    //  --alter delete cron -w 0,1 10:00 /s1     # -w treated as option
    //  --alter=/s1 change meter name -1         # -1 treated as option
    // Note: negative numbers get treated as options: i.e trying to change meter value to a negative number
    //  To avoid negative numbers from being treated as option use, we need to change command line style:
    //       po::command_line_style::unix_style ^ po::command_line_style::allow_short

    po::variables_map vm;
    po::store(
        po::parse_command_line(
            argv.size(), argv.data(), desc, po::command_line_style::unix_style ^ po::command_line_style::allow_short),
        vm);
    po::notify(vm);

    ECF_CHECKM(vm.count("help"), "Expected help");
    ECF_CHECKM(vm.count("arg1"), "Expected arg1");

    std::vector<std::string> expected;
    expected.emplace_back("-1");
    expected.emplace_back("-w");
    ECF_CHECKM(vm["arg1"].as<std::vector<std::string>>() == expected, "multi-token not as expected");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
