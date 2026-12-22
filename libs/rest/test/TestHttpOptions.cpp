// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#define BOOST_TEST_MODULE Test_HttpOptions
#include <list>
#include <string>
#include <vector>

#include <boost/test/included/unit_test.hpp>

#include "ecflow/http/HttpServer.hpp"
#include "ecflow/http/Options.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

//
// These tests read the options of ecflow_http in the test process, without running the service, so that they select
// ports that a test cannot bind. They have a program of their own, since s_http runs a service that uses the same
// global options.
//

namespace {

using ecf::test::scaffold::WithoutTestEnvironmentVariable;
using ecf::test::scaffold::WithTestEnvironmentVariable;

///
/// @brief Isolates the options of ecflow_http from the environment of the test, and from the other tests.
///
/// Clears the variables that select the port and those that reading the options sets, and restores them, as well as
/// the global options, on destruction.
///
class IsolatedOptions {
public:
    IsolatedOptions()
        : original_{ecf::http::opts} {
        for (const auto* name :
             {"ECF_RESTAPI_PORT", "ECF_HOST", "ECF_PORT", "ECF_HOST_PROTOCOL", "ECF_PASSWD", "ECF_CUSTOM_PASSWD"}) {
            cleared_.emplace_back(name);
        }
        ecf::http::opts = ecf::http::Options{};
    }

    IsolatedOptions(const IsolatedOptions&)            = delete;
    IsolatedOptions& operator=(const IsolatedOptions&) = delete;

    ~IsolatedOptions() { ecf::http::opts = original_; }

private:
    ecf::http::Options original_;
    std::list<WithoutTestEnvironmentVariable> cleared_;
};

///
/// @brief Returns the port that ecflow_http selects, without binding it.
///
/// @param[in] arguments The arguments of the service, without the program name
/// @return The port on which the service would listen.
/// @throws std::exception when the service refuses its options.
///
int selected_port(std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), "ecflow_http");
    std::vector<char*> argv;
    for (auto& argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    ecf::http::HttpServer server(static_cast<int>(arguments.size()), argv.data());
    return ecf::http::opts.port;
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Http)

BOOST_AUTO_TEST_SUITE(T_Options)

///
/// @brief Verifies that the service selects port 8080 when no origin provides a port.
///
BOOST_AUTO_TEST_CASE(test_default_port) {
    ECF_NAME_THIS_TEST();

    IsolatedOptions isolated;
    BOOST_CHECK_EQUAL(selected_port({}), 8080);
}

///
/// @brief Verifies that the command line selects the port whatever ECF_RESTAPI_PORT holds, even an invalid value.
///
BOOST_AUTO_TEST_CASE(test_port_of_the_command_line_takes_precedence) {
    ECF_NAME_THIS_TEST();

    for (const std::string value : {"8081", "0", "http", ""}) {
        for (const auto& arguments : std::vector<std::vector<std::string>>{{"--port=8082"}, {"-p", "8082"}}) {
            BOOST_TEST_CONTEXT("ECF_RESTAPI_PORT='" << value << "' with " << arguments.front()) {
                IsolatedOptions isolated;
                WithTestEnvironmentVariable port("ECF_RESTAPI_PORT", value);
                BOOST_CHECK_EQUAL(selected_port(arguments), 8082);
            }
        }
    }
}

///
/// @brief Verifies that each origin selects any of the allowed ports.
///
BOOST_AUTO_TEST_CASE(test_allowed_ports) {
    ECF_NAME_THIS_TEST();

    for (const int port : {80, 443, 1024, 8080, 49151}) {
        BOOST_TEST_CONTEXT("Port " << port) {
            IsolatedOptions isolated;
            BOOST_CHECK_EQUAL(selected_port({"--port=" + std::to_string(port)}), port);
        }
        BOOST_TEST_CONTEXT("ECF_RESTAPI_PORT=" << port) {
            IsolatedOptions isolated;
            WithTestEnvironmentVariable variable("ECF_RESTAPI_PORT", std::to_string(port));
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
        catch (const std::exception& e) {
            return e.what();
        }
    };
    for (const std::string value : {"",
                                    "http",
                                    "8080x",
                                    "+8080",
                                    " 8080",
                                    "8080 ",
                                    "-1",
                                    "0",
                                    "79",
                                    "81",
                                    "442",
                                    "444",
                                    "1023",
                                    "49152",
                                    "65536",
                                    "73616",
                                    "4294975376",
                                    "99999999999999999999"}) {
        const auto diagnostic = ": invalid value '" + value + "': expected 80, 443 or a value in [1024, 49151]";
        for (const std::string option : {"--port", "-p"}) {
            BOOST_TEST_CONTEXT(option << " '" << value << "'") {
                IsolatedOptions isolated;
                BOOST_CHECK_EQUAL(refusal({option, value}), "--port" + diagnostic);
            }
        }
        BOOST_TEST_CONTEXT("ECF_RESTAPI_PORT='" << value << "'") {
            IsolatedOptions isolated;
            WithTestEnvironmentVariable variable("ECF_RESTAPI_PORT", value);
            BOOST_CHECK_EQUAL(refusal({}), "Environment variable ECF_RESTAPI_PORT" + diagnostic);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
