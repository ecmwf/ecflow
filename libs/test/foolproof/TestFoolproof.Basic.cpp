// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Foolproof)

ECF_TEST_SUITE(T_Basic)

///
/// @brief Verifies that ecflow_client --help prints the version and the list of commands, whether ECF_SSL is unset,
///        enabled or set to an arbitrary value.
///
ECF_TEST_CASE(test_client_help) {
    using namespace ecf::test::scaffold;

    using command_t = RunClient::CommandHelp;

    auto version  = std::regex(R"---(Ecflow( \([^)]+\))? version\([^)]+\))---");
    auto commands = std::regex(R"---(Commands:)---");

    {
        auto client = RunClient{}.execute(command_t{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --help:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains(version));
        ECF_CHECK(c.stdout_contains(commands));
    }
    {
        WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "1");

        auto client = RunClient{}.execute(command_t{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --help:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains(version));
        ECF_CHECK(c.stdout_contains(commands));
    }
    {
        WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "x");

        auto client = RunClient{}.execute(command_t{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --help:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains(version));
        ECF_CHECK(c.stdout_contains(commands));
    }
}

///
/// @brief Verifies that ecflow_client --version prints the version, whether ECF_SSL is unset, enabled or set to an
///        arbitrary value.
///
ECF_TEST_CASE(test_client_version) {
    using namespace ecf::test::scaffold;

    using command_t = RunClient::CommandVersion;

    auto version = std::regex(R"---(Ecflow( \([^)]+\))? version\([^)]+\))---");

    {
        auto client = RunClient{}.execute(command_t{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --version:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains(version));
    }
    {
        WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "1");

        auto client = RunClient{}.execute(command_t{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --version:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains(version));
    }
    {
        WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "x");

        auto client = RunClient{}.execute(command_t{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --version:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains(version));
    }
}

///
/// @brief Verifies that a launched server listens on the reserved port and answers a --ping request.
///
ECF_TEST_CASE(test_e2e_ping) {
    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    {
        ECF_REQUIRE(server.ok());
        auto& s = server.value();
        ECF_CHECK(s.pid() > 0);
        ECF_CHECK(s.port().value() == port.value());
        ECF_CHECK(s.host().is_valid());
    }

    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandPing{});
        ECF_CHECK(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --ping:\n" << c.stdout_buffer);
    }

    // Notice the automatic cleaned up when exiting scope!
    // . shutdown server
    // . remove port lock file
    // . remove working directory
}

///
/// @brief Verifies that a definition loaded with --load is returned by both --get and --get_state.
///
ECF_TEST_CASE(test_e2e_load) {
    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    {
        ECF_REQUIRE(server.ok());
        auto& s = server.value();
        ECF_CHECK(s.pid() > 0);
        ECF_CHECK(s.port().value() == port.value());
        ECF_CHECK(s.host().is_valid());
    }

    auto defs = MakeTestFile{}
                    .with(SpecificFileLocation{"suite.def", cwd})
                    .with(
                        R"--(
suite s
  family f
    task task
  endfamily
endsuite;
)--")
                    .create();

    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --load:\n" << c.stdout_buffer);
    }

    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();
        ECF_CHECK(c.stdout_contains("suite s"));
        ECF_CHECK(c.stdout_contains("family f"));
        ECF_CHECK(c.stdout_contains("task task"));

        ECF_TEST_DBG("Output of --get:\n" << c.stdout_buffer);
    }

    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGetState{});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();
        ECF_CHECK(c.stdout_contains("suite s"));
        ECF_CHECK(c.stdout_contains("family f"));
        ECF_CHECK(c.stdout_contains("task task"));

        ECF_TEST_DBG("Output of --get_state:\n" << c.stdout_buffer);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
