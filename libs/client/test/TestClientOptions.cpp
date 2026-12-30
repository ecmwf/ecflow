// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/task/AbortCmd.hpp"
#include "ecflow/base/cts/task/CompleteCmd.hpp"
#include "ecflow/base/cts/task/CtsWaitCmd.hpp"
#include "ecflow/base/cts/task/EventCmd.hpp"
#include "ecflow/base/cts/task/InitCmd.hpp"
#include "ecflow/base/cts/task/LabelCmd.hpp"
#include "ecflow/base/cts/task/MeterCmd.hpp"
#include "ecflow/base/cts/task/QueueCmd.hpp"
#include "ecflow/base/cts/user/AlterCmd.hpp"
#include "ecflow/base/cts/user/BeginCmd.hpp"
#include "ecflow/base/cts/user/GroupCTSCmd.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/PersonaCmd.hpp"
#include "ecflow/base/cts/user/QueryCmd.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/client/ClientOptions.hpp"
#include "ecflow/core/CommandLine.hpp"
#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Tests the capabilities of ClientOptions
///

template <typename COMMAND, typename REQUIRE>
void test_user_command(const CommandLine& cl, REQUIRE check) {
    std::cout << "Testing command line: " << cl.original() << std::endl;

    ClientOptions options;
    ClientEnvironment environment(false);
    try {
        auto base_command    = options.parse(cl, &environment);
        auto derived_command = dynamic_cast<COMMAND*>(base_command.get());

        ECF_REQUIRE(derived_command);
        check(*derived_command, environment);
    }
    catch (boost::program_options::unknown_option& e) {
        ECF_CHECKM(false, std::string("Unexpected exception caught: ") + e.what());
    }
}

template <typename COMMAND, typename REQUIRE>
void test_task_command(const CommandLine& cl, REQUIRE check) {
    std::cout << "Testing command line: " << cl.original() << std::endl;

    ClientOptions options;
    ClientEnvironment environment(false);
    // Setup environment with some defaults
    environment.set_child_path("/path/to/child");
    environment.set_child_password("password");
    try {
        auto base_command    = options.parse(cl, &environment);
        auto derived_command = dynamic_cast<COMMAND*>(base_command.get());

        ECF_REQUIRE(derived_command);
        check(*derived_command, environment);
    }
    catch (boost::program_options::unknown_option& e) {
        ECF_CHECKM(false, std::string("Unexpected exception caught: ") + e.what());
    }
}

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientOptions)

ECF_TEST_SUITE(T_Generic) // test generic options

///
/// @brief Verifies that --user and --password set the user name and the password, which is held encrypted.
///
ECF_TEST_CASE(test_is_able_to_process_username_and_password) {
    const char* expected_username = "username";
    const char* plain_password    = "password";
    std::string expected_password = PasswordEncryption::encrypt(plain_password, expected_username);

    // Make command line
    auto cl = CommandLine::make_command_line(
        "ecflow_client", "--user", expected_username, "--password", plain_password, "--ping");

    ClientOptions options;
    ClientEnvironment environment(false);
    options.parse(cl, &environment);

    std::string actual_username = environment.get_user_name();
    ECF_REQUIRE(expected_username == actual_username);

    std::string actual_password = environment.get_user_password(expected_username);
    ECF_REQUIRE(expected_password == actual_password);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Abort) // --abort (AbortCmd)

///
/// @brief Verifies that --abort takes an optional reason as a single argument, kept as given even when it contains
///        spaces or starts with dashes.
///
ECF_TEST_CASE(test_is_able_to_handle_abort) {
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort");
        test_task_command<AbortCmd>(
            cl, [&](const auto& command, const ClientEnvironment& env) { ECF_CHECK_EQUAL(command.reason(), ""); });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort=");
        test_task_command<AbortCmd>(
            cl, [&](const auto& command, const ClientEnvironment& env) { ECF_CHECK_EQUAL(command.reason(), ""); });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort=somereason");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "somereason");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort", "some reason with spaces");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "some reason with spaces");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort=some reason with spaces ");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "some reason with spaces ");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort=some", "reason");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "some"); // Important: the reason is only "some"!
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort=--dashed reason");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "--dashed reason");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort", "--dashed reason");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "--dashed reason");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--abort", "--dashed reason", "--debug");
        test_task_command<AbortCmd>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.reason(), "--dashed reason");
            ECF_CHECK(env.debug());
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Alter) // --alter (AlterCmd)

