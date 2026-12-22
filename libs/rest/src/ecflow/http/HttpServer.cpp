// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/http/HttpServer.hpp"

#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <optional>
#include <pthread.h>
#include <stdexcept>
#include <thread>

#include <boost/program_options.hpp>
#include <sys/socket.h>

#include "ecflow/base/ServerProtocol.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Enumerate.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/core/cfg/Catalogue.hpp"
#include "ecflow/http/Api.hpp"
#include "ecflow/http/DefsStorage.hpp"
#include "ecflow/http/HttpServerException.hpp"
#include "ecflow/http/JSON.hpp"
#include "ecflow/http/Options.hpp"

namespace ecf::http {

HttpServer::HttpServer(int argc, char** argv) {
    parse_args(argc, argv);
}

void read_environment() {
    ecf::environment::get("ECF_RESTAPI_VERBOSE", opts.verbose);
    ecf::environment::get("ECF_RESTAPI_NOSSL", opts.no_ssl);
    ecf::environment::get("ECF_RESTAPI_POLLING_INTERVAL", opts.polling_interval);
    ecf::environment::get(ecf::environment::ECF_HOST, opts.ecflow_host);
    ecf::environment::get(ecf::environment::ECF_PORT, opts.ecflow_port);
    ecf::environment::get("ECF_RESTAPI_TOKENS_FILE", opts.tokens_file);
    ecf::environment::get("ECF_RESTAPI_CERT_DIRECTORY", opts.cert_directory);
    ecf::environment::get("ECF_RESTAPI_MAX_UPDATE_INTERVAL", opts.max_polling_interval);
    ecf::environment::get(ecf::environment::ECF_HOST_PROTOCOL, opts.host_protocol);
}

namespace {

// Returns the port that the service listens on, from the text of the origin named
int checked_port(const std::string& origin, const std::string& text) {
    static const ecf::cfg::Setting setting(ecf::cfg::Key("ecflow.http.port"),
                                           ecf::cfg::Type::Integer,
                                           std::nullopt,
                                           {},
                                           ecf::cfg::checks::listening_port(),
                                           {},
                                           std::string(ecf::cfg::checks::listening_port_expected));
    return static_cast<int>(std::get<std::int64_t>(ecf::cfg::parse_from(setting, text, origin)));
}

} // namespace

void HttpServer::parse_args(int argc, char** argv) const {

    // TODO[MB]: This essentially creates an Options object, thus makes more sense that move ability to Options.hpp

    namespace po = boost::program_options;

    po::options_description desc("Allowed options", 100);

    read_environment();

    // clang-format off

   bool verbose = false;
   bool no_ssl = false;
   bool backend_http = false;
   std::string port;

   desc.add_options()
       ("cert_directory", po::value(&opts.cert_directory), "directory where certificates are found (default: $HOME/.ecflowrc/ssl)")
       ("ecflow_host", po::value(&opts.ecflow_host), "hostname of ecflow server (default: localhost)")
       ("ecflow_port", po::value(&opts.ecflow_port), "port of ecflow server (default: 3141)")
       ("help,h", "print help message")
       ("max_polling_interval", po::value(&opts.max_polling_interval), "maximum polling interval in seconds, set to 0 to disable drift (default: 300)")
       ("no_ssl", po::bool_switch(&no_ssl), "disable ssl (default: false)")
       ("port,p", po::value(&port), "port to listen: 80, 443 or a value in [1024, 49151] (default: 8080)")
       ("polling_interval", po::value(&opts.polling_interval), "interval in seconds to poll ecflow server for updates (default: 10)")
       ("tokens_file", po::value(&opts.tokens_file), "location of api tokens file (default: api-tokens.json)")
       ("verbose,v", po::bool_switch(&verbose), "enable verbose mode")
       ("version", "print the version of ecflow_http, then exit")
       ("http", po::bool_switch(&backend_http), "use http as protocol to communicate with server (default: false)")
       ("listen_report_file", po::value(&opts.listen_report_file), "file reporting the process id and port while the server listens, mainly for testing (default: none)");

    // clang-format on

    po::variables_map opt;
    po::store(po::command_line_parser(argc, argv).options(desc).run(), opt);
    po::notify(opt);

    // The options and the version are printed at once, without starting the server. The number of the port is then
    // ignored; a text that is not a number is still refused, in the words of the option parser
    if ((opt.count("help") || opt.count("version")) && opt.count("port") && !ecf::cfg::is_integer(port)) {
        throw std::runtime_error("the argument ('" + port + "') for option '--port' is invalid");
    }
    if (opt.count("help")) {
        std::cout << desc << std::endl;
        std::exit(EXIT_SUCCESS);
    }
    if (opt.count("version")) {
        std::cout << ecf::Version::description() << std::endl;
        std::exit(EXIT_SUCCESS);
    }
    // The command line replaces the environment variable, which is then not checked
    if (opt.count("port")) {
        opts.port = checked_port("--port", port);
    }
    else if (const auto text = ecf::environment::fetch<std::string>("ECF_RESTAPI_PORT")) {
        opts.port = checked_port("Environment variable ECF_RESTAPI_PORT", *text);
    }
    if (opt.count("listen_report_file") && opts.listen_report_file.empty()) {
        throw std::runtime_error("--listen_report_file requires a file name");
    }
    if (verbose) {
        opts.verbose = true;
    }
    if (no_ssl) {
        opts.no_ssl = true;
    }
    if (backend_http) {
        //
        // Since the backend is running HTTP, we need to use HTTP to communicate with it
        // This assumes that the backend runs on the same machine as the REST API and thus the
        // communication is always done via HTTP (and never over HTTPS)
        //
        // In case the backend become accessible HTTPS, we would need another option --https to specify the protocol
        //
        const std::string selected{ecf::Enumerate<ecf::Protocol>::to_string(ecf::Protocol::Http).value()};
        opts.host_protocol = selected;
    }

    setenv(ecf::environment::ECF_HOST, opts.ecflow_host.c_str(), 1);
    setenv(ecf::environment::ECF_PORT, ecf::convert_to<std::string>(opts.ecflow_port).c_str(), 1);
    setenv(ecf::environment::ECF_HOST_PROTOCOL, opts.host_protocol.c_str(), 1);
    // The clients read no password file: an empty value disables the file named by each variable, and its default
    // file under $HOME/.ecflowrc, which an undefined variable would select
    setenv(ecf::environment::ECF_PASSWD, "", 1);
    setenv(ecf::environment::ECF_CUSTOM_PASSWD, "", 1);
}

void apply_listeners(httplib::Server& http_server) {

    const auto dump_headers = [](const httplib::Headers& headers, std::ostream& ss) {
        for (const auto& [key, value] : headers) {
            ss << key << ": " << value << "\n";
        }
    };

    const auto format = [&dump_headers](const httplib::Request& req, const httplib::Response& res) {
        std::ostringstream ss;

        ss << '\n';

        ss << "*** REQUEST ***\n";
        ss << req.method << " " << req.version << " " << req.path;
        char sep = '?';
        for (const auto& [parameter, value] : req.params) {
            ss << sep << parameter << "=" << value;
            sep = '&';
        }
        ss << '\n';

        ss << "-=- header(s):\n";
        dump_headers(req.headers, ss);

        if (!req.body.empty()) {
            ss << "-=- body:\n";
            ss << req.body << "\n";
        }

        ss << '\n';
        ss << "*** RESPONSE ***\n";
        ss << res.status << " " << res.version << "\n";

        ss << "-=- header(s):\n";
        dump_headers(res.headers, ss);

        if (!res.body.empty()) {
            ss << "-=- body:\n";
            ss << res.body << "\n";
        }

        return ss.str();
    };

    // Against a server using Permissions, every request is refused, whatever its route
    http_server.set_pre_routing_handler([](const httplib::Request& req, httplib::Response& res) {
        if (!server_uses_permissions()) {
            return httplib::Server::HandlerResponse::Unhandled;
        }
        const ojson j = {{"code", HttpStatusCode::client_error_forbidden},
                         {"message", permissions_refusal()},
                         {"path", req.path},
                         {"method", req.method}};
        res.set_content(j.dump(), "application/json");
        res.status = HttpStatusCode::client_error_forbidden;
        res.set_header("Access-Control-Allow-Origin", "*");
        return httplib::Server::HandlerResponse::Handled;
    });

    http_server.set_exception_handler([](const httplib::Request& req, httplib::Response& res, std::exception_ptr ep) {
        try {
            std::rethrow_exception(ep);
        }
        catch (const std::exception& e) {
            if (opts.verbose) {
                printf("Exception: Error 500: %s\n", e.what());
            }
            ojson j;
            j["status"]  = res.status;
            j["message"] = e.what();
            j["path"]    = req.path;
            j["method"]  = req.method;
            if (req.body.empty() == false) {
                j["body"] = req.body;
            }
            res.set_content(j.dump(), "application/json");
        }
        catch (...) {
            if (opts.verbose) {
                printf("Unknown exception occurred\n");
            }
        }
    });

    http_server.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
        if (opts.verbose) {
            printf("error_handler called: Error: %d\n", res.status);
        }

        // Usually no need to modify response fields -- they should be configured now, as
        // error handler is called *after* httplib finds out that status is >= 400
        //
        // Exception is when errorhandler is called so that it does not go through the
        // registered endpoints

        if (res.body.empty()) {
            ojson j;
            j["path"]   = req.path;
            j["status"] = res.status;
            res.set_content(j.dump(), "application/json");
        }
    });

    http_server.set_logger([&format](const httplib::Request& req, const httplib::Response& res) {
        const std::string str = format(req, res);
        // using iostream-based output crashes with many threads calling
        if (opts.verbose) {
            printf("%s\n", str.c_str());
        }
    });
}

