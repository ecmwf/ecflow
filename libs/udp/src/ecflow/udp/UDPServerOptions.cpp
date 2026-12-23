// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/udp/UDPServerOptions.hpp"

#include "ecflow/core/Environment.hpp"
#include "ecflow/core/cfg/Catalogue.hpp"
#include "ecflow/udp/UDPServerEnvironment.hpp"

namespace ecf {

InvalidCLIOption::~InvalidCLIOption() = default;

namespace {

template <typename... Args>
std::string as_string(Args... args) {
    std::ostringstream ss;
    ((ss << args), ...);
    return ss.str();
}

} // namespace

UDPServerOptions::UDPServerOptions(const std::vector<std::string>& argv)
    : general{create_options()},
      variables{} {

    namespace po = boost::program_options;

    po::options_description all_options("All");
    all_options.add(general);

    try {
        // Collect command line options
        po::command_line_parser parser{argv};
        parser.options(all_options)
            .style(po::command_line_style::default_style | po::command_line_style::allow_slash_for_short);
        auto cli_options = parser.run();
        po::store(cli_options, variables);

        // Collect environment options
        // note: even though being processed later, environment options do not override cli options!
        UDPServerEnvironment environment;
        std::istringstream ss(environment.as_configuration_file());
        // note: only these options are taken, as a line break in a value could otherwise provide any other option
        po::options_description environment_options("Environment");
        for (const auto& option : all_options.options()) {
            const auto& name = option->long_name();
            if (name == OPTION_VERBOSE || name == OPTION_ECFLOW_HOST || name == OPTION_ECFLOW_PORT) {
                environment_options.add(option);
            }
        }
        auto env_options = po::parse_config_file(ss, environment_options, true);
        po::store(env_options, variables);

        po::notify(variables);

        select_port();
    }
    catch (const po::error& error) {
        throw InvalidCLIOption(error.what());
    }
}

void UDPServerOptions::select_port() {
    // The command line replaces the environment variable, which is then not checked
    auto text                   = get_optional_option<std::string>(OPTION_PORT);
    const bool from_environment = !text;
    if (from_environment) {
        text = ecf::environment::fetch<std::string>(UDPServerEnvironment::ECF_UDP_PORT);
    }
    if (!text) {
        return;
    }

    // With help or version, the variable is ignored, as is the number of the option. Any other text of the option is
    // still refused, in the words of the option parser
    if (has_help() || has_version()) {
        if (!from_environment && !cfg::is_integer(*text)) {
            throw InvalidCLIOption("the argument ('" + *text + "') for option '--port' is invalid");
        }
        return;
    }

    static const cfg::Setting setting(cfg::Key("ecflow.udp.port"),
                                      cfg::Type::Integer,
                                      std::nullopt,
                                      {},
                                      cfg::checks::range(1024, 49151),
                                      {},
                                      "expected a value in [1024, 49151]");
    const auto origin =
        from_environment ? std::string("Environment variable ") + UDPServerEnvironment::ECF_UDP_PORT : "--port";
    try {
        selected_port = static_cast<std::uint16_t>(std::get<std::int64_t>(cfg::parse_from(setting, *text, origin)));
    }
    catch (const cfg::ConfigurationError& error) {
        throw InvalidPort(error.what());
    }
}

boost::program_options::options_description UDPServerOptions::create_options() {

    namespace po = boost::program_options;

    po::options_description general{"General"};
    // clang-format off
    general.add_options()
        (as_string(OPTION_HELP, ",h").c_str(),
                        "Display options help")
        (as_string(OPTION_VERSION, ",v").c_str(),
                        "Display version information")
        (as_string(OPTION_VERBOSE).c_str(),
                        "Display debug information during execution")
        (as_string(OPTION_PORT, ",p").c_str(), po::value<std::string>(),
                        "The port to listen for UDP packets: a value in [1024, 49151] (default: 8080)")
        (as_string(OPTION_ECFLOW_HOST).c_str(), po::value<std::string>(),
                        "The ecFlow server port to forward requests")
        (as_string(OPTION_ECFLOW_PORT).c_str(), po::value<size_t>()->default_value(3141),
                        "The ecFlow server port to forward requests")
        (as_string(OPTION_ECFLOW_HTTP).c_str(),
                        "Use HTTP protocol to communicate with ecFlow (default: false)");
    // clang-format on

    return general;
}

} // namespace ecf