///
/// @brief Verifies that --alter change is parsed for variables, labels, events, meters, clocks and late, with one or
///        more paths and values with spaces, dashes or slashes.
///
ECF_TEST_CASE(test_is_able_handle_alter_change) {
    /*
     * --alter change <type> <name> <value> <path> [<path>...]
     * ************************************************************************************************************** */

    std::vector<std::vector<std::string>> paths_set = {
        {"/node1"}, {"/node1", "/node2"}, {"/node1", "/node2", "/node3"}};

    for (const auto& paths : paths_set) {

        using Expected = AlterCmd::Change_attr_type;

        /*
         * --alter change variable <name> <value> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */

        std::vector<std::string> variable_values = {"",
                                                    "--dashes at beginning of value",
                                                    "a value with --dashes inside",
                                                    "    value starting with spaces",
                                                    "value ending with spaces      ",
                                                    "   some value surrounded by spaces      ",
                                                    "/some/valid/path"};

        for (const auto& value : variable_values) {
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "variable", "name", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::VARIABLE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "variable", "name", value, paths, "--debug");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::VARIABLE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), true);
                });
            }
        }

        /*
         * --alter change label <name> <value> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        std::vector<std::string> label_values = {"",
                                                 "--dashes at beginning of value",
                                                 "a value with --dashes inside",
                                                 "    value starting with spaces",
                                                 "value ending with spaces      ",
                                                 "   some value surrounded by spaces      ",
                                                 "/some/valid/path"};

        for (const auto& value : label_values) {
            {
                auto cl =
                    CommandLine::make_command_line("ecflow_client", "--alter", "change", "label", "name", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::LABEL);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "label", "name", value, paths, "--debug");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::LABEL);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), true);
                });
            }
        }

        /*
         * --alter change event <name> <value> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        // No value provided
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "change", "event", "name", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "change", "event", "name", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }
        // Explicitly provided value
        std::vector<std::string> event_values = {"set", "clear"};
        for (const auto& value : event_values) {
            {
                auto cl =
                    CommandLine::make_command_line("ecflow_client", "--alter", "change", "event", "name", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::EVENT);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "event", "name", value, paths, "--debug");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::EVENT);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), true);
                });
            }
        }

        /*
         * --alter change meter <name> <value> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        std::vector<std::string> meter_values = {"0", "100"};
        for (const auto& value : meter_values) {
            {
                auto cl =
                    CommandLine::make_command_line("ecflow_client", "--alter", "change", "meter", "name", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::METER);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "meter", "name", value, paths, "--debug");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::METER);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), true);
                });
            }
        }

        /*
         * --alter change clock_type ( hybrid | real ) <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        std::vector<std::string> clock_type_values = {"hybrid", "real"};
        for (const auto& value : clock_type_values) {
            {
                auto cl =
                    CommandLine::make_command_line("ecflow_client", "--alter", "change", "clock_type", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), value);
                    ECF_REQUIRE_EQUAL(command.value(), "");
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::CLOCK_TYPE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "clock_type", value, paths, "--port", "1234");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), value);
                    ECF_REQUIRE_EQUAL(command.value(), "");
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::CLOCK_TYPE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "1234");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
        }

        /*
         * --alter change clock_gain <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "change", "clock_gain", "2023.01.01", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "2023.01.01");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::CLOCK_GAIN);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl = CommandLine::make_command_line(
                "ecflow_client", "--alter", "change", "clock_gain", "2023.01.01", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "2023.01.01");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::CLOCK_GAIN);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }

        /*
         * --alter change clock_sync <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "change", "clock_sync", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::CLOCK_SYNC);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "change", "clock_sync", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::CLOCK_SYNC);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }

        /*
         * --alter change late <value>  <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        std::vector<std::string> late_values = {"late -s +00:15  -a  20:00  -c +02:00"};
        for (const auto& value : late_values) {
            {
                auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "change", "late", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), value);
                    ECF_REQUIRE_EQUAL(command.value(), "");
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::LATE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "change", "late", value, paths, "--debug");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), value);
                    ECF_REQUIRE_EQUAL(command.value(), "");
                    ECF_REQUIRE_EQUAL(command.change_attr_type(), Expected::LATE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), true);
                });
            }
        }

    } // paths
}

///
/// @brief Verifies that --alter change repeat takes a single value, including a negative number or quoted options,
///        followed by one or more paths.
///
ECF_TEST_CASE(test_is_able_handle_alter_change_repeat) {
    /*
     * --alter change repeat <value> <path> [<path>...]
     * ************************************************************************************************************** */

    std::vector<std::vector<std::string>> paths_set = {{"/node1"}, {"/node1", "/node2"}};

    // includes a negative value, as used by a descending integer Repeat
    std::vector<std::string> values = {"20260101", "a", "-5", "--begin 20260101 --end 20261231"};

    for (const auto& paths : paths_set) {
        for (const auto& value : values) {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "change", "repeat", value, paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                // A Repeat is unique to a node, so the value takes the place of the attribute name
                ECF_REQUIRE_EQUAL(command.name(), value);
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.change_attr_type(), AlterCmd::REPEAT);
                ECF_REQUIRE(command.paths() == paths);
            });
        }
    }
}

