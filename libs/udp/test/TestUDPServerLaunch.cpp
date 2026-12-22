// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <list>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio.hpp>
#include <boost/scope_exit.hpp>
#include <boost/test/unit_test.hpp>

#include "TestSupport.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/test/scaffold/BoundPorts.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/udp/UDPServerOptions.hpp"

namespace ut = boost::unit_test;

namespace {

///
/// @brief Reserves the UDP port for a launched ecflow_udp server.
///
/// The port number is locked through the scaffold, and its UDP port probed, so that concurrent test runs on the
/// same host never launch two servers on one port. Candidates start at 32000, below the ephemeral range of Linux
/// (32768 upwards) and macOS (49152 upwards), and away from the ranges used by the other server-launching tests.
///
/// @return The reserved port, released when destroyed
///
ecf::test::scaffold::Port reserve_udp_port() {
    using namespace ecf::test::scaffold;
    return MakePort{}.with(AutomaticPortValue{32000, Transport::UDP}).create();
}

///
/// @brief Clears, for the lifetime of the object, every environment variable read by ecflow_udp.
///
class ClearedUDPEnvironment {
public:
    ClearedUDPEnvironment() {
        for (const auto* name : {"ECF_UDP_PORT", "ECF_UDP_VERBOSE", "ECF_HOST", "ECF_PORT"}) {
            cleared_.emplace_back(name);
        }
    }

private:
    std::list<ecf::test::scaffold::WithoutTestEnvironmentVariable> cleared_;
};

///
/// @brief Returns the port that ecflow_udp selects, without binding it.
///
/// @param[in] arguments The arguments of the server, without the program name
/// @return The port on which the server would listen.
/// @throws ecf::InvalidCLIOption when the server refuses its options.
///
int selected_port(const std::vector<std::string>& arguments) {
    return ecf::UDPServerOptions(arguments).port();
}

///
/// @brief Waits, with a bound, for the launched server to exit, terminating it when the timeout expires.
///
/// @param[in,out] server The launched server
/// @return The exit status, or none when the server did not exit within 10 s.
///
std::optional<int> exit_status_within_10s(ecf::test::scaffold::Process& server) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!server.has_exited() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (!server.has_exited()) {
        server.terminate();
        return std::nullopt;
    }
    return server.wait();
}

///
/// @brief Waits, with a bound of 10 s, until the launched server has handled a request.
///
/// A server that handles requests has completed its start-up, so that it has bound all its ports. The request is sent
/// repeatedly, since a request sent before the port is bound is lost, and is one that the server only reports.
///
/// The test does not bind the port to find whether it is taken, since it could then make the bind of the server fail.
///
/// @param[in] server The launched server
/// @param[in] output The file receiving the output of the server
/// @param[in] port The port expected to receive the request
/// @return True once a request is handled; false when the server exits, or handles none in time.
///
bool handles_a_request(const ecf::test::scaffold::Process& server,
                       const fs::path& output,
                       const ecf::test::scaffold::Port& port) {
    using boost::asio::ip::udp;

    // With its terminating null character, as ecflow_udp_client sends it
    const std::string request = R"({"method":"probe"})";
    const udp::endpoint receiver(boost::asio::ip::address_v4::loopback(), static_cast<unsigned short>(port.value()));
    boost::asio::io_context io;
    udp::socket sender(io, udp::v4());

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline && !server.has_exited()) {
        boost::system::error_code lost; // the request is sent again
        sender.send_to(boost::asio::buffer(request.c_str(), request.size() + 1), receiver, 0, lost);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::ifstream in(output);
        const std::string text(std::istreambuf_iterator<char>(in), {});
        if (text.find("unknown method: probe") != std::string::npos) {
            return true;
        }
    }
    return false;
}

// The texts that no origin of the port accepts: no number, not a registered port, or one only once truncated to 16 bits
const std::vector<std::string> refused_ports{"",
                                             "udp",
                                             "8080x",
                                             "+8080",
                                             " 8080",
                                             "8080 ",
                                             "-1",
                                             "0",
                                             "80",
                                             "443",
                                             "1023",
                                             "49152",
                                             "65536",
                                             "66560",
                                             "73616",
                                             "4294975376",
                                             "99999999999999999999"};

} // namespace

