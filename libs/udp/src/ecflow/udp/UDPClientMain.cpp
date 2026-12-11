// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstring>
#include <iostream>
#include <utility>

#include "ecflow/core/ecflow_version.h"
#include "ecflow/udp/UDPClient.hpp"

int main(int argc, char* argv[]) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::cout << "Ecflow UDP client version(" << ECFLOW_VERSION << ")" << std::endl;
        return EXIT_SUCCESS;
    }
    if (argc == 2 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0)) {
        std::cout << "Usage: ecflow_udp_client <host> <port> <request>\n"
                     "       ecflow_udp_client --version\n"
                     "       ecflow_udp_client --help | -h\n"
                     "\n"
                     "Sends the request, a text payload, to the ecFlow UDP server listening at <host>:<port>."
                  << std::endl;
        return EXIT_SUCCESS;
    }
    if (argc != 4) {
        std::cerr << "Usage: ecflow_udp_client <host> <port> <request>" << std::endl;
        return EXIT_FAILURE;
    }

    try {
        std::string host    = argv[1];
        std::string port    = argv[2];
        std::string request = argv[3];

        ecf::UDPClient client(host, port);
        client.send(request);
    }
    catch (std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    catch (...) {
        std::cerr << "Unknown error..." << std::endl;
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