namespace {

///
/// @brief Sets the options of the listening socket: SO_REUSEADDR only, the option ecflow_server sets on its own socket.
///
/// The service then binds a port whose earlier connections, left by a socket with the same option, are still in
/// TIME_WAIT, and so restarts at once on its port, but no longer a port on which another socket listens on every
/// address. Connections in TIME_WAIT left by a socket without SO_REUSEADDR (such as those of an earlier version, which
/// set SO_REUSEPORT only) refuse the bind on Linux until they expire. SO_REUSEPORT, set by cpp-httplib by
/// default, would let a second process of the same user bind the port of a running service, and share its
/// connections. The system can still accept a listener on a specific address of the port (as macOS does, for a
/// socket with SO_REUSEADDR), as for ecflow_server.
///
/// @param[in] sock The socket, not yet bound
///
void set_listening_socket_options(socket_t sock) {
    const int yes = 1;
    // A failure is reported, but not fatal: the bind is then refused only while connections are in TIME_WAIT
    if (::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) != 0) {
        const int error = errno;
        std::cerr << "Failed to set SO_REUSEADDR on the listening socket: " << std::strerror(error) << std::endl;
    }
}

} // namespace

namespace {

//
// The stop on SIGTERM and SIGINT
//

// The requests to stop the server, shared by the thread waiting for the signals, the shutdown route, and the server
// that serves requests; at most one server serves requests at a time in a process
struct StopRequests
{
    std::mutex mutex;
    std::condition_variable changed;
    bool armed     = false; // a server serves requests, and stops on a request
    bool requested = false; // a stop is requested
};

StopRequests& stop_requests() {
    // Never destroyed, since the detached thread waiting for the signals can use it until the process ends
    static auto& requests = *new StopRequests();
    return requests;
}

// Requests the stop of the server that serves requests; returns false when no server serves requests
bool request_stop_if_armed() {
    auto& requests = stop_requests();
    std::scoped_lock lock(requests.mutex);
    if (!requests.armed) {
        return false;
    }
    requests.requested = true;
    requests.changed.notify_all();
    return true;
}

// Waits for the given signals, for the life of the process: while a server serves requests, a signal requests its stop;
// otherwise, the signal takes its default action
void wait_for_stop_signals(sigset_t signals) {
    for (;;) {
        int signal = 0;
        if (const int error = ::sigwait(&signals, &signal); error != 0) {
            if (error == EINTR) {
                continue;
            }
            std::cerr << "Failed to wait for the stop signals: " << std::strerror(error) << std::endl;
            return;
        }
        if (request_stop_if_armed()) {
            continue;
        }
        // No server serves requests: the default action, as when the signal is not handled
        std::signal(signal, SIG_DFL);
        sigset_t one;
        sigemptyset(&one);
        sigaddset(&one, signal);
        ::pthread_sigmask(SIG_UNBLOCK, &one, nullptr);
        ::raise(signal);
        // Still running: the system applies no default action (as for the first process of a container), and the
        // signal is waited for again
        ::pthread_sigmask(SIG_BLOCK, &one, nullptr);
    }
}

// Stops the given server, once, on a stop request, for as long as the object exists
class StopOnRequest {
public:
    explicit StopOnRequest(httplib::Server& server)
        : server_{server} {
        auto& requests = stop_requests();
        {
            std::scoped_lock lock(requests.mutex);
            requests.armed     = true;
            requests.requested = false;
        }
        try {
            thread_ = std::thread([this]() { stop_on_request(); });
        }
        catch (...) {
            disarm();
            throw;
        }
    }