BOOST_AUTO_TEST_SUITE(S_UDP)

BOOST_AUTO_TEST_SUITE(T_UDPServerLaunch)

BOOST_AUTO_TEST_CASE(can_launch_udp_server_default_parameters) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    // The UDP port comes from the environment, so that the command line stays free of options
    auto udp_port = reserve_udp_port();
    WithTestEnvironmentVariable ecf_udp_port("ECF_UDP_PORT", std::to_string(udp_port.value()));

    auto server = ecf::test::scaffold::Process(ecf::File::root_build_dir() + "/bin/ecflow_udp", {});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(error): ") == std::string::npos);
    BOOST_CHECK(out.find("(fatal): ") == std::string::npos);
}

BOOST_AUTO_TEST_CASE(can_launch_udp_server_default_parameters_verbose) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    // The UDP port comes from the environment, so that the command line carries only the option under test
    auto udp_port = reserve_udp_port();
    WithTestEnvironmentVariable ecf_udp_port("ECF_UDP_PORT", std::to_string(udp_port.value()));

    auto server = ecf::test::scaffold::Process(ecf::File::root_build_dir() + "/bin/ecflow_udp", {"--verbose"});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(error): ") == std::string::npos);
    BOOST_CHECK(out.find("(fatal): ") == std::string::npos);
}

BOOST_AUTO_TEST_CASE(can_launch_udp_server_custom_parameters_with_tcp_verbose) {
    ECF_NAME_THIS_TEST();

    auto udp_port = reserve_udp_port();
    auto server   = ecf::test::scaffold::Process(
        ecf::File::root_build_dir() + "/bin/ecflow_udp",
        {"--ecflow_port", "31415", "--ecflow_host", "custom", "--port", std::to_string(udp_port.value()), "--verbose"});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(error): ") == std::string::npos);
    BOOST_CHECK(out.find("(fatal): ") == std::string::npos);

    BOOST_CHECK(out.find("using custom ecflow host: custom") != std::string::npos);
    BOOST_CHECK(out.find("using custom ecflow port: 31415") != std::string::npos);
    BOOST_CHECK(out.find("using protocol TCP to communicate with ecFlow") != std::string::npos);
    BOOST_CHECK(out.find("using UDP port: " + std::to_string(udp_port.value())) != std::string::npos);
}

BOOST_AUTO_TEST_CASE(can_launch_udp_server_custom_parameters_with_http_verbose) {
    ECF_NAME_THIS_TEST();

    auto udp_port = reserve_udp_port();
    auto server   = ecf::test::scaffold::Process(ecf::File::root_build_dir() + "/bin/ecflow_udp",
                                                 {"--ecflow_port",
                                                  "31415",
                                                  "--ecflow_host",
                                                  "custom",
                                                  "--port",
                                                  std::to_string(udp_port.value()),
                                                  "--http",
                                                  "--verbose"});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(error): ") == std::string::npos);
    BOOST_CHECK(out.find("(fatal): ") == std::string::npos);

    BOOST_CHECK(out.find("using custom ecflow host: custom") != std::string::npos);
    BOOST_CHECK(out.find("using custom ecflow port: 31415") != std::string::npos);
    BOOST_CHECK(out.find("using protocol HTTP to communicate with ecFlow") != std::string::npos);
    BOOST_CHECK(out.find("using UDP port: " + std::to_string(udp_port.value())) != std::string::npos);
}

BOOST_AUTO_TEST_CASE(can_detect_invalid_httpx_option) {
    ECF_NAME_THIS_TEST();

    auto server = ecf::test::scaffold::Process(ecf::File::root_build_dir() + "/bin/ecflow_udp", {"--httpx"});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(fatal): ") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(launch_udp_server_based_on_envvar_custom_parameters) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    auto udp_port = reserve_udp_port();
    WithTestEnvironmentVariable ecf_port("ECF_PORT", "31415");
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "custom");
    WithTestEnvironmentVariable ecf_udp_port("ECF_UDP_PORT", std::to_string(udp_port.value()));

    auto server =
        ecf::test::scaffold::Process(ecf::File::root_build_dir() + "/bin/ecflow_udp", {"--http", "--verbose"});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(error): ") == std::string::npos);
    BOOST_CHECK(out.find("(fatal): ") == std::string::npos);

    BOOST_CHECK(out.find("using custom ecflow host: custom") != std::string::npos);
    BOOST_CHECK(out.find("using custom ecflow port: 31415") != std::string::npos);
    BOOST_CHECK(out.find("using protocol HTTP to communicate with ecFlow") != std::string::npos);
    BOOST_CHECK(out.find("using UDP port: " + std::to_string(udp_port.value())) != std::string::npos);
}

