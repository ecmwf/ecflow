// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/base/ServerProtocol.hpp"
#include "ecflow/core/Enumerate.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/udp/RequestHandler.hpp"
#include "ecflow/udp/Trace.hpp"
#include "ecflow/udp/UDPServer.hpp"
#include "ecflow/udp/UDPServerOptions.hpp"

static void run_server(uint16_t port) {
    ecf::RequestHandler handler;
    ecf::UDPServer server{handler, port};
    server.run();
}

static int launch_server(uint16_t port) {
    TRACE_NFO("UDPServerMain", "starting server on port ", port)

    try {
        run_server(port);
    }
    catch (const std::exception& e) {
        TRACE_FATAL("UDPServerMain", e.what())
        return EXIT_FAILURE;
    }
    catch (...) {
        TRACE_FATAL("UDPServerMain", "unknown error detected")
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

int main(int argc, char* argv[]) try {

    std::vector<std::string> args(argv + 1, argv + argc);
    ecf::UDPServerOptions options(args);

    if (options.has_help()) {
        std::cout << std::endl << "  ecFlow UDP" << std::endl << std::endl;
        std::cout << options.get_description() << std::endl;
        return EXIT_SUCCESS;
    }
    if (options.has_version()) {
        std::cout << ecf::Version::description() << std::endl;
        return EXIT_SUCCESS;
    }

    auto verbose = options.has_verbose();
    TRACE_VERBOSE(verbose)

    {
        // Ensure the Client uses the ecFlow host+port
        auto ecflow_host = options.get_optional_option<std::string>(ecf::UDPServerOptions::OPTION_ECFLOW_HOST);
        if (ecflow_host) {
            TRACE_NFO("UDPServerMain", "using custom ecflow host: ", ecflow_host.value());
            setenv(ecf::environment::ECF_HOST, ecflow_host.value().c_str(), 1);
        }
        else {
            TRACE_NFO("UDPServerMain", "using default ecflow host: localhost");
        }

        auto ecflow_port = options.get_optional_option<size_t>(ecf::UDPServerOptions::OPTION_ECFLOW_PORT);
        if (ecflow_port) {
            TRACE_NFO("UDPServerMain", "using custom ecflow port: ", ecflow_port.value());
            setenv(ecf::environment::ECF_PORT, std::to_string(ecflow_port.value()).c_str(), 1);
        }
        else {
            TRACE_NFO("UDPServerMain", "using default ecflow port: 3141");
        }

        auto ecflow_http = options.has_http();
        if (ecflow_http) {
            TRACE_NFO("UDPServerMain", "using protocol HTTP to communicate with ecFlow");
            const auto selected = std::string{ecf::Enumerate<ecf::Protocol>::as_string(ecf::Protocol::Http)};
            setenv(ecf::environment::ECF_HOST_PROTOCOL, selected.c_str(), 1);
        }
        else {
            TRACE_NFO("UDPServerMain", "using protocol TCP to communicate with ecFlow");
        }

        // The clients read no password file: an empty value disables the file named by each variable, and its
        // default file under $HOME/.ecflowrc, which an undefined variable would select
        setenv(ecf::environment::ECF_PASSWD, "", 1);
        setenv(ecf::environment::ECF_CUSTOM_PASSWD, "", 1);

        const auto port = options.port();
        TRACE_NFO("UDPServerMain", "using UDP port: ", port);

        return launch_server(port);
    }
}
catch (ecf::InvalidPort& e) {
    std::cerr << e.what() << std::endl;
    return EXIT_FAILURE;
}
catch (ecf::InvalidCLIOption& e) {
    TRACE_FATAL("UDPServerMain", "Invalid CLI option detected: ", e.what());
    return EXIT_FAILURE;
}
catch (std::exception& e) {
    TRACE_FATAL("UDPServerMain", "Unexpected problem detected: ", e.what());
    return EXIT_FAILURE;
}
catch (...) {
    TRACE_FATAL("UDPServerMain", "Unknown problem detected. Cowardly giving up!...");
    return EXIT_FAILURE;
}