///
/// @brief Verifies that --alter change repeat is refused when the value is missing, starts with a slash, or has options
///        that are not quoted.
///
ECF_TEST_CASE(test_is_able_to_refuse_alter_change_repeat_with_wrong_arguments) {
    auto error_of = [](const CommandLine& cl) -> std::string {
        ClientOptions options;
        ClientEnvironment environment(false);
        try {
            options.parse(cl, &environment);
        }
        catch (const std::exception& e) {
            return e.what();
        }
        return std::string{};
    };

    {
        // no value
        auto error = error_of(CommandLine::make_command_line("ecflow_client", "--alter", "change", "repeat", "/s/t"));
        ECF_CHECKM(error.find("change repeat: expected four arg's") != std::string::npos, error);
    }
    {
        // a value starting with '/' is taken as a path
        auto error = error_of(
            CommandLine::make_command_line("ecflow_client", "--alter", "change", "repeat", "/20260101", "/s/t"));
        ECF_CHECKM(error.find("change repeat: expected four arg's") != std::string::npos, error);
    }
    {
        // the options of the value are not quoted
        auto error = error_of(CommandLine::make_command_line(
            "ecflow_client", "--alter", "change", "repeat", "--begin", "20260101", "--end", "20261231", "/s/t"));
        // only four tokens are collected before the paths, so the remaining "20261231" is not taken as a path
        ECF_CHECKM(error.find("AlterCmd: No paths specified") != std::string::npos, error);
    }
}

///
/// @brief Verifies that --alter add is parsed for variables, events and meters, with one or more paths and values with
///        spaces, dashes or slashes.
///
ECF_TEST_CASE(test_is_able_handle_alter_add) {
    /*
     * --alter add <type> <name> <value> <path> [<path>...]
     * ************************************************************************************************************** */

    std::vector<std::vector<std::string>> paths_set = {
        {"/node1"}, {"/node1", "/node2"}, {"/node1", "/node2", "/node3"}};

    for (const auto& paths : paths_set) {

        using Expected = AlterCmd::Add_attr_type;

        std::vector<std::string> variable_values = {"",
                                                    "--dashes at beginning of value",
                                                    "a value with --dashes inside",
                                                    "    value starting with spaces",
                                                    "value ending with spaces      ",
                                                    "   some value surrounded by spaces      ",
                                                    "/some/valid/path"};

        /*
         * --alter add variable <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        for (const auto& value : variable_values) {
            {
                auto cl =
                    CommandLine::make_command_line("ecflow_client", "--alter", "add", "variable", "name", value, paths);
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.add_attr_type(), Expected::ADD_VARIABLE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), false);
                });
            }
            {
                auto cl = CommandLine::make_command_line(
                    "ecflow_client", "--alter", "add", "variable", "name", value, paths, "--debug");
                test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                    ECF_REQUIRE_EQUAL(command.name(), "name");
                    ECF_REQUIRE_EQUAL(command.value(), value);
                    ECF_REQUIRE_EQUAL(command.add_attr_type(), Expected::ADD_VARIABLE);
                    ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                    for (size_t i = 0; i < paths.size(); ++i) {
                        ECF_REQUIRE(command.paths()[i] == paths[i]);
                    }
                    ECF_REQUIRE_EQUAL(env.host(), "localhost");
                    ECF_REQUIRE_EQUAL(env.port(), "3141");
                    ECF_REQUIRE_EQUAL(env.debug(), true);
                });
            }
        }

        /*
         * --alter add event <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "add", "event", "name", "set", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "set");
                ECF_REQUIRE_EQUAL(command.add_attr_type(), Expected::ADD_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "add", "event", "name", "clear", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "clear");
                ECF_REQUIRE_EQUAL(command.add_attr_type(), Expected::ADD_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }

        /*
         * --alter add meter <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "add", "meter", "name", "0,100,50", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "0,100,50");
                ECF_REQUIRE_EQUAL(command.add_attr_type(), Expected::ADD_METER);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
    } // paths
}

///
/// @brief Verifies that --alter delete is parsed for variables, labels and events, with or without a name, and with
///        other options before or after it.
///
ECF_TEST_CASE(test_is_able_handle_alter_delete) {
    /*
     * --alter delete <type> <name> <path> [<path>...]
     * ************************************************************************************************************** */

    std::vector<std::vector<std::string>> paths_set = {
        {"/node1"}, {"/node1", "/node2"}, {"/node1", "/node2", "/node3"}};

    for (const auto& paths : paths_set) {

        using Expected = AlterCmd::Delete_attr_type;

        /*
         * --alter delete <type> <name> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        // No explicit name, means delete all variables
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "delete", "variable", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_VARIABLE);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "delete", "variable", "name", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_VARIABLE);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl = CommandLine::make_command_line(
                "ecflow_client", "--alter", "delete", "variable", "name", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_VARIABLE);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }

        /*
         * --alter delete label <name> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        // No explicit name, means delete all labels
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "delete", "label", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_LABEL);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "delete", "label", "name", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_LABEL);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "delete", "label", "name", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_LABEL);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }

        /*
         * --alter delete event <name> <path> [<path>...]
         * ---------------------------------------------------------------------------------------------------------- */
        // No explicit name, means delete all events
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "delete", "event", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "delete", "event", "name", paths);
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), false);
            });
        }
        {
            auto cl =
                CommandLine::make_command_line("ecflow_client", "--alter", "delete", "event", "name", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }
        {
            auto cl = CommandLine::make_command_line("ecflow_client",
                                                     "--host=default",
                                                     "--port",
                                                     "8888",
                                                     "--alter",
                                                     "delete",
                                                     "event",
                                                     "name",
                                                     paths,
                                                     "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "default");
                ECF_REQUIRE_EQUAL(env.port(), "8888");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }
        {
            auto cl = CommandLine::make_command_line("ecflow_client",
                                                     "--alter",
                                                     "delete",
                                                     "event",
                                                     "name",
                                                     paths,
                                                     "--host",
                                                     "default",
                                                     "--debug",
                                                     "--port",
                                                     "8888");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "name");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "default");
                ECF_REQUIRE_EQUAL(env.port(), "8888");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }
        {
            auto cl = CommandLine::make_command_line("ecflow_client", "--alter", "delete", "event", paths, "--debug");
            test_user_command<AlterCmd>(cl, [&](const AlterCmd& command, const ClientEnvironment& env) {
                ECF_REQUIRE_EQUAL(command.name(), "");
                ECF_REQUIRE_EQUAL(command.value(), "");
                ECF_REQUIRE_EQUAL(command.delete_attr_type(), Expected::DEL_EVENT);
                ECF_REQUIRE_EQUAL(command.paths().size(), paths.size());
                for (size_t i = 0; i < paths.size(); ++i) {
                    ECF_REQUIRE(command.paths()[i] == paths[i]);
                }
                ECF_REQUIRE_EQUAL(env.host(), "localhost");
                ECF_REQUIRE_EQUAL(env.port(), "3141");
                ECF_REQUIRE_EQUAL(env.debug(), true);
            });
        }
    } // paths
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Begin) // --begin (BeginCmd)