    StopOnRequest(const StopOnRequest&)            = delete;
    StopOnRequest& operator=(const StopOnRequest&) = delete;

    ~StopOnRequest() {
        disarm();
        thread_.join();
    }

private:
    void disarm() {
        auto& requests = stop_requests();
        std::scoped_lock lock(requests.mutex);
        requests.armed     = false;
        requests.requested = false;
        done_              = true;
        requests.changed.notify_all();
    }

    void stop_on_request() {
        auto& requests = stop_requests();
        std::unique_lock lock(requests.mutex);
        requests.changed.wait(lock, [&]() { return requests.requested || done_; });
        // The server ignores a stop until its accept loop runs: the stop waits for the loop. The server is stopped
        // once only, since a second stop, while the requests in progress complete, is an error.
        while (!done_) {
            if (server_.is_running()) {
                server_.stop();
                return;
            }
            requests.changed.wait_for(lock, std::chrono::milliseconds(10));
        }
    }

    httplib::Server& server_;
    bool done_ = false; // guarded by the mutex of the stop requests
    std::thread thread_;
};

} // namespace

void HttpServer::handle_stop_signals() {
    stop_requests();

    sigset_t signals;
    sigemptyset(&signals);
    bool any = false;
    for (const int signal : {SIGTERM, SIGINT}) {
        struct sigaction current{};
        // A signal ignored when the service starts (as for a background job of a shell) stays ignored
        if (::sigaction(signal, nullptr, &current) == 0 && current.sa_handler == SIG_IGN) {
            continue;
        }
        sigaddset(&signals, signal);
        any = true;
    }
    if (!any) {
        return;
    }
    if (const int error = ::pthread_sigmask(SIG_BLOCK, &signals, nullptr); error != 0) {
        throw std::runtime_error(std::string("Failed to block the stop signals: ") + std::strerror(error));
    }
    std::thread(wait_for_stop_signals, signals).detach();
}

