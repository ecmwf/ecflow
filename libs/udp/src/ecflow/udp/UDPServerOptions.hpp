// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <boost/program_options.hpp>

namespace ecf {

class InvalidCLIOption : public std::logic_error {
public:
    explicit InvalidCLIOption(const std::string& error)
        : logic_error(error) {}
    InvalidCLIOption(const InvalidCLIOption&) = default;
    ~InvalidCLIOption() override;
};

///
/// @brief Reports a refused port: the message names the origin of the port, the value, and the accepted ports.
///
class InvalidPort : public InvalidCLIOption {
public:
    using InvalidCLIOption::InvalidCLIOption;
};

/**
 * Processes the CLI options used by ecFlow UDP server, including any environment variables that need to be considered.
 */
class UDPServerOptions {
public:
    UDPServerOptions(const std::vector<std::string>& argv);

    ~UDPServerOptions() = default;

    bool get_option(const std::string& option) const { return variables.count(option) > 0; }

    template <typename U, std::enable_if_t<!std::is_same_v<bool, U>, bool> = true>
    std::optional<U> get_optional_option(const std::string& option) const {
        if (variables.count(option) > 0) {
            return variables[option].template as<U>();
        }
        return std::nullopt;
    }

    ///
    /// @brief Returns the port on which the server listens.
    ///
    /// Requires a command line without help and version, for which the port is not selected.
    ///
    /// @return The port given by `--port`, or else by `ECF_UDP_PORT`, or else 8080.
    ///
    std::uint16_t port() const { return selected_port; }

    bool has_help() const { return get_option(OPTION_HELP); }
    bool has_version() const { return get_option(OPTION_VERSION); }
    bool has_verbose() const { return get_option(OPTION_VERBOSE); }

    bool has_http() const { return get_option(OPTION_ECFLOW_HTTP); }

    const boost::program_options::options_description& get_description() const { return general; }

    static boost::program_options::options_description create_options();

public:
    static inline const char* OPTION_HELP        = "help";
    static inline const char* OPTION_VERSION     = "version";
    static inline const char* OPTION_VERBOSE     = "verbose";
    static inline const char* OPTION_PORT        = "port";
    static inline const char* OPTION_ECFLOW_HOST = "ecflow_host";
    static inline const char* OPTION_ECFLOW_PORT = "ecflow_port";
    static inline const char* OPTION_ECFLOW_HTTP = "http";

private:
    ///
    /// @brief Selects the port of the server, unless help or version is requested.
    ///
    /// @throws InvalidPort if the text of the origin that selects the port is not that of a registered port, 1024 to
    /// 49151.
    /// @throws InvalidCLIOption if, with help or version, the text of --port is not a number.
    ///
    void select_port();

    boost::program_options::options_description general;
    boost::program_options::variables_map variables;
    std::uint16_t selected_port{8080};
};

} // namespace ecf