///
/// @brief Verifies that --begin takes an optional suite name, and that force is set only when --force is part of the
///        same argument.
///
ECF_TEST_CASE(test_is_able_to_handle_begin) {
    using Command = BeginCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--begin");
        test_task_command<Command>(cl, [&](const BeginCmd& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.suiteName(), "");
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--begin=somesuite");
        test_task_command<Command>(cl, [&](const BeginCmd& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.suiteName(), "somesuite");
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--begin=suite --force");
        test_task_command<Command>(cl, [&](const BeginCmd& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.suiteName(), "suite");
            ECF_CHECK_EQUAL(command.force(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", R"(--begin="suite --force")");
        test_task_command<Command>(cl, [&](const BeginCmd& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.suiteName(), "suite");
            ECF_CHECK_EQUAL(command.force(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--begin", "suite --force");
        test_task_command<Command>(cl, [&](const BeginCmd& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.suiteName(), "suite");
            ECF_CHECK_EQUAL(command.force(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", R"(--begin="--force")");
        test_task_command<Command>(cl, [&](const BeginCmd& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.suiteName(), "");
            ECF_CHECK_EQUAL(command.force(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--begin", "--force");
        // This is an invalid, as --begin only takes a single argument (potentially with --force as second value)
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Check) // --check (PathsCmd)

///
/// @brief Verifies that --check takes a list of paths, and that _all_ and / both give an empty list, standing for the
///        whole definition.
///
ECF_TEST_CASE(test_is_able_to_handle_check) {
    using Command = PathsCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--check=_all_");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.api(), PathsCmd::CHECK);
            ECF_CHECK_EQUAL(command.paths().size(), static_cast<size_t>(0));
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--check", "_all_");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.api(), PathsCmd::CHECK);
            ECF_CHECK_EQUAL(command.paths().size(), static_cast<size_t>(0));
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--check=/");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.api(), PathsCmd::CHECK);
            ECF_CHECK_EQUAL(command.paths().size(), static_cast<size_t>(0));
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--check", "/");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.api(), PathsCmd::CHECK);
            ECF_CHECK_EQUAL(command.paths().size(), static_cast<size_t>(0));
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }

    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--check=/s1", "/s2/f2", "/s3/f3/t3");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.api(), PathsCmd::CHECK);
            ECF_REQUIRE_EQUAL(command.paths().size(), static_cast<size_t>(3));
            ECF_CHECK_EQUAL(command.paths()[0], "/s1");
            ECF_CHECK_EQUAL(command.paths()[1], "/s2/f2");
            ECF_CHECK_EQUAL(command.paths()[2], "/s3/f3/t3");
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--check", "/s1", "/s2/f2", "/s3/f3/t3");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.api(), PathsCmd::CHECK);
            ECF_CHECK_EQUAL(command.paths().size(), static_cast<size_t>(3));
            ECF_CHECK_EQUAL(command.paths()[0], "/s1");
            ECF_CHECK_EQUAL(command.paths()[1], "/s2/f2");
            ECF_CHECK_EQUAL(command.paths()[2], "/s3/f3/t3");
            ECF_CHECK_EQUAL(command.force(), false);
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Complete) // --complete (CompleteCmd)

///
/// @brief Verifies that --complete takes the names of the variables to delete from --remove, and none without it.
///
ECF_TEST_CASE(test_is_able_to_handle_complete) {
    using Command = CompleteCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--complete");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK(command.variables_to_delete().empty());
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--complete", "--remove", "var1");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_REQUIRE_EQUAL(command.variables_to_delete().size(), static_cast<size_t>(1));
            ECF_REQUIRE_EQUAL(command.variables_to_delete()[0], "var1");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--complete", "--remove", "var1", "var2");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_REQUIRE_EQUAL(command.variables_to_delete().size(), static_cast<size_t>(2));
            ECF_REQUIRE_EQUAL(command.variables_to_delete()[0], "var1");
            ECF_REQUIRE_EQUAL(command.variables_to_delete()[1], "var2");
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Event) // --event (EventCmd)

///
/// @brief Verifies that --event takes a name and an optional value, where set is the default and clear gives false.
///
ECF_TEST_CASE(test_is_able_to_handle_event) {
    using Command = EventCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--event=name");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--event", "name");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--event=name", "set");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--event", "name", "set");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), true);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--event=name", "clear");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), false);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--event", "name", "clear");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), false);
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Init) // --init (InitCmd)

///
/// @brief Verifies that --init takes the process identifier and, from --add, the variables to add, whose values can
///        start with dashes.
///
ECF_TEST_CASE(test_is_able_to_handle_init) {
    using Command = InitCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--init=1234");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.process_or_remote_id(), "1234");
            ECF_CHECK_EQUAL(command.variables_to_add().size(), static_cast<size_t>(0));
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--init", "1234");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.process_or_remote_id(), "1234");
            ECF_CHECK_EQUAL(command.variables_to_add().size(), static_cast<size_t>(0));
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--init=1234", "--add", "name1=value1");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.process_or_remote_id(), "1234");
            ECF_REQUIRE_EQUAL(command.variables_to_add().size(), static_cast<size_t>(1));
            ECF_CHECK_EQUAL(command.variables_to_add()[0].name(), "name1");
            ECF_CHECK_EQUAL(command.variables_to_add()[0].value(), "value1");
        });
    }
    {
        auto cl =
            CommandLine::make_command_line("ecflow_client", "--init=1234", "--add", "name1=--value1", "name2=--value2");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.process_or_remote_id(), "1234");
            ECF_REQUIRE_EQUAL(command.variables_to_add().size(), static_cast<size_t>(2));
            ECF_CHECK_EQUAL(command.variables_to_add()[0].name(), "name1");
            ECF_CHECK_EQUAL(command.variables_to_add()[0].value(), "--value1");
            ECF_CHECK_EQUAL(command.variables_to_add()[1].name(), "name2");
            ECF_CHECK_EQUAL(command.variables_to_add()[1].value(), "--value2");
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Label) // --label (LabelCmd)

///
/// @brief Verifies that --label takes the argument after the name as the value, even when it has quotes or looks like
///        an option such as --debug or --port.
///
ECF_TEST_CASE(test_is_able_to_handle_label) {
    using Command = LabelCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", "some value with spaces");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "some value with spaces");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label", "name", "some value with spaces");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "some value with spaces");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", R"(some "quoted" value)");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), R"(some "quoted" value)");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label", "name", R"(some "quoted" value)");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), R"(some "quoted" value)");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", "-j64");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "-j64");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", "--long-option");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "--long-option");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", "--option=value");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "--option=value");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", "--debug", "--debug");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "--debug");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--label=name", "--port", "--debug", "--port", "123");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.label(), "--port");
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Meter) // --meter (MeterCmd)

