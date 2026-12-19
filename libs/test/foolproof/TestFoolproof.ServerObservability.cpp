// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <boost/asio.hpp>
#include <boost/scope_exit.hpp>
#include <boost/test/unit_test.hpp>

#include "ServerStartup.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

namespace {

///
/// @brief Checks logged and exported settings against expectations derived only from fixture inputs.
///
/// @param[in] environment_overrides Whether environment values override conflicting config settings
///
void check_observed_configuration(bool environment_overrides) {
    using namespace ecf::test::scaffold;

    auto startup                = MakeDirectory{}.create();
    const auto config_home      = startup.path() / "config home";
    const auto environment_home = startup.path() / "environment home";
    const auto home             = environment_overrides ? environment_home : config_home;
    fs::create_directories(config_home);
    fs::create_directories(environment_home);

    ecf::test::foolproof::ClearedServerEnvironment cleared;

    auto host = MakeHost{}.create();
    auto port = ecf::test::foolproof::reserve_port();
    // The losing port settings are reserved too, so that a precedence regression cannot bind another test's port
    auto config_decoy           = ecf::test::foolproof::reserve_port();
    auto environment_decoy      = ecf::test::foolproof::reserve_port();
    const std::string port_text = std::to_string(port.value());
    const auto prefix           = host.value() + "." + port_text + ".";
    const std::string config_text =
        "# Keep this input byte-for-byte unchanged.\n\nECF_HOME = " + config_home.string() +
        "\nECF_PORT = " + std::to_string(config_decoy.value()) +
        "\nECF_LOG = config.log\nECF_CHECK = ecf.check\nECF_CHECKOLD = ecf.check.b\n"
        "ECF_PASSWD = config.passwd\nECF_CUSTOM_PASSWD = config.custom_passwd\nECF_LISTS = config.lists\n"
        "ECF_CHECKMODE = CHECK_NEVER\nECF_CHECKINTERVAL = 137\nECF_PRUNE_NODE_LOG = 19\n"
        "ECF_TASK_THRESHOLD = 333\nECF_INTERVAL = 17\nECF_JOB_CMD = configured_submit\n"
        "ECF_KILL_CMD = configured_kill\nECF_STATUS_CMD = configured_status\nECF_CHECK_CMD = configured_check\n"
        "ECF_URL_CMD = configured_url\nECF_URL_BASE = https://current.invalid\nECF_URL = current/path\nECF_MICRODEF = "
        "@\n";
    WithTestFile config(NamedTestFile{(startup.path() / "server_environment.cfg").string()}, config_text);

    const auto absolute_backup = startup.path() / "environment.backup";
    std::list<WithTestEnvironmentVariable> overrides;
    if (environment_overrides) {
        for (const auto& [name, value] :
             std::vector<std::pair<std::string, std::string>>{{"ECF_HOME", environment_home.string()},
                                                              {"ECF_PORT", std::to_string(environment_decoy.value())},
                                                              {"ECF_LOG", "environment.log"},
                                                              {"ECF_CHECK", "environment.primary"},
                                                              {"ECF_CHECKOLD", absolute_backup.string()},
                                                              {"ECF_PASSWD", "environment.passwd"},
                                                              {"ECF_CUSTOM_PASSWD", "environment.custom_passwd"},
                                                              {"ECF_LISTS", "environment.lists"},
                                                              {"ECF_CHECKINTERVAL", "251"},
                                                              {"ECF_PRUNE_NODE_LOG", "31"},
                                                              {"ECF_TASK_THRESHOLD", "555"}}) {
            overrides.emplace_back(name, value);
        }
    }

    ecf::test::foolproof::StartupReport startup_report;
    Process process(ecf::test::foolproof::ecflow_server_executable(),
                    startup_report.with({"--port=" + port_text, "--ecfinterval=23", "--dis_job_gen"}),
                    startup.path());
    BOOST_SCOPE_EXIT_ALL(&) {
        BOOST_CHECK_EQUAL(process.terminate(), 0);
    };

    const auto error = startup_report.wait_for(process, port.value());
    BOOST_REQUIRE_MESSAGE(error.empty(), "Observed server did not start: " << error);

    ClientInvoker client;
    ecf::test::foolproof::configure_client(client, host.value(), port.value());
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    BOOST_REQUIRE(client.defs());
    BOOST_REQUIRE_EQUAL(process.terminate(), 0);

    const auto log_path = home / (environment_overrides ? "environment.log" : "config.log");
    const auto primary  = home / (environment_overrides ? "environment.primary" : prefix + "ecf.check");
    const auto backup   = environment_overrides ? absolute_backup : home / (prefix + "ecf.check.b");
    // Each value of the runtime configuration, as `Key = value`, and its origin
    std::vector<std::string> lines;
    std::map<std::string, std::string> origins;
    std::istringstream log(ecf::test::foolproof::read_file_bytes(log_path));
    for (std::string line; std::getline(log, line);) {
        const auto delimiter = line.find("] ");
        auto text            = delimiter == std::string::npos ? line : line.substr(delimiter + 2);
        if (const auto at = text.rfind(" @ "); at != std::string::npos && text.rfind("    ", 0) == 0) {
            const auto entry                            = text.substr(4, at - 4);
            origins[entry.substr(0, entry.find(" = "))] = text.substr(at + 3);
            text                                        = entry;
        }
        lines.push_back(text);
    }

    for (const auto& [name, value] : std::vector<std::pair<std::string, std::string>>{
             {"ECF_HOME", home.string()},
             {"ECF_PORT", port_text},
             {"ECF_HOST", host.value()},
             {"ECF_LOG", log_path.string()},
             {"ECF_CHECK", primary.string()},
             {"ECF_CHECKOLD", backup.string()},
             {"ECF_PASSWD", environment_overrides ? "environment.passwd" : "config.passwd"},
             {"ECF_CUSTOM_PASSWD", environment_overrides ? "environment.custom_passwd" : "config.custom_passwd"},
             {"ECF_LISTS", environment_overrides ? "environment.lists" : "config.lists"},
             {"ECF_INTERVAL", "23"},
             {"ECF_JOB_CMD", "configured_submit"},
             {"ECF_KILL_CMD", "configured_kill"},
             {"ECF_STATUS_CMD", "configured_status"},
             {"ECF_CHECK_CMD", "configured_check"},
             {"ECF_URL_CMD", "configured_url"},
             {"ECF_URL_BASE", "https://current.invalid"},
             {"ECF_URL", "current/path"},
             {"ECF_MICRO", "@"}}) {
        BOOST_CHECK_EQUAL(client.defs()->server_state().find_variable(name), value);
        const std::string label  = name == "ECF_PORT"       ? "Port"
                                   : name == "ECF_HOST"     ? "Host"
                                   : name == "ECF_INTERVAL" ? "Job scheduling interval"
                                                            : name;
        const auto expected_line = label + " = " + value;
        BOOST_CHECK_MESSAGE(std::find(lines.begin(), lines.end(), expected_line) != lines.end(),
                            "Missing independently expected log entry: " << expected_line);
    }
    BOOST_CHECK_EQUAL(client.defs()->server_state().find_variable("ECF_PID"), std::to_string(process.pid()));
    BOOST_CHECK_EQUAL(client.defs()->server_state().find_variable("ECF_VERSION"), ecf::Version::full());
    for (const auto& [name, value] :
         std::vector<std::pair<std::string, std::string>>{{"ECF_CHECKINTERVAL", environment_overrides ? "251" : "137"},
                                                          {"ECF_PRUNE_NODE_LOG", environment_overrides ? "31" : "19"},
                                                          {"ECF_TASK_THRESHOLD", environment_overrides ? "555" : "333"},
                                                          {"ECF_CHECKMODE", "CHECK_NEVER"},
                                                          {"ECF_DEBUG_SERVER", "disabled"},
                                                          {"Connection", "TCP/IP v4"},
                                                          {"Job generation", "disabled"}}) {
        const auto expected_line = name + " = " + value;
        BOOST_CHECK_MESSAGE(std::find(lines.begin(), lines.end(), expected_line) != lines.end(),
                            "Missing independently expected log entry: " << expected_line);
    }

    // The sources of the configuration, and the origin of each value
    const auto startup_path = fs::canonical(startup.path());
    for (const auto& expected_line :
         std::vector<std::string>{"    env.cfg (" + (startup_path / "server_environment.cfg").string() + ") = loaded",
                                  "    ecf.cfg (" + (startup_path / (prefix + "ecf.cfg")).string() + ") = absent"}) {
        BOOST_CHECK_MESSAGE(std::find(lines.begin(), lines.end(), expected_line) != lines.end(),
                            "Missing independently expected log entry: " << expected_line);
    }
    const std::string origin = environment_overrides ? "environment" : "env.cfg";
    for (const auto& [key, expected] :
         std::vector<std::pair<std::string, std::string>>{{"Host", "internal"},
                                                          {"Port", "commandline"},
                                                          {"ECF_HOME", origin},
                                                          {"ECF_CHECKINTERVAL", origin},
                                                          {"ECF_CHECKMODE", "env.cfg"},
                                                          {"Job scheduling interval", "commandline"},
                                                          {"Job generation", "commandline"},
                                                          {"--dis_job_gen", "commandline"},
                                                          {"--http", "defaults"}}) {
        BOOST_CHECK_MESSAGE(origins[key] == expected,
                            "Expected '" << key << "' from " << expected << ", found '" << origins[key] << "'");
    }
    BOOST_CHECK_EQUAL(ecf::test::foolproof::read_file_bytes(config.path()), config_text);
}

///
/// @brief Verifies the original failure diagnostics, and that a failed start-up leaves no runtime state behind.
///
/// @param[in] stage Startup stage at which the fixture must fail
///
void check_failed_start_cleanup(const std::string& stage) {
    using namespace ecf::test::scaffold;

    auto startup    = MakeDirectory{}.create();
    const auto home = startup.path() / "home";
    fs::create_directories(home);

    ecf::test::foolproof::ClearedServerEnvironment cleared;

    {
        auto port                        = ecf::test::foolproof::reserve_port();
        std::vector<std::string> options = {"--port=" + std::to_string(port.value())};
        std::string config =
            "ECF_LOG = " + (home / "server.log").string() +
            "\nECF_CHECKMODE = CHECK_NEVER\nECF_CHECK = primary.check\nECF_CHECKOLD = backup.check\n"
            "ECF_PASSWD = selected.passwd\nECF_CUSTOM_PASSWD = selected.custom_passwd\nECF_LISTS = selected.lists\n";
        config += "ECF_HOME = " + (stage == "home" ? (startup.path() / "missing home").string() : home.string()) + "\n";
        std::vector<std::string> fragments;
        std::list<WithTestFile> inputs;
        if (stage == "cli") {
            options.emplace_back("--unknown-observation-option");
            fragments = {"Invalid server command line", "--unknown-observation-option"};
        }
        else if (stage == "config") {
            config += "UNKNOWN_OBSERVATION_SETTING = 1\n";
            fragments = {
                "Could not parse server configuration file", "server_environment.cfg", "UNKNOWN_OBSERVATION_SETTING"};
        }
        else if (stage == "home") {
            fragments = {"ECF_HOME", (startup.path() / "missing home").string()};
        }
        else if (stage == "security") {
            inputs.emplace_back(NamedTestFile{(home / "selected.passwd").string()}, "not_a_version\n");
            fragments = {"selected.passwd", "could not be parsed", "not_a_version"};
        }
        else {
            inputs.emplace_back(NamedTestFile{(home / "primary.check").string()}, "UNKNOWN_OBSERVATION_CHECKPOINT\n");
            fragments = {"ECF_CHECK", "primary.check", "UNKNOWN_OBSERVATION_CHECKPOINT", "no usable checkpoint"};
        }
        WithTestFile configuration(NamedTestFile{(startup.path() / "server_environment.cfg").string()}, config);

        Process process(ecf::test::foolproof::ecflow_server_executable(), options, startup.path());
        const auto [exited, status, output] = ecf::test::foolproof::wait_for_exit(process);
        BOOST_REQUIRE_MESSAGE(exited, "Failed startup did not finish: " << output);
        BOOST_CHECK_EQUAL(status, 1);
        for (const auto& fragment : fragments) {
            BOOST_CHECK_MESSAGE(output.find(fragment) != std::string::npos, output);
        }
        BOOST_CHECK_EQUAL(fs::exists(home / "server.log"), stage == "security" || stage == "checkpoint");
        BOOST_CHECK_EQUAL(ecf::test::foolproof::read_file_bytes(configuration.path()), config);
        BOOST_CHECK(!fs::exists(home / "backup.check"));

        const auto error = ecf::test::foolproof::probe_no_listener(port.value());
        BOOST_CHECK_MESSAGE(error == boost::asio::error::connection_refused,
                            "Failed startup left a listener: " << error.message());
    }
}

///
/// @brief Verifies that a server whose port is taken exits with a diagnostic naming the port.
///
/// @param[in] http Whether the server is started with the HTTP protocol
///
void check_port_in_use(bool http) {
    using namespace ecf::test::scaffold;

    auto startup    = MakeDirectory{}.create();
    const auto home = startup.path() / "home";
    fs::create_directories(home);

    ecf::test::foolproof::ClearedServerEnvironment cleared;
    WithTestEnvironmentVariable ecf_home("ECF_HOME", home.string());

    auto port = ecf::test::foolproof::reserve_port();

    // The listener binds the address bound by the server, so that the server cannot bind it
    boost::asio::io_context io;
    boost::asio::ip::tcp::acceptor occupant(io);
    const boost::asio::ip::tcp::endpoint endpoint(boost::asio::ip::tcp::v4(),
                                                  static_cast<unsigned short>(port.value()));
    occupant.open(endpoint.protocol());
    // As the server does, so that connections of earlier tests in TIME_WAIT do not prevent the bind
    occupant.set_option(boost::asio::socket_base::reuse_address(true));
    occupant.bind(endpoint);
    occupant.listen();

    std::vector<std::string> options = {"--port=" + std::to_string(port.value())};
    if (http) {
        options.emplace_back("--http");
    }

    Process process(ecf::test::foolproof::ecflow_server_executable(), options, startup.path());
    const auto [exited, status, output] = ecf::test::foolproof::wait_for_exit(process);
    BOOST_REQUIRE_MESSAGE(exited, "Server kept running on a port in use: " << output);
    BOOST_CHECK_EQUAL(status, 1);
    BOOST_CHECK_MESSAGE(output.find("port " + std::to_string(port.value())) != std::string::npos, output);
    // The cause is the C library text: "Address already in use" (glibc, macOS) or "Address in use" (musl)
    const auto cause = boost::system::error_code(boost::asio::error::address_in_use).message();
    BOOST_CHECK_MESSAGE(output.find(cause) != std::string::npos, output);
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Foolproof)

BOOST_AUTO_TEST_SUITE(T_ServerObservability)

///
/// @brief Verifies independent expectations for logged and exported startup settings without input mutation.
///
BOOST_AUTO_TEST_CASE(test_server_observability_logged_and_exported_configuration) {
    ECF_NAME_THIS_TEST();

    for (const bool environment_overrides : {false, true}) {
        BOOST_TEST_CONTEXT("Environment overrides: " << environment_overrides) {
            check_observed_configuration(environment_overrides);
        }
    }
}

///
/// @brief Verifies failed startup diagnostics, and that each failed stage leaves no runtime state behind.
///
BOOST_AUTO_TEST_CASE(test_server_observability_failed_start_diagnostics_and_cleanup) {
    ECF_NAME_THIS_TEST();

    for (const std::string stage : {"cli", "config", "home", "security", "checkpoint"}) {
        BOOST_TEST_CONTEXT("Failed startup stage: " << stage) {
            check_failed_start_cleanup(stage);
        }
    }
}

///
/// @brief Verifies that a server of either protocol exits when its port is taken, naming the port and the cause.
///
BOOST_AUTO_TEST_CASE(test_server_observability_port_in_use) {
    ECF_NAME_THIS_TEST();

    for (const bool http : {false, true}) {
        BOOST_TEST_CONTEXT("HTTP: " << http) {
            check_port_in_use(http);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
