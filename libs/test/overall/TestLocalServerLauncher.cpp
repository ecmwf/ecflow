// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>

#include "LocalServerLauncher.hpp"
#include "TestFixture.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Test)

ECF_TEST_SUITE(T_LocalServerLauncher)

///
/// @brief Verifies that a server launched on the port of the server of the tests is reported as failed, as soon as it
///        exits, and that the server of the tests is neither stopped nor disturbed.
///
ECF_TEST_CASE(test_local_server_launcher_rejects_a_port_served_by_another_server) {
    if (!ClientEnvironment::hostSpecified().empty()) {
        // The server of the tests is an external one, and its port is not known to be served locally
        std::cout << "Ignoring test when ECF_HOST specified..." << std::endl;
        return;
    }

    bool use_http = false;
    if (auto found = ecf::environment::fetch("ECF_TEST_USING_HTTP"); found && found.value() == "1") {
        // As the server of the tests, launched by the fixture
        use_http = true;
    }
    // The log of the server of the tests exists, as the fixture requires
    ECF_REQUIRE_MESSAGE(fs::exists(TestFixture::pathToLogFile()),
                        "the log file " << TestFixture::pathToLogFile() << " does not exist");

    // A directory of its own, so that the files of the server of the tests are neither removed nor written
    const auto directory = ecf::test::scaffold::MakeDirectory{}.create();
    const auto started   = std::chrono::steady_clock::now();
    // The second server cannot bind the port, which the server of the tests serves
    std::string error;
    try {
        auto server = LocalServerLauncher{}
                          .with_port(TestFixture::port())
                          .with_directory(directory.path())
                          .using_http(use_http)
                          .launch();
        // Stops the server taken as started, through its process only: a request would reach the server of the tests
        server.process->terminate();
    }
    catch (const std::runtime_error& e) {
        error = e.what();
    }
    ECF_CHECK_MESSAGE(error.find("exited before reporting that it listens") != std::string::npos,
                      "the launch was not reported as failed: '" << error << "'");
    ECF_CHECK_MESSAGE(error.find("Could not bind port " + TestFixture::port()) != std::string::npos,
                      "the output of the server is missing: '" << error << "'");
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECK_MESSAGE(elapsed < std::chrono::seconds(10),
                      "failed after " << std::chrono::duration_cast<std::chrono::seconds>(elapsed).count() << " s");

    // The server of the tests keeps its log, and still answers
    ECF_CHECK_MESSAGE(fs::exists(TestFixture::pathToLogFile()),
                      "the log file " << TestFixture::pathToLogFile() << " was removed");
    ClientInvoker client(ecf::string_constants::localhost, TestFixture::port());
    if (use_http) {
        client.enable_http();
    }
    client.set_throw_on_error(false);
    ECF_CHECK_MESSAGE(client.pingServer() == 0, client.errorMsg());
}

///
/// @brief Verifies that the log of a launched server is in the directory of the server, whatever the variables that
///        the environment of the tests defines for servers.
///
ECF_TEST_CASE(test_local_server_launcher_ignores_the_locations_of_the_environment) {
    using namespace ecf::test::scaffold;

    const auto directory = MakeDirectory{}.create();
    const auto elsewhere = MakeDirectory{}.create();
    const auto port      = MakePort{}.with(AutomaticPortValue{}).create();
    const auto port_text = std::to_string(port.value());

    const WithTestEnvironmentVariable home("ECF_HOME", elsewhere.path().string());
    const WithTestEnvironmentVariable log("ECF_LOG", (elsewhere.path() / "custom.log").string());
    const WithTestEnvironmentVariable check("ECF_CHECK", (elsewhere.path() / "custom.check").string());
    const WithTestEnvironmentVariable check_old("ECF_CHECKOLD", (elsewhere.path() / "custom.check.b").string());

    auto server = LocalServerLauncher{}.with_port(port_text).with_directory(directory.path()).launch();
    server.process->terminate();

    const auto expected = directory.path() / ecf::Host{ecf::string_constants::localhost}.ecf_log_file(port_text);
    ECF_CHECK_MESSAGE(fs::exists(expected), "the log file " << expected << " does not exist");
    ECF_CHECK_MESSAGE(fs::is_empty(elsewhere.path()), "the server wrote to " << elsewhere.path());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