///
/// @brief Verifies that --meter takes a name and an integer value, negative values included, also when other options
///        come before or after it.
///
ECF_TEST_CASE(test_is_able_to_handle_meter) {
    using Command = MeterCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter=name", "0");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), 0);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter", "name", "0");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), 0);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter=name", "-1");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), -1);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter", "name", "-1");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), -1);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter=name", "10");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), 10);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter=name", "20", "--debug");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), 20);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter", "name", "-20", "--debug");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), -20);
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--meter=name", "-100", "--debug", "--port", "1234");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), -100);
        });
    }
    {
        auto cl =
            CommandLine::make_command_line("ecflow_client", "--meter", "name", "-100", "--debug", "--port", "1234");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.value(), -100);
        });
    }
    {
        auto cl = CommandLine::make_command_line(
            "ecflow_client", "--port", "3141", "--host", "ecflow", "--meter", "step", "-1", "--debug");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "step");
            ECF_CHECK_EQUAL(command.value(), -1);
        });
    }
    {
        auto cl = CommandLine::make_command_line(
            "ecflow_client", "--port", "3141", "--host", "ecflow", "--meter", "step", "-1", "--debug");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "step");
            ECF_CHECK_EQUAL(command.value(), -1);
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Queue) // --queue (QueueCmd)

