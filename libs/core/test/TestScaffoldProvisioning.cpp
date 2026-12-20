// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using ecf::test::scaffold::empty_password_file_variables;
using ecf::test::scaffold::MakeDirectory;
using ecf::test::scaffold::server_command_without_empty_password_file_variables;
using ecf::test::scaffold::shell_command_without_empty_password_file_variables;
using ecf::test::scaffold::WithoutEmptyPasswordFileVariables;
using ecf::test::scaffold::WithoutTestEnvironmentVariable;
using ecf::test::scaffold::WithTestEnvironmentVariable;

namespace {

std::optional<std::string> value_of(const char* variable) {
    const char* value = std::getenv(variable);
    return (value == nullptr) ? std::nullopt : std::optional<std::string>{value};
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_ScaffoldProvisioning)

BOOST_AUTO_TEST_CASE(test_make_directory_gives_distinct_paths_within_a_test) {
    ECF_NAME_THIS_TEST();

    const auto first  = MakeDirectory{}.create();
    const auto second = MakeDirectory{}.create();

    BOOST_CHECK_NE(first.path(), second.path());
}

BOOST_AUTO_TEST_CASE(test_make_directory_gives_distinct_paths_after_removal) {
    ECF_NAME_THIS_TEST();

    fs::path removed;
    {
        const auto directory = MakeDirectory{}.create();
        removed              = directory.path();
    }
    const auto directory = MakeDirectory{}.create();

    BOOST_CHECK_NE(directory.path(), removed);
}

BOOST_AUTO_TEST_CASE(test_make_directory_removal_keeps_other_directories) {
    ECF_NAME_THIS_TEST();

    const auto outer = MakeDirectory{}.create();
    { const auto inner = MakeDirectory{}.create(); }

    BOOST_CHECK(fs::is_directory(outer.path()));
}

BOOST_AUTO_TEST_CASE(test_empty_password_file_variables_lists_only_empty_values) {
    ECF_NAME_THIS_TEST();

    using names = std::vector<std::string>;
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        BOOST_CHECK(empty_password_file_variables() == (names{"ECF_PASSWD", "ECF_CUSTOM_PASSWD"}));
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom.passwd");
        BOOST_CHECK(empty_password_file_variables() == (names{"ECF_PASSWD"}));
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        BOOST_CHECK(empty_password_file_variables() == (names{"ECF_CUSTOM_PASSWD"}));
    }
    {
        WithoutTestEnvironmentVariable passwd("ECF_PASSWD");
        WithoutTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD");
        BOOST_CHECK(empty_password_file_variables().empty());
    }
}

BOOST_AUTO_TEST_CASE(test_server_command_without_empty_password_file_variables) {
    ECF_NAME_THIS_TEST();

    const fs::path server{"/path/to/ecflow_server"};
    const std::vector<std::string> arguments{"--port", "3141", "-d"};
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");

        const auto command = server_command_without_empty_password_file_variables(server, arguments);

        BOOST_CHECK_EQUAL(command.executable, fs::path{"/usr/bin/env"});
        BOOST_CHECK(
            command.arguments ==
            (std::vector<std::string>{
                "-u", "ECF_PASSWD", "-u", "ECF_CUSTOM_PASSWD", "/path/to/ecflow_server", "--port", "3141", "-d"}));
        // The environment of the test process is unchanged
        BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{""});
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{""});
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithoutTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD");

        const auto command = server_command_without_empty_password_file_variables(server, arguments);

        BOOST_CHECK_EQUAL(command.executable, server);
        BOOST_CHECK(command.arguments == arguments);
    }
}

BOOST_AUTO_TEST_CASE(test_shell_command_without_empty_password_file_variables) {
    ECF_NAME_THIS_TEST();

    const std::string command{"/path/to/ecflow_server -d --port=3141 &"};
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        BOOST_CHECK_EQUAL(shell_command_without_empty_password_file_variables(command),
                          "/usr/bin/env -u ECF_PASSWD -u ECF_CUSTOM_PASSWD " + command);
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        BOOST_CHECK_EQUAL(shell_command_without_empty_password_file_variables(command),
                          "/usr/bin/env -u ECF_CUSTOM_PASSWD " + command);
    }
    {
        WithoutTestEnvironmentVariable passwd("ECF_PASSWD");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom.passwd");
        BOOST_CHECK_EQUAL(shell_command_without_empty_password_file_variables(command), command);
    }
}

BOOST_AUTO_TEST_CASE(test_without_empty_password_file_variables_clears_only_empty_values) {
    ECF_NAME_THIS_TEST();

    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        {
            WithoutEmptyPasswordFileVariables guard;

            BOOST_CHECK(!value_of("ECF_PASSWD").has_value());
            BOOST_CHECK(!value_of("ECF_CUSTOM_PASSWD").has_value());
        }
        BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{""});
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{""});
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        {
            WithoutEmptyPasswordFileVariables guard;

            BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{"/path/to/ecf.passwd"});
            BOOST_CHECK(!value_of("ECF_CUSTOM_PASSWD").has_value());
        }
        BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{"/path/to/ecf.passwd"});
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{""});
    }
}

BOOST_AUTO_TEST_CASE(test_without_empty_password_file_variables_leaves_other_values_unchanged) {
    ECF_NAME_THIS_TEST();

    WithoutTestEnvironmentVariable passwd("ECF_PASSWD");
    WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom.passwd");
    {
        WithoutEmptyPasswordFileVariables guard;

        BOOST_CHECK(!value_of("ECF_PASSWD").has_value());
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{"/path/to/custom.passwd"});
    }
    BOOST_CHECK(!value_of("ECF_PASSWD").has_value());
    BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{"/path/to/custom.passwd"});
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