void HttpServer::request_stop() {
    request_stop_if_armed();
}

void start_server(httplib::Server& http_server, const HttpServer::BoundCallback& on_bound) {
    if (opts.verbose) {
        printf("ecFlow server location is %s:%d\n", opts.ecflow_host.c_str(), opts.ecflow_port);
    }

    setup(http_server);

    const std::string proto = (opts.no_ssl ? "http" : "https");

    try {
        // An unusable server declines to bind, without ever attempting to acquire the port. This is checked
        // separately, since otherwise the failure is indistinguishable from a port already in use -- and, in
        // the SSL case, the cause (a certificate that cannot be loaded) is unrelated to the port.
        if (http_server.is_valid() == false) {
            std::string reason = "Server is not in a usable state, and is unable to accept connections";
            if (opts.no_ssl == false) {
                reason += " (unable to load the certificate and private key found in " + opts.cert_directory + ")";
            }
            throw std::runtime_error(reason);
        }

        // The port is acquired separately from the accept loop, so that a failure to bind is detected before
        // the server announces itself as listening, and is reported to the caller instead of being ignored.
        http_server.set_socket_options(set_listening_socket_options);
        if (http_server.bind_to_port("0.0.0.0", opts.port) == false) {
            throw std::runtime_error("Failed to bind to port " + ecf::convert_to<std::string>(opts.port));
        }

        // Stopped on request (the shutdown route, SIGTERM or SIGINT) for as long as the report exists
        StopOnRequest stop_on_request(http_server);

        // Reported for as long as the server listens: the report is removed when this scope ends
        std::optional<ecf::ListenReport> report;
        if (!opts.listen_report_file.empty()) {
            report.emplace(opts.listen_report_file, opts.port);
        }

        if (opts.verbose) {
            printf("%s server listening on port %d\n", proto.c_str(), opts.port);
        }

        // Notify the caller only once the port is known to be acquired, so that a failure to bind is never
        // mistaken for a running server. An empty/null callback is simply ignored.
        if (on_bound) {
            on_bound();
        }

        if (http_server.listen_after_bind() == false) {
            throw std::runtime_error("Failed to accept connections on port " + ecf::convert_to<std::string>(opts.port));
        }
    }
    catch (const std::exception& e) {
        if (opts.verbose) {
            printf("Server execution stopped: %s\n", e.what());
        }

        // Gracefully teardown, before forwarding the exception.
        teardown();
        throw;
    }

    teardown();
}

void HttpServer::run(const BoundCallback& on_bound) const {
#ifdef ECF_OPENSSL
    if (opts.no_ssl == false) {
        if (fs::exists(opts.cert_directory + "/server.crt") == false ||
            fs::exists(opts.cert_directory + "/server.key") == false) {
            throw std::runtime_error("Directory " + opts.cert_directory +
                                     " does not contain server.crt and/or server.key");
        }

        const std::string cert = opts.cert_directory + "/server.crt";
        const std::string key  = opts.cert_directory + "/server.key";

        httplib::SSLServer http_server(cert.c_str(), key.c_str());
        apply_listeners(http_server);
        start_server(http_server, on_bound);
    }
    else
#endif
    {
        httplib::Server http_server;

        apply_listeners(http_server);
        start_server(http_server, on_bound);
    }
}

} // namespace ecf::http