BOOST_AUTO_TEST_CASE(launch_udp_server_based_on_cli_options_overridden_envvar_custom_parameters) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    // Two ports are reserved: the environment names one, the command line another, and the latter must win
    auto env_udp_port = reserve_udp_port();
    auto udp_port     = reserve_udp_port();
    WithTestEnvironmentVariable ecf_port("ECF_PORT", "31415");
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "custom");
    WithTestEnvironmentVariable ecf_udp_port("ECF_UDP_PORT", std::to_string(env_udp_port.value()));

    auto server = ecf::test::scaffold::Process(ecf::File::root_build_dir() + "/bin/ecflow_udp",
                                               {"--ecflow_port",
                                                "31416",
                                                "--ecflow_host",
                                                "customx",
                                                "--port",
                                                std::to_string(udp_port.value()),
                                                "--verbose"});
    std::this_thread::sleep_for(std::chrono::seconds(1));
    server.terminate();

    auto out = server.read_stdout();
    std::cout << out << std::endl;
    BOOST_CHECK(out.find("(error): ") == std::string::npos);
    BOOST_CHECK(out.find("(fatal): ") == std::string::npos);

    BOOST_CHECK(out.find("using custom ecflow host: customx") != std::string::npos);
    BOOST_CHECK(out.find("using custom ecflow port: 31416") != std::string::npos);
    BOOST_CHECK(out.find("using protocol TCP to communicate with ecFlow") != std::string::npos);
    BOOST_CHECK(out.find("using UDP port: " + std::to_string(udp_port.value())) != std::string::npos);
    BOOST_CHECK(out.find("using UDP port: " + std::to_string(env_udp_port.value())) == std::string::npos);
}

///
/// @brief Verifies that the server binds the port that each origin selects, and no other port.
///
BOOST_AUTO_TEST_CASE(test_udp_server_binds_the_port_of_each_origin) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    for (const std::string option : {"", "--port", "-p"}) {
        BOOST_TEST_CONTEXT("Port selected by " << (option.empty() ? "ECF_UDP_PORT" : option)) {
            ClearedUDPEnvironment cleared;
            const auto environment_port = reserve_udp_port();
            const auto option_port      = reserve_udp_port();
            // The scan has no upper bound; a port in the ephemeral range of Linux could be taken meanwhile
            BOOST_REQUIRE_LT(std::max(environment_port.value(), option_port.value()), 32768U);
            const auto& selected = option.empty() ? environment_port : option_port;

            WithTestEnvironmentVariable variable("ECF_UDP_PORT", std::to_string(environment_port.value()));
            std::vector<std::string> arguments;
            if (!option.empty()) {
                arguments = {option, std::to_string(option_port.value())};
            }
            auto directory    = MakeDirectory{}.create();
            const auto output = directory.path() / "ecflow_udp.out";
            Process server(ecf::File::root_build_dir() + "/bin/ecflow_udp", arguments, directory.path(), output);
            BOOST_SCOPE_EXIT_ALL(&) {
                server.terminate();
            };
            const bool handled = handles_a_request(server, output, selected);
            std::ifstream in(output);
            BOOST_CHECK_MESSAGE(handled, "No request handled on port " << selected.value() << ": " << in.rdbuf());
            const auto ports    = bound_udp_ports(server.pid());
            const auto expected = {static_cast<int>(selected.value())};
            BOOST_CHECK_EQUAL_COLLECTIONS(ports.begin(), ports.end(), expected.begin(), expected.end());
        }
    }
}

