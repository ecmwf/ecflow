// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdlib>
#include <string>

namespace ecf::http {

///
/// @brief Returns the default directory of the SSL certificates, $HOME/.ecflowrc/ssl.
///
/// An unset HOME is taken as empty, as a shell expands it, so that the program can start, e.g. to answer --version.
///
/// @return The default directory of the SSL certificates.
///
inline std::string default_cert_directory() {
    const char* home = std::getenv("HOME");
    return std::string(home != nullptr ? home : "") + "/.ecflowrc/ssl";
}

struct Options
{
    bool verbose{false};                                  // ECF_RESTAPI_VERBOSE
    bool no_ssl{false};                                   // ECF_RESTAPI_NOSSL
    int polling_interval{10};                             // ECF_RESTAPI_POLLING_INTERVAL
    int port{8080};                                       // ECF_RESTAPI_PORT
    std::string ecflow_host{"localhost"};                 // ECF_HOST
    int ecflow_port{3141};                                // ECF_PORT
    std::string host_protocol{""};                        // ECF_HOST_PROTOCOL
    std::string tokens_file{"api-tokens.json"};           // ECF_RESTAPI_TOKENS_FILE
    std::string cert_directory{default_cert_directory()}; // ECF_RESTAPI_CERT_DIRECTORY
    int max_polling_interval{300};                        // ECF_RESTAPI_MAX_POLLING_INTERVAL
    std::string listen_report_file{};                     // --listen_report_file
};

extern Options opts;

} // namespace ecf::http
