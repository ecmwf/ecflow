// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/server/ServerOptions.hpp"

#include <iostream>
#include <system_error>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Message.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/core/cfg/Catalogue.hpp"
#include "ecflow/server/ServerEnvironment.hpp"

#ifdef ECF_OPENSSL
    #include "ecflow/base/Openssl.hpp"
#endif

using namespace ecf;

ServerOptions::ServerOptions(const CommandLine& cl) {

    namespace po = boost::program_options;

    auto description = MESSAGE("\n" << Version::description() << "\nServer options");
    po::options_description desc(description, po::options_description::m_default_line_length + 80);

    desc.add_options()("help,h",
                       "Help and version bypass server configuration and environment settings.\n"
                       "The number given to --port is then ignored; repeated options, and text where\n"
                       "a number is expected, are still rejected.\n"
                       "\n"
                       "The server reads the LANG for the locale. Please ensure that\n"
                       "locale is valid otherwise the server will abort on startup.\n"
                       "For a list of valid locale use 'locale -a'.\n"
                       "\n"
                       "The server will read the following environment variables:\n"
                       "ECF_PORT:\n"
                       "  Defines the port that the server will listen to.\n"
                       "  The port number must be consistent between client and server\n"
                       "  If two servers are started on the same machine with same port\n"
                       "  then a 'Address in use' error is shown and server will exit.\n"
                       "  The default value for client/server is 3141\n"
                       "ECF_HOME:\n"
                       "  This is the home/root for all '.ecf' scripts.\n"
                       "  When the server starts it will change directory to ECF_HOME,\n"
                       "  hence the directory must be accessible and writable.\n"
                       "  The default value is the current working directory\n"
                       "ECF_LOG:\n"
                       "  Overrides the name of log file.\n"
                       "  The default log file name is: <host>.<port>.ecf.log, i.e. machine1.3141.ecf.log\n"
                       "  this is required since we can have multiple servers for a single machine.\n"
                       "  Where each server will have a separate port number.\n"
                       "  Note: Any settings will be prepended with <host>.<port>.\n"
                       "ECF_CHECK:\n"
                       "  Defines the name of the check point file.\n"
                       "  This stores the state of the definition in memory,\n"
                       "  and allows recovery from crash. By default the server on start up will load\n"
                       "  the check point file or back up check point file if they exist.\n"
                       "  The default is <host>.<port>.ecf.check\n"
                       "  Any settings will be prepended with <host>.<port>.\n"
                       "ECF_CHECKOLD:\n"
                       "  The name of the backup checkpoint file\n"
                       "  default is <host>.<port>.ecf.check.b\n"
                       "  Any settings will be prepended with <host>.<port>.\n"
                       "ECF_CHECKINTERVAL:\n"
                       "  The interval in seconds within the server that the checkpoint file is saved\n"
                       "  Values less than 60 seconds are not recommended\n"
                       "  The default value is 120 seconds\n"
                       "ECF_LISTS:\n"
                       "  This variable is used to identify a file, that lists the user\n"
                       "  who can access the server via client commands. Each client command\n"
                       "  (ignoring child commands, i.e init, complete, event, meter, label, wait)\n"
                       "  will encode the user name of the process initiating the client request\n"
                       "  This is then compared with list of users in the ecf.lists file.\n"
                       "  If this file is empty, then no authentication is done.\n"
                       "  Each server can potentially have a different list.\n"
                       "  The default is <host>.<port>.ecf.lists if no ECF_LISTS is specified.\n"
                       "  Note: If the path to a ecf.lists is specified as i.e /var/tmp/ecflow/ecf.lists\n"
                       "        then no prefix is added, the path is kept as is.\n"
                       "        However if 'ECF_LISTS=ecf.lists' then this matches the default, and the\n"
                       "        server will expect <host>.<port>.ecf.lists \n"
                       "ECF_TASK_THRESHOLD:\n"
                       "  The Job generation process is expected to take less than 60 seconds\n"
                       "  This is used to aid debugging of task taking excessive times for job generation\n"
                       "  The causes can be:\n"
                       "    a/ Slow disk I/0, or when server is run an a virtual machine\n"
                       "    b/ Insufficient memory, when compared to the size of the scripts/definition\n"
                       "    c/ Large number of jobs submitted at the same time, and/or very large scripts\n"
                       "  Any task taking longer than the specified time in milliseconds will be logged.\n"
                       "  WAR:[..] Job generation for task /suite/family/dodgy_task took 5000ms,\n"
                       "  Exceeds ECF_TASK_THRESHOLD. The default threshold is 4000 milliseconds\n"
                       "  Note: 1000 milliseconds = 1 second\n"
                       "    export ECF_TASK_THRESHOLD=1500\n"
                       "ECF_PRUNE_NODE_LOG:\n"
                       "  The node log history is stored in memory and written to the checkpoint file as backup.\n"
                       "  Overtime this can build up. If the server is restored from a checkpoint file, then all\n"
                       "  node log/edit history older than 30 days is automatically pruned, thus saving space\n"
                       "  in memory and disk. The environment variable of this name can be used to alter the days.\n"
                       "  If set to zero all edit history is preserved.\n"
#ifdef ECF_OPENSSL
                       "ECF_SSL:\n"
                       "  Enables encrypted communication between client and server.\n"
                       "  You will need to ensure open ssl in installed on your system\n"
                       "  In order to use openssl, we need set up some certificates.\n"
                       "  (These will be self signed certificates, rather than a certificate authority).\n"
#endif
                       "\n"
                       "These settings, and others, can also be given by configuration files,\n"
                       "read from the current working directory when the server starts:\n"
                       "  - <host>.<port>.ecf.cfg:\n"
                       "      JSON, named after the host and port of the server, e.g.\n"
                       "      machine1.3141.ecf.cfg; the preferred way to configure the server\n"
                       "  - server_environment.cfg:\n"
                       "      one 'NAME = value' setting per line\n"
                       "\n"
                       "Each setting takes the value of the origin of highest precedence;\n"
                       "from lowest to highest:\n"
                       "  1. built-in defaults\n"
                       "  2. server_environment.cfg\n"
                       "  3. <host>.<port>.ecf.cfg\n"
                       "  4. environment variables\n"
                       "  5. command-line options\n"
                       "\n"
                       "The start-up log records the files read, and the source of each value.")(
        "port",
        po::value<std::string>(),
        "<int> The port on which the server listens: 80, 443 or a value in [1024, 49151]. default = 3141\n"
        "If set will override the environment variable ECF_PORT")(
        "ecfinterval", po::value<int>(), "<int> <Allowed range 1-60>  Submit jobs interval. For DEBUG/Test only")(
        "listen_report_file",
        po::value<std::string>(),
        "<file> Report in <file> that the server listens, once its port is bound, as a line with\n"
        "the process id and the port (e.g. '4321 3141'). Serves mainly the tests of ecFlow.\n"
        "A relative <file> is taken from the directory in which the server starts.\n"
        "The report is removed when the server terminates; a server killed leaves it behind")(
        "v6", "Use IPv6 TCP protocol. Default is IPv4")
#ifdef ECF_OPENSSL
        ("ssl", ecf::Openssl::ssl_info())
#endif
            ("http", "Enable server/client HTTP communication")(
                "dis_job_gen", "Disable job generation. For DEBUG/Test only.")("debug,d", "Enable debug output.")(
                "version,v",
                "Show ecflow version number,boost library version, compiler used and compilation date, then exit");

    try {
        const auto parsed_options =
            po::command_line_parser(cl.tokens()).options(desc).style(po::command_line_style::default_style).run();
        po::store(parsed_options, vm_);
        po::notify(vm_);
    }
    catch (const po::error& error) {
        throw ServerEnvironmentException("Invalid server command line: " + std::string(error.what()));
    }

    // With help or version, the number of the port is ignored. A text that is not a number is still refused, in the
    // words of the option parser. On a normal start, the catalogue checks the port.
    if (const auto port = vm_.find("port"); port != vm_.end() && (vm_.count("help") || vm_.count("version"))) {
        if (const auto& text = port->second.as<std::string>(); !cfg::is_integer(text)) {
            throw ServerEnvironmentException("Invalid server command line: the argument ('" + text +
                                             "') for option '--port' is invalid");
        }
    }

    if (vm_.count("listen_report_file")) {
        listen_report_file_ = vm_["listen_report_file"].as<std::string>();
        if (listen_report_file_.empty()) {
            throw ServerEnvironmentException("Invalid server command line: --listen_report_file requires a file name");
        }
        // Relative to the directory in which the server starts, before it changes into ECF_HOME
        std::error_code error;
        const auto absolute = fs::absolute(listen_report_file_, error);
        if (error) {
            throw ServerEnvironmentException("Invalid server command line: --listen_report_file " +
                                             listen_report_file_ + ": " + error.message());
        }
        listen_report_file_ = absolute.string();
    }

    if (vm_.count("help")) {
        std::cout << desc << "\n";
    }

    if (vm_.count("version")) {
        std::cout << Version::description() << "\n";
    }
}

std::map<std::string, std::string> ServerOptions::options() const {
    std::map<std::string, std::string> options;
    for (const auto& [name, value] : vm_) {
        // --ecfinterval holds the integer parsed; the options with a text, the text; the switches, no value
        if (const auto* number = boost::any_cast<int>(&value.value())) {
            options.emplace(name, std::to_string(*number));
        }
        else if (const auto* text = boost::any_cast<std::string>(&value.value())) {
            options.emplace(name, *text);
        }
        else {
            options.emplace(name, std::string{});
        }
    }
    return options;
}

bool ServerOptions::help_option() const {
    return vm_.count("help");
}

bool ServerOptions::version_option() const {
    return vm_.count("version");
}