///
/// @brief Verifies that the server exits with a diagnostic on the standard error when its port is refused.
///
BOOST_AUTO_TEST_CASE(test_udp_server_refuses_the_port) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    for (const auto& value : refused_ports) {
        for (const bool from_environment : {false, true}) {
            const std::string origin = from_environment ? "Environment variable ECF_UDP_PORT" : "--port";
            BOOST_TEST_CONTEXT(origin << " '" << value << "'") {
                ClearedUDPEnvironment cleared;
                WithTestEnvironmentVariable variable("ECF_UDP_PORT", from_environment ? value : "8080");
                std::vector<std::string> arguments;
                if (!from_environment) {
                    arguments = {"--port", value};
                }
                Process server(ecf::File::root_build_dir() + "/bin/ecflow_udp", arguments);
                BOOST_CHECK_EQUAL(exit_status_within_10s(server).value_or(-1), 1);
                BOOST_CHECK_EQUAL(server.read_stderr(),
                                  origin + ": invalid value '" + value + "': expected a value in [1024, 49151]\n");
            }
        }
    }
}

///
/// @brief Verifies that the server exits with status 1 when its port is in use.
///
BOOST_AUTO_TEST_CASE(test_udp_server_fails_when_the_port_is_in_use) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    using boost::asio::ip::udp;

    ClearedUDPEnvironment cleared;
    const auto port = reserve_udp_port();
    BOOST_REQUIRE_LT(port.value(), 32768U);
    boost::asio::io_context io;
    const udp::socket holder(io, {udp::v4(), static_cast<unsigned short>(port.value())});

    Process server(ecf::File::root_build_dir() + "/bin/ecflow_udp", {"--port", std::to_string(port.value())});
    BOOST_CHECK_EQUAL(exit_status_within_10s(server).value_or(-1), 1);
}

///
/// @brief Verifies that the help and the version are printed whatever port number an origin provides.
///
BOOST_AUTO_TEST_CASE(test_udp_server_information_ignores_the_port) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    const auto version = "version(" + ecf::Version::full() + ")";
    for (const std::string option : {"--help", "--version"}) {
        for (const bool from_environment : {false, true}) {
            for (const std::string port : {"0", "65536", "99999999999999999999"}) {
                BOOST_TEST_CONTEXT(option << " with " << (from_environment ? "ECF_UDP_PORT=" : "--port=") << port) {
                    ClearedUDPEnvironment cleared;
                    WithTestEnvironmentVariable variable("ECF_UDP_PORT", from_environment ? port : "8080");
                    std::vector<std::string> arguments{option};
                    if (!from_environment) {
                        arguments.push_back("--port=" + port);
                    }
                    Process server(ecf::File::root_build_dir() + "/bin/ecflow_udp", arguments);
                    BOOST_CHECK_EQUAL(exit_status_within_10s(server).value_or(-1), 0);
                    const auto output = server.read_stdout();
                    BOOST_CHECK_MESSAGE(
                        output.find(option == "--help" ? "--ecflow_port" : version) != std::string::npos, output);
                }
            }
        }
    }
}