///
/// @brief Verifies that --queue accepts the actions active, complete, aborted, no_of_aborted and reset, with the step
///        or the path of the node when given.
///
ECF_TEST_CASE(test_is_able_to_handle_queue) {
    using Command = QueueCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "active");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "active");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue", "name", "active");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "active");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue", "name", "active", "/s/f/t");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "active");
            ECF_CHECK_EQUAL(command.path_to_node_with_queue(), "/s/f/t");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "complete", "42");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "complete");
            ECF_CHECK_EQUAL(command.step(), "42");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue", "name", "complete", "42");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "complete");
            ECF_CHECK_EQUAL(command.step(), "42");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "aborted", "42");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "aborted");
            ECF_CHECK_EQUAL(command.step(), "42");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue", "name", "aborted", "42");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "aborted");
            ECF_CHECK_EQUAL(command.step(), "42");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "no_of_aborted");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "no_of_aborted");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue", "name", "no_of_aborted");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "no_of_aborted");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "no_of_aborted", "/s/f/t");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "no_of_aborted");
            ECF_CHECK_EQUAL(command.path_to_node_with_queue(), "/s/f/t");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "reset");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "reset");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--queue=name", "reset", "/s/f/t");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.name(), "name");
            ECF_CHECK_EQUAL(command.action(), "reset");
            ECF_CHECK_EQUAL(command.path_to_node_with_queue(), "/s/f/t");
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Query) // --query (QueryCmd)

///
/// @brief Verifies that --query is parsed for every query type, splitting the path from the attribute name, and that
///        --evaluate is accepted before or after it.
///
ECF_TEST_CASE(test_is_able_to_handle_query) {
    using Command = QueryCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "state", "/path/to/node");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "state");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "dstate", "/path/to/node");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "dstate");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "repeat", "/path/to/node");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "repeat");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "repeat", "/path/to/node", "next");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "repeat");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "next");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "repeat", "/path/to/node", "prev");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "repeat");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "prev");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "event", "/path/to/node:event_name");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "event");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "event_name");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "meter", "/path/to/node:meter_name");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "meter");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "meter_name");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "label", "/path/to/node:label_name");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "label");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "label_name");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "limit", "/path/to/node:limit_name");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "limit");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "limit_name");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "limit_max", "/path/to/node:limit_name");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "limit_max");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "limit_name");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "variable", "/path/to/node:MY_VAR");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "variable");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "MY_VAR");
            ECF_CHECK_EQUAL(command.evaluate(), false);
        });
    }
    {
        // --evaluate after the query arguments
        auto cl = CommandLine::make_command_line(
            "ecflow_client", "--query", "variable", "/path/to/node:MY_VAR", "--evaluate");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "variable");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "MY_VAR");
            ECF_CHECK_EQUAL(command.evaluate(), true);
        });
    }
    {
        // --evaluate before the query arguments
        auto cl = CommandLine::make_command_line(
            "ecflow_client", "--evaluate", "--query", "variable", "/path/to/node:MY_VAR");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "variable");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "MY_VAR");
            ECF_CHECK_EQUAL(command.evaluate(), true);
        });
    }
    {
        // --evaluate with a server variable (path '/')
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "variable", "/:SERVER_VAR", "--evaluate");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "variable");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/");
            ECF_CHECK_EQUAL(command.attribute(), "SERVER_VAR");
            ECF_CHECK_EQUAL(command.evaluate(), true);
        });
    }
    {
        // path '/' represents the server itself
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "variable", "/:SERVER_VAR");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "variable");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/");
            ECF_CHECK_EQUAL(command.attribute(), "SERVER_VAR");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "trigger", "/path/to/node", "1 == 1");
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.query_type(), "trigger");
            ECF_CHECK_EQUAL(command.path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(command.attribute(), "1 == 1");
        });
    }
}

/// Goal: exercise the validation/error paths of QueryCmd::create(), none of which were previously
/// covered by any test in the codebase -- every QueryCmd test in TestQueryCmd.cpp constructs the
/// command directly, bypassing create() (and therefore CLI parsing) entirely. Unlike
/// test_user_command()/test_task_command() above, these cases construct ClientOptions directly and
/// assert on the thrown exception, since the helpers only catch
/// boost::program_options::unknown_option, not the std::runtime_error thrown by create().
ECF_TEST_CASE(test_query_rejects_invalid_arguments) {
    ClientEnvironment environment(false);

    // event/meter/label/variable/limit/limit_max require '<path>:name'; an empty second argument
    // cannot be split into path and name at all.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "event", "");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... they expect exactly 2 arguments (query_type + <path>:name) -- too few...
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "event");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... and too many.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "event", "/path/to/node:name", "extra");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... a bare path with no ':name' leaves the attribute empty.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "event", "/path/to/node");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... a bare word with no ':name' and no leading '/' leaves the path empty.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "event", "somename");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // trigger requires an expression.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "trigger", "/path/to/node");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... and the expression must parse (validated eagerly, client-side, in create()).
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "trigger", "/path/to/node", "1 == ");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // --evaluate is only valid with query type 'variable'.
    for (const auto& query_type : {"state", "dstate", "repeat", "event", "meter", "label", "limit", "limit_max"}) {
        auto cl =
            CommandLine::make_command_line("ecflow_client", "--query", query_type, "/path/to/node:name", "--evaluate");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    {
        auto cl = CommandLine::make_command_line(
            "ecflow_client", "--query", "trigger", "/path/to/node", "1 == 1", "--evaluate");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // state/dstate accept at most one path argument.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "state", "/path/to/node", "extra");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "dstate", "/path/to/node", "extra");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // repeat's optional third argument must be 'next' or 'prev'...
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "repeat", "/path/to/node", "bogus");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... and accepts at most 3 arguments in total.
    {
        auto cl =
            CommandLine::make_command_line("ecflow_client", "--query", "repeat", "/path/to/node", "next", "extra");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // the first argument must be one of the recognised query types.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "bogus", "/path/to/node");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // the path to the attribute must be absolute (start with '/'), whether it ends up empty...
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "state", "relative/path");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }
    // ... or just relative.
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--query", "variable", "somename:VAR");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // Note: the "invalid path to task" validation (create() rejects a non-empty path_to_task that
    // does not start with '/') is not covered here, since path_to_task is derived from the ECF_NAME
    // environment variable read internally by ClientEnvironment, which this harness has no way to
    // override per-test.
}