///
/// @brief Verifies that the help and the version ignore ECF_UDP_PORT, but refuse a --port that is not a number.
///
BOOST_AUTO_TEST_CASE(test_udp_server_information_refuses_a_port_that_is_no_number) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    const auto status = [](const std::string& option, const std::vector<std::string>& port) {
        std::vector<std::string> arguments{option};
        arguments.insert(arguments.end(), port.begin(), port.end());
        Process server(ecf::File::root_build_dir() + "/bin/ecflow_udp", arguments);
        return exit_status_within_10s(server).value_or(-1);
    };
    for (const std::string option : {"--help", "--version"}) {
        BOOST_TEST_CONTEXT(option) {
            ClearedUDPEnvironment cleared;
            BOOST_CHECK_EQUAL(status(option, {"--port", "udp"}), 1);
            BOOST_CHECK_EQUAL(status(option, {"--port", ""}), 1);
            for (const std::string ignored : {"", "udp", " 8080"}) {
                WithTestEnvironmentVariable variable("ECF_UDP_PORT", ignored);
                BOOST_CHECK_EQUAL(status(option, {}), 0);
            }
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(T_UDPServerOptions)

///
/// @brief Verifies that each origin selects any of the registered ports.
///
BOOST_AUTO_TEST_CASE(test_allowed_ports) {
    ECF_NAME_THIS_TEST();

    using ecf::test::scaffold::WithTestEnvironmentVariable;

    for (const int port : {1024, 8080, 49151}) {
        ClearedUDPEnvironment cleared;
        BOOST_TEST_CONTEXT("Port " << port) {
            BOOST_CHECK_EQUAL(selected_port({"--port=" + std::to_string(port)}), port);
        }
        BOOST_TEST_CONTEXT("ECF_UDP_PORT=" << port) {
            WithTestEnvironmentVariable variable("ECF_UDP_PORT", std::to_string(port));
            BOOST_CHECK_EQUAL(selected_port({}), port);
        }
    }
}

///
/// @brief Verifies that each origin is refused any other value, with a diagnostic of one structure.
///
BOOST_AUTO_TEST_CASE(test_refused_ports) {
    ECF_NAME_THIS_TEST();

    const auto refusal = [](const std::vector<std::string>& arguments) -> std::string {
        try {
            return "accepted port " + std::to_string(selected_port(arguments));
        }
        catch (const ecf::InvalidPort& e) {
            return e.what();
        }
    };
    for (const auto& value : refused_ports) {
        const auto diagnostic = ": invalid value '" + value + "': expected a value in [1024, 49151]";
        ClearedUDPEnvironment cleared;
        for (const std::string option : {"--port", "-p"}) {
            BOOST_TEST_CONTEXT(option << " '" << value << "'") {
                BOOST_CHECK_EQUAL(refusal({option, value}), "--port" + diagnostic);
            }
        }
        BOOST_TEST_CONTEXT("ECF_UDP_PORT='" << value << "'") {
            ecf::test::scaffold::WithTestEnvironmentVariable variable("ECF_UDP_PORT", value);
            BOOST_CHECK_EQUAL(refusal({}), "Environment variable ECF_UDP_PORT" + diagnostic);
        }
    }
}

///
/// @brief Verifies that the server selects port 8080 when no origin provides a port.
///
BOOST_AUTO_TEST_CASE(test_default_port) {
    ECF_NAME_THIS_TEST();

    ClearedUDPEnvironment cleared;
    BOOST_CHECK_EQUAL(selected_port({}), 8080);
}

///
/// @brief Verifies that a line break in another variable does not provide a port.
///
BOOST_AUTO_TEST_CASE(test_other_variables_select_no_port) {
    ECF_NAME_THIS_TEST();

    using ecf::test::scaffold::WithTestEnvironmentVariable;

    ClearedUDPEnvironment cleared;
    WithTestEnvironmentVariable host("ECF_HOST", "localhost\nport=8083");
    BOOST_CHECK_EQUAL(selected_port({}), 8080);
    WithTestEnvironmentVariable variable("ECF_UDP_PORT", "8081");
    BOOST_CHECK_EQUAL(selected_port({}), 8081);
}

///
/// @brief Verifies that a line break in another variable does not request the help, which would skip the check.
///
BOOST_AUTO_TEST_CASE(test_other_variables_request_no_help) {
    ECF_NAME_THIS_TEST();

    using ecf::test::scaffold::WithTestEnvironmentVariable;

    ClearedUDPEnvironment cleared;
    WithTestEnvironmentVariable variable("ECF_UDP_PORT", "0");
    for (const std::string option : {"help", "version"}) {
        BOOST_TEST_CONTEXT(option) {
            WithTestEnvironmentVariable host("ECF_HOST", "localhost\n" + option + "=");
            BOOST_CHECK_THROW((void)selected_port({}), ecf::InvalidPort);
        }
    }
}

///
/// @brief Verifies that the command line selects the port whatever ECF_UDP_PORT holds, even an invalid value.
///
BOOST_AUTO_TEST_CASE(test_port_of_the_command_line_takes_precedence) {
    ECF_NAME_THIS_TEST();

    for (const std::string value : {"8081", "0", "udp", ""}) {
        for (const auto& arguments : std::vector<std::vector<std::string>>{{"--port=8082"}, {"-p", "8082"}}) {
            BOOST_TEST_CONTEXT("ECF_UDP_PORT='" << value << "' with " << arguments.front()) {
                ClearedUDPEnvironment cleared;
                ecf::test::scaffold::WithTestEnvironmentVariable port("ECF_UDP_PORT", value);
                BOOST_CHECK_EQUAL(selected_port(arguments), 8082);
            }
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