/// Goal: --evaluate is a modifier owned by --query. Given with any other command it must be rejected
/// (by CtsCmdRegistry, before the selected command is created) rather than silently discarded.
ECF_TEST_CASE(test_evaluate_rejected_with_other_commands) {
    ClientEnvironment environment(false);

    for (const auto& cl : {CommandLine::make_command_line("ecflow_client", "--ping", "--evaluate"),
                           CommandLine::make_command_line("ecflow_client", "--evaluate", "--ping"),
                           CommandLine::make_command_line("ecflow_client", "--suspend", "/path/to/node", "--evaluate"),
                           CommandLine::make_command_line("ecflow_client", "--get_state", "/path", "--evaluate"),
                           CommandLine::make_command_line("ecflow_client", "--evaluate", "--stats")}) {
        std::cout << "Testing command line: " << cl.original() << std::endl;
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // ... whereas with --query it is accepted (see test_is_able_to_handle_query for the resulting command)
    {
        auto cl =
            CommandLine::make_command_line("ecflow_client", "--query", "variable", "/path/to/node:VAR", "--evaluate");
        ClientOptions options;
        ECF_CHECK_NO_THROW(options.parse(cl, &environment));
    }
}

/// Goal: --evaluate is also usable within a --group, where each sub-command is parsed separately and
/// the leading '--' of the sub-command is optional. The same rules apply as on the command line.
ECF_TEST_CASE(test_evaluate_within_group) {
    using Command = GroupCTSCmd;

    // --evaluate with --query variable, with and without the optional leading '--'
    for (const auto& group : {"query variable /path/to/node:VAR --evaluate",
                              "--query variable /path/to/node:VAR --evaluate",
                              "ping; query variable /path/to/node:VAR --evaluate"}) {
        auto cl = CommandLine::make_command_line("ecflow_client", std::string("--group=") + group);
        test_user_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_REQUIRE(!command.cmdVec().empty());
            auto query = dynamic_cast<QueryCmd*>(command.cmdVec().back().get());
            ECF_REQUIREM(query, "expected the last sub-command to be a QueryCmd");
            ECF_CHECK_EQUAL(query->query_type(), "variable");
            ECF_CHECK_EQUAL(query->path_to_attribute(), "/path/to/node");
            ECF_CHECK_EQUAL(query->attribute(), "VAR");
            ECF_CHECK_EQUAL(query->evaluate(), true);
        });
    }

    ClientEnvironment environment(false);

    // --evaluate with another sub-command is rejected
    for (const auto& group : {"ping --evaluate", "ping; suspend /path/to/node --evaluate"}) {
        auto cl = CommandLine::make_command_line("ecflow_client", std::string("--group=") + group);
        std::cout << "Testing command line: " << cl.original() << std::endl;
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::runtime_error);
    }

    // an unrecognised sub-command is an error (raised by boost::program_options), not a crash
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--group=ping; nonsense");
        ClientOptions options;
        ECF_CHECK_THROW(options.parse(cl, &environment), std::exception);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Persona) // --persona (PersonaCmd)

namespace {

/// Checks that the client rejects the command line, without contacting any server
void check_persona_rejected(const std::vector<std::string>& args, const std::string& expected_in_reason) {
    std::vector<std::string> tokens{"ecflow_client"};
    tokens.insert(tokens.end(), args.begin(), args.end());
    CommandLine cl(tokens);
    std::cout << "Testing command line: " << cl.original() << std::endl;
    ClientOptions options;
    ClientEnvironment environment(false);
    ECF_CHECK_EXCEPTION(options.parse(cl, &environment), std::runtime_error, [&](const std::runtime_error& e) {
        bool found = std::string(e.what()).find(expected_in_reason) != std::string::npos;
        ECF_CHECKM(found, {"Unexpected reason for ", cl.original(), ": ", e.what()});
        return found;
    });
}

} // namespace

///
/// @brief Verifies that --persona is parsed for the operations create, read, update and remove, and that every
///        operation except read is a write.
///
ECF_TEST_CASE(test_is_able_to_handle_persona) {
    using Command = PersonaCmd;
    struct Expected
    {
        std::vector<std::string> args;
        PersonaCmd::Op op;
        std::string path;
        std::string user;
    };
    for (const auto& expected :
         {Expected{{"--persona", "create", "/s/f", "alice"}, PersonaCmd::Op::CREATE, "/s/f", "alice"},
          Expected{{"--persona=create", "/s/f", "alice"}, PersonaCmd::Op::CREATE, "/s/f", "alice"},
          Expected{{"--persona", "read", "/s/f/t"}, PersonaCmd::Op::READ, "/s/f/t", ""},
          Expected{{"--persona", "update", "/s", "bob"}, PersonaCmd::Op::UPDATE, "/s", "bob"},
          Expected{{"--persona", "remove", "/s"}, PersonaCmd::Op::REMOVE, "/s", ""}}) {
        std::vector<std::string> tokens{"ecflow_client"};
        tokens.insert(tokens.end(), expected.args.begin(), expected.args.end());
        test_user_command<Command>(CommandLine(tokens), [&](const auto& command, const ClientEnvironment&) {
            ECF_CHECK(command.op() == expected.op);
            ECF_CHECK_EQUAL(command.path(), expected.path);
            ECF_CHECK_EQUAL(command.user(), expected.user);
            ECF_CHECK_EQUAL(command.isWrite(), expected.op != PersonaCmd::Op::READ);
        });
    }
}

///
/// @brief Verifies that the client rejects --persona with an unknown operation, a missing or relative path, a missing
///        or superfluous user, or an invalid user name.
///
ECF_TEST_CASE(test_persona_rejects_invalid_arguments) {
    // An unknown operation (R-CMD-0190), the names of the other commands included
    check_persona_rejected({"--persona", "delete", "/s"}, "expected an operation");
    check_persona_rejected({"--persona", "change", "/s", "alice"}, "expected an operation");
    check_persona_rejected({"--persona", "READ", "/s"}, "expected an operation");
    // A missing path (R-CMD-0200)
    check_persona_rejected({"--persona", "read"}, "expects a path");
    check_persona_rejected({"--persona", "create"}, "expects a path and a user");
    // A relative path (R-CMD-0210), even one that the server would resolve
    check_persona_rejected({"--persona", "read", "s/f"}, "absolute");
    check_persona_rejected({"--persona", "create", "s", "alice"}, "absolute");
    // A missing user (R-CMD-0170)
    check_persona_rejected({"--persona", "create", "/s"}, "expects a path and a user");
    check_persona_rejected({"--persona", "update", "/s"}, "expects a path and a user");
    // A superfluous user (R-CMD-0180)
    check_persona_rejected({"--persona", "read", "/s", "alice"}, "expects a path only");
    check_persona_rejected({"--persona", "remove", "/s", "alice"}, "expects a path only");
    // Surplus arguments: a second user (R-CMD-0220)
    check_persona_rejected({"--persona", "create", "/s", "alice", "bob"}, "expects a path and a user");
    check_persona_rejected({"--persona", "update", "/s", "alice", "bob"}, "expects a path and a user");
    check_persona_rejected({"--persona", "read", "/s", "alice", "bob"}, "expects a path only");
    // An invalid user name (R-CMD-0240, checked by the client too)
    check_persona_rejected({"--persona", "create", "/s", "1000"}, "Invalid Persona");
    check_persona_rejected({"--persona", "update", "/s", "a/b"}, "Invalid Persona");
    check_persona_rejected({"--persona", "create", "/s", "alice:ops"}, "Invalid Persona");
}

///
/// @brief Verifies that --persona is accepted as a sub-command of --group, where a relative path is still rejected.
///
ECF_TEST_CASE(test_persona_within_group) {
    // R-CMD-0350: --persona is a command of --group
    auto cl = CommandLine::make_command_line("ecflow_client", "--group=persona create /s alice; persona read /s; ping");
    test_user_command<GroupCTSCmd>(cl, [&](const auto& command, const ClientEnvironment&) {
        ECF_REQUIRE_EQUAL(command.cmdVec().size(), 3U);
        auto create = dynamic_cast<PersonaCmd*>(command.cmdVec().at(0).get());
        auto read   = dynamic_cast<PersonaCmd*>(command.cmdVec().at(1).get());
        ECF_REQUIRE(create && read);
        ECF_CHECK(create->op() == PersonaCmd::Op::CREATE);
        ECF_CHECK_EQUAL(create->user(), "alice");
        ECF_CHECK(read->op() == PersonaCmd::Op::READ);
        ECF_CHECK_EQUAL(read->path(), "/s");
    });

    // The checks of the client apply within a group too
    ClientOptions options;
    ClientEnvironment environment(false);
    ECF_CHECK_THROW(
        options.parse(CommandLine::make_command_line("ecflow_client", "--group=persona read s; ping"), &environment),
        std::runtime_error);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_Wait) // --wait (WaitCmd)

///
/// @brief Verifies that --wait takes the whole expression as one argument, given after an equals sign or a space.
///
ECF_TEST_CASE(test_is_able_to_handle_wait) {
    using Command = CtsWaitCmd;
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--wait=/suite/taskx == complete");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.expression(), "/suite/taskx == complete");
        });
    }
    {
        auto cl = CommandLine::make_command_line("ecflow_client", "--wait", "/suite/taskx == complete");
        test_task_command<Command>(cl, [&](const auto& command, const ClientEnvironment& env) {
            ECF_CHECK_EQUAL(command.expression(), "/suite/taskx == complete");
        });
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
