// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <poll.h>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include "InheritedSignals.hpp"
#include "PermissionsServer.hpp"
#include "RestService.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/BoundPorts.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using ecf::test::Credentials;
using ecf::test::PermissionsServer;
using ecf::test::RestService;

namespace {

// The REST services of these tests, one range per backend variant of the test, disjoint from every other test range
#if defined(ECF_TEST_HTTP_BACKEND)
constexpr int service_port_min = 13500;
constexpr int service_port_max = 13999;
#else
constexpr int service_port_min = 13000;
constexpr int service_port_max = 13499;
#endif

const std::string refusal = "The REST API does not support Permissions";

// The protocol between the service and the server, one per variant of the test
#if defined(ECF_TEST_HTTP_BACKEND)
constexpr bool http_backend = true;
#else
constexpr bool http_backend = false;
#endif

///
/// @brief Starts a server open to the login user, as the service requires, using the protocol of the variant.
///
/// @param[in] permissions The server Permissions attribute, as its JSON form; none when empty
/// @param[in] port A port held by the test, used instead of reserving one; none when empty
/// @return The server.
///
std::unique_ptr<PermissionsServer> start_server(const std::string& permissions, const std::string& port = {}) {
    return std::make_unique<PermissionsServer>(Credentials{"admin", "admin-secret"},
                                               std::vector<Credentials>{},
                                               permissions,
                                               std::chrono::seconds(30),
                                               port.empty() ? std::nullopt : std::optional<std::string>(port),
                                               std::nullopt,
                                               true,
                                               http_backend ? R"("http": true)" : "");
}

///
/// @brief Returns a server attribute that lists the login user, the account of the service.
///
/// @return The attribute, as its JSON form.
///
std::string listing_login_user() {
    return R"([{"user": "admin", "permissions": "rwxlops"}, {"user": ")" + ecf::get_login_name() +
           R"(", "permissions": "rwxlops"}])";
}

///
/// @brief Returns whether a response is the refusal of a service whose server uses Permissions.
///
/// @param[in] response The response
/// @return True for a response with status 403 whose message states that the REST API does not support Permissions.
///
bool is_refusal(const httplib::Result& response) {
    return response && response->status == 403 && response->body.find(refusal) != std::string::npos;
}

///
/// @brief Checks that a response is the refusal of a service whose server uses Permissions.
///
/// @param[in] response The response
/// @param[in] what The request, named in the messages of failed checks
///
void check_refused(const httplib::Result& response, const std::string& what) {
    BOOST_REQUIRE_MESSAGE(response, what << ": no response");
    BOOST_CHECK_MESSAGE(is_refusal(response), what << ": status " << response->status << ", " << response->body);
}

///
/// @brief Checks that every kind of request is refused: reads served from the copy of the tree, requests forwarded
///        to the server, and requests the service answers itself.
///
/// @param[in] service The service
///
void check_every_request_refused(const RestService& service) {
    for (const auto* path : {"/v1/suites",
                             "/v1/suites/s/tree",
                             "/v1/suites/s/definition",
                             "/v1/suites/s/status",
                             "/v1/suites/s/attributes",
                             "/v1/suites/s/t/script",
                             "/v1/server/ping",
                             "/v1/server/status",
                             "/v1/server/attributes",
                             "/v1/statistics",
                             "/v1/shutdown",
                             "/v1/unknown"}) {
        check_refused(service.get(path), std::string("GET ") + path);
    }
    check_refused(service.send("POST", "/v1/suites", R"({"definition": "suite x\nendsuite\n"})"), "POST /v1/suites");
    check_refused(service.send("PUT", "/v1/suites/s/status", R"({"action": "suspend"})"), "PUT /v1/suites/s/status");
    check_refused(service.send("PUT", "/v1/server/status", R"({"action": "reload_whitelist_file"})"),
                  "PUT /v1/server/status");
    check_refused(service.send("DELETE", "/v1/suites/s/definition", ""), "DELETE /v1/suites/s/definition");
    BOOST_CHECK(service.is_running());
}

///
/// @brief Checks that the service serves the tree of a server without Permissions, with suite s.
///
/// @param[in] service The service
///
void check_served(const RestService& service) {
    for (const auto* path : {"/v1/suites", "/v1/suites/s/tree", "/v1/server/ping", "/v1/statistics"}) {
        auto response = service.get(path);
        BOOST_REQUIRE_MESSAGE(response, path);
        BOOST_CHECK_MESSAGE(response->status == 200, path << ": status " << response->status);
        BOOST_CHECK_MESSAGE(response->body.find(refusal) == std::string::npos, path << ": " << response->body);
    }
    auto suites = service.get("/v1/suites");
    BOOST_REQUIRE(suites);
    BOOST_CHECK_MESSAGE(suites->body.find("\"s\"") != std::string::npos, suites->body);
}

///
/// @brief Waits, within a bounded time, until the service refuses, or serves, its suites.
///
/// @param[in] service The service
/// @param[in] refused True to wait for the refusal, false to wait for the suites to be served
/// @return True when the expected answer came within 60 s.
///
bool eventually(const RestService& service, bool refused) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (std::chrono::steady_clock::now() < deadline) {
        auto response = service.get("/v1/suites");
        if (refused ? is_refusal(response)
                    : (response && response->status == 200 && response->body.find("\"s\"") != std::string::npos)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    return false;
}

///
/// @brief Checks, for some refresh periods of the service, that it keeps refusing, or serving, its suites.
///
/// @param[in] service The service
/// @param[in] refused True when every answer must be the refusal, false when every answer must serve the suites
/// @return True when every answer for 8 s was the expected one; the service refreshes every second, and waits 5 s
///         after a failure to reach the server.
///
bool stays(const RestService& service, bool refused) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(8);
    while (std::chrono::steady_clock::now() < end) {
        auto response = service.get("/v1/suites");
        if (refused != is_refusal(response)) {
            BOOST_TEST_MESSAGE("unexpected answer: " << (response ? response->body : std::string("none")));
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    return true;
}

///
/// @brief Loads suite s, with task t.
///
/// @param[in] server The server
///
void load(const PermissionsServer& server) {
    auto defs = Defs::create();
    defs->add_suite("s")->add_task("t");
    auto client = server.administrator();
    BOOST_REQUIRE_MESSAGE(client->load(defs) == 0, client->errorMsg());
}

///
/// @brief Returns whether a socket without reuse options is refused the given port, on every address, as in use.
///
/// Such a bind is refused while a connection on the port is in TIME_WAIT, on Linux and macOS. A test that holds the
/// port, and runs no service on it, finds by it whether a connection on the port is in TIME_WAIT.
///
/// @param[in] port The port, held by the test
/// @return True when the bind fails with EADDRINUSE, false when it succeeds; any other failure fails the test.
///
bool refused_as_in_use(const std::string& port) {
    const int sock = ::socket(AF_INET, SOCK_STREAM, 0);
    BOOST_REQUIRE_MESSAGE(sock >= 0, "socket(2) failed: " << std::strerror(errno));
    sockaddr_in address{};
    address.sin_family      = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port        = htons(static_cast<std::uint16_t>(std::stoi(port)));
    const int bound         = ::bind(sock, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    const int error         = errno;
    ::close(sock);
    BOOST_REQUIRE_MESSAGE(bound == 0 || error == EADDRINUSE, "bind(2) failed: " << std::strerror(error));
    return bound != 0;
}

///
/// @brief Runs a REST service on a port that the test holds, for the tests of its bind.
///
/// The service is launched as RestService launches it, and is killed on destruction.
///
class Launched {
public:
    ///
    /// @brief Launches the service.
    ///
    /// @param[in] server The server the service connects to; it must outlive the service
    /// @param[in] port The port of the service, held by the test
    /// @param[in] directory The working directory of the service, which receives its output
    /// @param[in] extra Further arguments of the service
    /// @param[in] port_option When false, the command line does not give the port: the caller selects it otherwise
    ///
    Launched(const PermissionsServer& server,
             std::string port,
             const fs::path& directory,
             const std::vector<std::string>& extra = {},
             bool port_option                      = true)
        : port_{std::move(port)},
          output_{directory / "service.out"} {
        const auto tokens = directory / "tokens.json";
        std::ofstream(tokens) << "[]\n";

        ecf::test::scaffold::WithoutTestEnvironmentVariable user("ECF_USER");
        ecf::test::scaffold::WithoutTestEnvironmentVariable protocol("ECF_HOST_PROTOCOL");
        ecf::test::scaffold::WithTestEnvironmentVariable host("ECF_HOST", "localhost");
        ecf::test::scaffold::WithTestEnvironmentVariable server_port("ECF_PORT", server.port());

        std::vector<std::string> args{"--no_ssl",
                                      "--ecflow_host",
                                      "localhost",
                                      "--ecflow_port",
                                      server.port(),
                                      "--polling_interval",
                                      "1",
                                      "--tokens_file",
                                      tokens.string()};
        if (port_option) {
            args.insert(args.end(), {"--port", port_});
        }
        if (http_backend) {
            args.emplace_back("--http");
        }
        args.insert(args.end(), extra.begin(), extra.end());
        const auto executable = fs::path(ecf::File::find_ecf_server_path()).parent_path() / "ecflow_http";
        process_              = std::make_unique<ecf::test::scaffold::Process>(executable, args, directory, output_);
        try {
            exit_ = std::async(std::launch::async, [this]() { return process_->wait(); }).share();
        }
        catch (...) {
            process_->terminate();
            throw;
        }
    }

    Launched(const Launched&)            = delete;
    Launched& operator=(const Launched&) = delete;

    ~Launched() {
        process_->terminate();
        exit_.wait();
    }

    ///
    /// @brief Returns the process id of the service.
    ///
    /// @return The process id, reserved until the service is reaped.
    ///
    [[nodiscard]] int pid() const { return process_->pid(); }

    ///
    /// @brief Waits, within the given time, for the service to exit.
    ///
    /// @param[in] timeout The longest wait
    /// @return The exit status of the service, or none when it still runs.
    ///
    [[nodiscard]] std::optional<int> exit_within(std::chrono::seconds timeout) {
        if (exit_.wait_for(timeout) != std::future_status::ready) {
            return std::nullopt;
        }
        return exit_.get();
    }

    ///
    /// @brief Waits, within 30 s, for the service to answer on its port while it runs.
    ///
    /// @return True when the service answered, false when it exited or did not answer in time.
    ///
    [[nodiscard]] bool answers() {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (std::chrono::steady_clock::now() < deadline) {
            if (exit_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                BOOST_TEST_MESSAGE("the service exited: " << output());
                return false;
            }
            // The timeouts of a request are bounded by the time left, and an answer is accepted only before the
            // deadline
            const auto left =
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            auto response = get(port_, "/v1/server/ping", left);
            if (std::chrono::steady_clock::now() >= deadline) {
                break;
            }
            if (response && response->status == 200) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        return false;
    }

    ///
    /// @brief Returns the output of the service so far.
    ///
    /// @return The standard output and error of the service, as written to its output file.
    ///
    [[nodiscard]] std::string output() const {
        std::ifstream in(output_);
        return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    ///
    /// @brief Sends a GET request to a service.
    ///
    /// @param[in] port The port of the service
    /// @param[in] path The path of the request, e.g. `/v1/server/ping`
    /// @param[in] limit The longest time for each of the connection and the read, at most 5 s and 10 s respectively
    /// @return The response, or an empty result when the service does not answer.
    ///
    [[nodiscard]] static httplib::Result get(const std::string& port,
                                             const std::string& path,
                                             std::chrono::milliseconds limit = std::chrono::milliseconds(10000)) {
        limit = std::max(limit, std::chrono::milliseconds(1));
        httplib::Client client("localhost", std::stoi(port));
        client.set_connection_timeout(std::min(limit, std::chrono::milliseconds(5000)));
        client.set_read_timeout(std::min(limit, std::chrono::milliseconds(10000)));
        return client.Get(path);
    }

private:
    std::string port_;
    fs::path output_;
    std::unique_ptr<ecf::test::scaffold::Process> process_;
    std::shared_future<int> exit_;
};

///
/// @brief Answers every GET request on a port, as a process other than the service would.
///
/// The listener binds the port with SO_REUSEADDR, on the address used by the service, so that the service cannot bind
/// it as well.
///
class ForeignListener {
public:
    ///
    /// @brief Binds the port, and answers requests on a thread of its own until destroyed.
    ///
    /// @param[in] port The port to bind
    /// @throws std::runtime_error when the port cannot be bound.
    ///
    explicit ForeignListener(int port)
        : port_{port} {
        server_.set_socket_options([](socket_t sock) {
            int yes = 1;
            ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        });
        server_.Get(".*", [](const httplib::Request&, httplib::Response& response) {
            response.set_content(body, "text/plain");
        });
        if (!server_.bind_to_port("0.0.0.0", port_)) {
            throw std::runtime_error("ForeignListener: cannot bind port " + std::to_string(port_));
        }
        thread_ = std::thread([this] {
            server_.listen_after_bind();
            done_ = true;
        });
        // Until the listener runs, stop() has no effect, and the destructor would wait for ever
        while (!server_.is_running() && !done_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    ForeignListener(const ForeignListener&)            = delete;
    ForeignListener& operator=(const ForeignListener&) = delete;

    ~ForeignListener() {
        server_.stop();
        thread_.join();
    }

    ///
    /// @brief Returns whether the listener still answers on its port.
    ///
    /// @return True when a request on the port receives the answer of the listener.
    ///
    [[nodiscard]] bool answers() const {
        httplib::Client client("localhost", port_);
        client.set_connection_timeout(std::chrono::seconds(5));
        const auto result = client.Get("/v1/server/ping");
        return result && result->body == body;
    }

private:
    static constexpr const char* body = "foreign listener";

    int port_;
    httplib::Server server_;
    std::atomic<bool> done_{false};
    std::thread thread_;
};

///
/// @brief Holds a lock file open, to tell whether that file was removed, even when another file takes its name.
///
/// Another test, or another job of the same user, can reserve a released port at once, and create a new lock file with
/// the same name; the open descriptor still refers to the original file.
///
class LockWitness {
public:
    ///
    /// @brief Opens the lock file, and records its identity.
    ///
    /// @param[in] path The lock file, which must exist
    /// @throws std::system_error when the file cannot be opened or queried.
    ///
    explicit LockWitness(fs::path path)
        : path_{std::move(path)},
          fd_{::open(path_.c_str(), O_RDONLY | O_CLOEXEC)} {
        if (fd_ == -1) {
            const int error = errno;
            throw std::system_error(error, std::generic_category(), "LockWitness: cannot open " + path_.string());
        }
        struct stat status{};
        if (::fstat(fd_, &status) != 0) {
            const int error = errno;
            ::close(fd_);
            throw std::system_error(error, std::generic_category(), "LockWitness: cannot query " + path_.string());
        }
        device_ = status.st_dev;
        inode_  = status.st_ino;
    }

    LockWitness(const LockWitness&)            = delete;
    LockWitness& operator=(const LockWitness&) = delete;

    ~LockWitness() { ::close(fd_); }

    ///
    /// @brief Returns whether the original lock file was removed.
    ///
    /// The open descriptor keeps the original file, and its identity, from being reused, so that a new lock file with
    /// the same name is told apart from it. The link count is not used: on NFS, an open file that is removed keeps a
    /// hidden name until it is closed.
    ///
    /// @return True when the name of the lock file no longer refers to the original file.
    /// @throws std::system_error when the name cannot be queried.
    ///
    [[nodiscard]] bool removed() const {
        struct stat status{};
        if (::lstat(path_.c_str(), &status) != 0) {
            const int error = errno;
            if (error == ENOENT) {
                return true;
            }
            throw std::system_error(error, std::generic_category(), "LockWitness: cannot query " + path_.string());
        }
        return status.st_dev != device_ || status.st_ino != inode_;
    }

private:
    fs::path path_;
    int fd_;
    dev_t device_{};
    ino_t inode_{};
};

///
/// @brief Reserves a port in the range of the service, for a test that chooses the port of the service.
///
/// @return The reserved port.
/// @throws std::runtime_error when no port of the range can be reserved.
///
std::unique_ptr<ecf::test::scaffold::Port> reserve_port() {
    return RestService::reserve(service_port_min, service_port_max);
}

///
/// @brief Checks that a start failure was reported promptly: the failing service exits at once.
///
/// @param[in] start The time at which the start of the service began
///
void check_reported_promptly(std::chrono::steady_clock::time_point start) {
    const auto elapsed = std::chrono::steady_clock::now() - start;
    BOOST_CHECK_MESSAGE(elapsed < std::chrono::seconds(20),
                        "the start failure took " << std::chrono::duration_cast<std::chrono::seconds>(elapsed).count()
                                                  << " s, more than 20 s, although the failing service exits at once");
}

///
/// @brief Returns a check that a start failure reports the exit of the service, on the given port, before it reports
/// that it listens.
///
/// @param[in] port The port of the service
/// @param[in] output A text that the reported output of the service contains; empty for any text
/// @return The check, for BOOST_CHECK_EXCEPTION.
///
std::function<bool(const std::runtime_error&)> exited_before_reporting(const std::string& port,
                                                                       const std::string& output = {}) {
    return [port, output](const std::runtime_error& e) {
        BOOST_TEST_MESSAGE("start failure: " << e.what());
        const std::string message = e.what();
        return message.find("RestService: the service (process ") == 0 &&
               message.find(", port " + port + ") exited before reporting that it listens, output:\n") !=
                   std::string::npos &&
               message.find(output) != std::string::npos;
    };
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Http)

BOOST_AUTO_TEST_SUITE(T_RestService)

///
/// @brief Verifies that the REST service runs against a server of the harness open to the login user.
///
BOOST_AUTO_TEST_CASE(test_rest_service_against_configured_server) {
    ECF_NAME_THIS_TEST();

    PermissionsServer server(
        Credentials{"admin", "admin-secret"}, {}, "", std::chrono::seconds(30), std::nullopt, std::nullopt, true);

    std::optional<LockWitness> lock;
    {
        RestService service(server, service_port_min, service_port_max);
        lock.emplace(ecf::test::scaffold::LockFile::port_lock_path(service.port()));

        auto response = service.get("/v1/suites");
        BOOST_REQUIRE(response);
        BOOST_CHECK_EQUAL(response->status, 200);
    }
    // The reservation of the port is released
    BOOST_CHECK(lock->removed());
}

///
/// @brief Verifies that a service started with --listen_report_file reports its process id and port once bound.
///
BOOST_AUTO_TEST_CASE(test_rest_service_reports_that_it_listens) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    RestService service(*server, service_port_min, service_port_max, http_backend);

    std::ifstream file(service.listen_report_file());
    BOOST_REQUIRE(file);
    const std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    BOOST_CHECK_EQUAL(content, std::to_string(service.pid()) + " " + service.port() + "\n");
}

///
/// @brief Verifies that a service removes its listen report when it is shut down.
///
BOOST_AUTO_TEST_CASE(test_rest_service_removes_its_listen_report_on_shutdown) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    RestService service(*server, service_port_min, service_port_max, http_backend);
    BOOST_REQUIRE(fs::exists(service.listen_report_file()));

    BOOST_REQUIRE(service.get("/v1/shutdown"));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (fs::exists(service.listen_report_file()) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    BOOST_CHECK(!fs::exists(service.listen_report_file()));
}

///
/// @brief Verifies that the help of the service lists --listen_report_file.
///
BOOST_AUTO_TEST_CASE(test_rest_service_help_lists_the_listen_report_option) {
    ECF_NAME_THIS_TEST();

    ecf::test::scaffold::Process help(RestService::executable(), {"--help"});
    BOOST_REQUIRE_EQUAL(help.wait(), 0);
    BOOST_CHECK(help.read_stdout().find("--listen_report_file") != std::string::npos);
}

///
/// @brief Returns the exit status of the given process, when it exits within 10 s; otherwise, terminates it.
///
/// @param[in,out] process The process
/// @return The exit status, or none when the process did not exit in time.
///
std::optional<int> exit_status_within_10s(ecf::test::scaffold::Process& process) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!process.has_exited() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (!process.has_exited()) {
        process.terminate();
        return std::nullopt;
    }
    return process.wait();
}

///
/// @brief Verifies that the service refuses an empty --listen_report_file, at once.
///
BOOST_AUTO_TEST_CASE(test_rest_service_refuses_an_empty_listen_report_file) {
    ECF_NAME_THIS_TEST();

    ecf::test::scaffold::Process service(RestService::executable(), {"--port", "8080", "--listen_report_file", ""});
    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 1);
    BOOST_CHECK(service.read_stderr().find("--listen_report_file requires a file name") != std::string::npos);
}

///
/// @brief Verifies that the service exits with a diagnostic on the standard error when its port is refused.
///
/// The service is refused also with --listen_report_file, and writes no report.
///
BOOST_AUTO_TEST_CASE(test_rest_service_refuses_the_port) {
    ECF_NAME_THIS_TEST();

    for (const std::string value : {"0", "http", ""}) {
        for (const bool from_environment : {false, true}) {
            for (const bool report : {false, true}) {
                const std::string origin = from_environment ? "Environment variable ECF_RESTAPI_PORT" : "--port";
                BOOST_TEST_CONTEXT(origin << " '" << value << "'" << (report ? " with a listen report" : "")) {
                    // In a directory of the test, so that a service that accepts the port leaves no report elsewhere
                    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
                    const auto file = directory.path() / "listen";
                    ecf::test::scaffold::WithTestEnvironmentVariable variable("ECF_RESTAPI_PORT",
                                                                              from_environment ? value : "8080");
                    std::vector<std::string> arguments;
                    if (!from_environment) {
                        arguments = {"--port", value};
                    }
                    if (report) {
                        arguments.insert(arguments.end(), {"--listen_report_file", file.string()});
                    }
                    ecf::test::scaffold::Process service(RestService::executable(), arguments);
                    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 1);
                    BOOST_CHECK_EQUAL(service.read_stderr(),
                                      origin + ": invalid value '" + value +
                                          "': expected 80, 443 or a value in [1024, 49151]\n");
                    BOOST_CHECK(!fs::exists(file));
                }
            }
        }
    }
}

///
/// @brief Verifies that the help and the version are printed whatever number --port has, and whatever the variable
/// holds.
///
BOOST_AUTO_TEST_CASE(test_rest_service_information_ignores_the_port) {
    ECF_NAME_THIS_TEST();

    const auto version = "version(" + ecf::Version::full() + ")";
    for (const std::string option : {"--help", "--version"}) {
        for (const bool from_environment : {false, true}) {
            std::vector<std::string> ports{"0", "65536", "99999999999999999999"};
            if (from_environment) {
                ports.insert(ports.end(), {"http", ""}); // Refused as the text of --port, as verified below
            }
            for (const auto& port : ports) {
                BOOST_TEST_CONTEXT(option << " with " << (from_environment ? "ECF_RESTAPI_PORT=" : "--port=") << port) {
                    ecf::test::scaffold::WithTestEnvironmentVariable variable("ECF_RESTAPI_PORT",
                                                                              from_environment ? port : "8080");
                    std::vector<std::string> arguments{option};
                    if (!from_environment) {
                        arguments.push_back("--port=" + port);
                    }
                    ecf::test::scaffold::Process service(RestService::executable(), arguments);
                    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 0);
                    const auto output = service.read_stdout();
                    BOOST_CHECK_MESSAGE(
                        output.find(option == "--help" ? "Allowed options" : version) != std::string::npos, output);
                }
            }
        }
    }
}

///
/// @brief Verifies that the help and the version are refused with a --port that is not a number.
///
BOOST_AUTO_TEST_CASE(test_rest_service_information_refuses_a_port_that_is_no_number) {
    ECF_NAME_THIS_TEST();

    for (const std::string option : {"--help", "--version"}) {
        for (const std::string port : {"http", ""}) {
            BOOST_TEST_CONTEXT(option << " with --port '" << port << "'") {
                ecf::test::scaffold::Process service(RestService::executable(), {option, "--port", port});
                BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 1);
                BOOST_CHECK_EQUAL(service.read_stderr(),
                                  "the argument ('" + port + "') for option '--port' is invalid\n");
            }
        }
    }
}

///
/// @brief Verifies that the port is checked before the name of the listen report.
///
BOOST_AUTO_TEST_CASE(test_rest_service_checks_the_port_first) {
    ECF_NAME_THIS_TEST();

    ecf::test::scaffold::Process service(RestService::executable(), {"--port", "0", "--listen_report_file", ""});
    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 1);
    BOOST_CHECK_EQUAL(service.read_stderr(),
                      "--port: invalid value '0': expected 80, 443 or a value in [1024, 49151]\n");
}

///
/// @brief Verifies that the service listens on the port that each origin selects, and on no other port.
///
BOOST_AUTO_TEST_CASE(test_rest_service_listens_on_the_port_of_each_origin) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");
    for (const bool option : {false, true}) {
        BOOST_TEST_CONTEXT("Port selected by " << (option ? "--port" : "ECF_RESTAPI_PORT")) {
            const auto environment_port = reserve_port();
            const auto option_port      = reserve_port();
            const auto selected         = std::to_string((option ? option_port : environment_port)->value());

            ecf::test::scaffold::WithTestEnvironmentVariable variable("ECF_RESTAPI_PORT",
                                                                      std::to_string(environment_port->value()));
            auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
            const auto file = directory.path() / "listen";
            Launched service(*server, selected, directory.path(), {"--listen_report_file", file.string()}, option);

            BOOST_REQUIRE_MESSAGE(service.answers(), "the service does not answer on port " << selected);
            BOOST_CHECK(ecf::ListenReport::reports(file, service.pid(), std::stoi(selected)));
            BOOST_CHECK(ecf::test::scaffold::listening_tcp_ports(service.pid()) == std::set<int>{std::stoi(selected)});
        }
    }
}

///
/// @brief Verifies that a service killed from outside the helper is reported as not running.
///
BOOST_AUTO_TEST_CASE(test_rest_service_reports_killed_service) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");
    RestService service(*server, service_port_min, service_port_max, http_backend);
    BOOST_REQUIRE(service.is_running());

    BOOST_REQUIRE_EQUAL(::kill(service.pid(), SIGKILL), 0);

    // The process is not reaped by the helper until it is stopped
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (service.is_running() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    BOOST_CHECK(!service.is_running());
    // A service that is killed cannot remove its listen report
    BOOST_CHECK(fs::exists(service.listen_report_file()));
}

///
/// @brief Verifies that a service that cannot refresh its copy of the tree is reported, killed, and its port released.
///
BOOST_AUTO_TEST_CASE(test_rest_service_start_failure_cleans_up) {
    ECF_NAME_THIS_TEST();

    // A server that requires a password from the login user: the service cannot authenticate, and stops
    PermissionsServer server(Credentials{"admin", "admin-secret"},
                             {},
                             "",
                             std::chrono::seconds(30),
                             std::nullopt,
                             std::nullopt,
                             false,
                             http_backend ? R"("http": true)" : "");

    // The port is reserved in the shared lock directory, like that of any launched process
    auto port         = reserve_port();
    const auto number = port->value();
    const LockWitness lock(port->lock_location());

    const auto start = std::chrono::steady_clock::now();
    BOOST_CHECK_EXCEPTION(RestService(server, std::move(port), http_backend),
                          std::runtime_error,
                          exited_before_reporting(std::to_string(number), "Authentication (user) failed"));
    check_reported_promptly(start);
    BOOST_CHECK_MESSAGE(lock.removed(), "the port of the service is still locked: " << number);
}

///
/// @brief Verifies that a service that cannot authenticate is reported as exited, while another process answers on
/// its port.
///
BOOST_AUTO_TEST_CASE(test_rest_service_start_failure_with_foreign_listener) {
    ECF_NAME_THIS_TEST();

    // A server that requires a password from the login user: the service cannot authenticate, and never binds
    PermissionsServer server(Credentials{"admin", "admin-secret"},
                             {},
                             "",
                             std::chrono::seconds(30),
                             std::nullopt,
                             std::nullopt,
                             false,
                             http_backend ? R"("http": true)" : "");

    auto port         = reserve_port();
    const auto number = std::to_string(port->value());
    ForeignListener foreign(static_cast<int>(port->value()));

    const auto start = std::chrono::steady_clock::now();
    BOOST_CHECK_EXCEPTION(RestService(server, std::move(port), http_backend),
                          std::runtime_error,
                          exited_before_reporting(number, "Authentication (user) failed"));
    check_reported_promptly(start);
    BOOST_CHECK(foreign.answers());
}

///
/// @brief Verifies that a service that cannot bind its port, held by another process, is reported as exited.
///
BOOST_AUTO_TEST_CASE(test_rest_service_bind_failure_with_foreign_listener) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    auto port         = reserve_port();
    const auto number = std::to_string(port->value());
    ForeignListener foreign(static_cast<int>(port->value()));

    const auto start = std::chrono::steady_clock::now();
    BOOST_CHECK_EXCEPTION(RestService(*server, std::move(port), http_backend),
                          std::runtime_error,
                          exited_before_reporting(number, "Failed to bind to port " + number));
    check_reported_promptly(start);
    BOOST_CHECK(foreign.answers());
}

///
/// @brief Verifies that a service starts from a port whose connections another listener has just closed.
///
/// The listener closes its connections first, which leaves its port in TIME_WAIT. The probe of the reservation and the
/// service both bind with SO_REUSEADDR, so that they agree on whether such a port can be bound.
///
BOOST_AUTO_TEST_CASE(test_rest_service_starts_after_a_foreign_listener_closed_its_connections) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    auto port         = reserve_port();
    const auto number = static_cast<int>(port->value());
    {
        // A connection kept open, and idle, while the listener stops: the listener closes it first, which leaves a
        // connection on the port in TIME_WAIT
        httplib::Client idle("localhost", number);
        idle.set_keep_alive(true);
        idle.set_connection_timeout(std::chrono::seconds(5));
        idle.set_read_timeout(std::chrono::seconds(10));
        {
            ForeignListener foreign(number);
            auto response = idle.Get("/");
            BOOST_REQUIRE(response);
        }
        idle.stop();
    }
    BOOST_REQUIRE_MESSAGE(refused_as_in_use(std::to_string(number)),
                          "no connection on port " << number << " in TIME_WAIT: the test cannot verify the start");
    // Released for the service to reserve it again: a concurrent test that takes the port in between makes this test
    // fail ("no free port"), never pass on another port
    port.reset();

    // The range holds that port only: a reservation that refused it would fail
    RestService service(*server, number, number, http_backend);
    BOOST_CHECK_EQUAL(service.port(), std::to_string(number));
}

///
/// @brief Verifies that the helper passes a report given by a relative path to the service as an absolute path, and
/// that the service replaces an earlier file there.
///
BOOST_AUTO_TEST_CASE(test_rest_service_reports_that_it_listens_in_a_given_file) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "listen";
    std::ofstream(file) << "left by an earlier run\n";
    const auto given = fs::relative(file);
    BOOST_REQUIRE(given.is_relative());

    RestService service(*server, reserve_port(), http_backend, given);
    BOOST_CHECK(service.listen_report_file().is_absolute());
    BOOST_CHECK(ecf::ListenReport::reports(file, service.pid(), std::stoi(service.port())));
}

///
/// @brief Verifies that a service that cannot write its listen report is reported as exited, with the cause.
///
BOOST_AUTO_TEST_CASE(test_rest_service_listen_report_write_failure) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    // The report is to be written in a directory that does not exist
    auto directory    = ecf::test::scaffold::MakeDirectory{}.create();
    auto port         = reserve_port();
    const auto number = std::to_string(port->value());
    const auto start  = std::chrono::steady_clock::now();
    BOOST_CHECK_EXCEPTION(RestService(*server, std::move(port), http_backend, directory.path() / "missing" / "listen"),
                          std::runtime_error,
                          exited_before_reporting(number, "Failed to write the listen report"));
    check_reported_promptly(start);
}

///
/// @brief Verifies that a report left at the given file by an earlier run is removed before the service starts.
///
BOOST_AUTO_TEST_CASE(test_rest_service_removes_an_earlier_report) {
    ECF_NAME_THIS_TEST();

    // A server that requires a password from the login user: the service stops before it binds, and reports nothing
    PermissionsServer server(Credentials{"admin", "admin-secret"},
                             {},
                             "",
                             std::chrono::seconds(30),
                             std::nullopt,
                             std::nullopt,
                             false,
                             http_backend ? R"("http": true)" : "");

    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "listen";
    std::ofstream(file) << "left by an earlier run\n";
    auto port         = reserve_port();
    const auto number = std::to_string(port->value());

    BOOST_CHECK_EXCEPTION(RestService(server, std::move(port), http_backend, file),
                          std::runtime_error,
                          exited_before_reporting(number, "Authentication (user) failed"));
    BOOST_CHECK(!fs::exists(file));
}

///
/// @brief Verifies that a service that cannot write its listen report exits with status 1, naming the cause.
///
BOOST_AUTO_TEST_CASE(test_rest_service_exit_status_when_its_listen_report_cannot_be_written) {
    ECF_NAME_THIS_TEST();

    auto server     = start_server("");
    const auto held = reserve_port();
    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "missing" / "listen";

    Launched service(*server, std::to_string(held->value()), directory.path(), {"--listen_report_file", file.string()});
    const auto status = service.exit_within(std::chrono::seconds(30));
    BOOST_REQUIRE_MESSAGE(status, "the service still runs, although it cannot write its listen report");
    BOOST_CHECK_EQUAL(status.value_or(-1), 1);
    BOOST_CHECK(service.output().find("Failed to write the listen report") != std::string::npos);
}

///
/// @brief Verifies that a service that cannot rename its listen report is reported as exited, and leaves no temporary
/// file behind.
///
BOOST_AUTO_TEST_CASE(test_rest_service_listen_report_rename_failure) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");

    // A directory takes the place of the report
    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "listen";
    fs::create_directory(file);
    auto port         = reserve_port();
    const auto number = std::to_string(port->value());

    const auto start = std::chrono::steady_clock::now();
    BOOST_CHECK_EXCEPTION(RestService(*server, std::move(port), http_backend, file),
                          std::runtime_error,
                          exited_before_reporting(number, "Failed to create the listen report"));
    check_reported_promptly(start);
    BOOST_CHECK(fs::is_directory(file));
    // The directory of the report holds nothing else
    BOOST_CHECK_EQUAL(std::distance(fs::directory_iterator(directory.path()), fs::directory_iterator()), 1);
}

///
/// @brief Verifies that a service without a reserved port, or with an empty listen report file, is refused, without
/// starting it.
///
BOOST_AUTO_TEST_CASE(test_rest_service_requires_a_port) {
    ECF_NAME_THIS_TEST();

    PermissionsServer server(
        Credentials{"admin", "admin-secret"}, {}, "", std::chrono::seconds(30), std::nullopt, std::nullopt, true);

    BOOST_CHECK_THROW(RestService(server, std::unique_ptr<ecf::test::scaffold::Port>{}), std::invalid_argument);
    // Nor with an empty listen report file
    BOOST_CHECK_THROW(RestService(server, reserve_port(), false, fs::path{}), std::invalid_argument);
}

///
/// @brief Verifies that a range without a free port is reported, without starting a service.
///
BOOST_AUTO_TEST_CASE(test_rest_service_range_exhausted) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    PermissionsServer server(
        Credentials{"admin", "admin-secret"}, {}, "", std::chrono::seconds(30), std::nullopt, std::nullopt, true);

    // The only port of the range is held
    auto held       = MakePort{}.with(AutomaticPortValue{static_cast<Port::port_t>(service_port_min)}).create_owned();
    const auto port = static_cast<int>(held->value());

    BOOST_CHECK_EXCEPTION(RestService(server, port, port), std::runtime_error, [](const std::runtime_error& e) {
        return std::string(e.what()).find("no free port") != std::string::npos;
    });
}

///
/// @brief Verifies that a service cannot bind the port of a running service, and exits reporting it.
///
BOOST_AUTO_TEST_CASE(test_second_service_cannot_bind_the_port_of_a_running_service) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");
    RestService first(*server, service_port_min, service_port_max, http_backend);

    auto directory = ecf::test::scaffold::MakeDirectory{}.create();
    Launched second(*server, first.port(), directory.path());

    const auto status = second.exit_within(std::chrono::seconds(30));
    BOOST_REQUIRE_MESSAGE(status, "the second service still runs on port " << first.port());
    BOOST_CHECK_NE(status.value_or(0), 0);
    const auto output = second.output();
    BOOST_CHECK_MESSAGE(output.find("Failed to bind to port " + first.port()) != std::string::npos, output);

    auto response = first.get("/v1/server/ping");
    BOOST_REQUIRE(response);
    BOOST_CHECK_EQUAL(response->status, 200);
}

///
/// @brief Verifies that a service that listens stops cleanly on the given signal: it exits with status 0, and removes
///        its listen report.
///
/// @param[in] signal The signal sent to the service
///
void check_clean_stop_on(int signal) {
    auto server     = start_server("");
    const auto held = reserve_port();
    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "listen";

    Launched service(*server, std::to_string(held->value()), directory.path(), {"--listen_report_file", file.string()});
    BOOST_REQUIRE_MESSAGE(service.answers(), "the service does not answer on port " << held->value());
    BOOST_REQUIRE(ecf::ListenReport::reports(file, service.pid(), static_cast<int>(held->value())));

    BOOST_REQUIRE_EQUAL(::kill(service.pid(), signal), 0);
    const auto status = service.exit_within(std::chrono::seconds(10));
    BOOST_REQUIRE_MESSAGE(status, "the service still runs after signal " << signal);
    BOOST_CHECK_EQUAL(status.value_or(-1), 0);
    BOOST_CHECK(!fs::exists(file));
}

///
/// @brief Verifies that a service that listens stops cleanly on SIGTERM.
///
BOOST_AUTO_TEST_CASE(test_rest_service_stops_cleanly_on_sigterm) {
    ECF_NAME_THIS_TEST();
    check_clean_stop_on(SIGTERM);
}

///
/// @brief Verifies that a service that listens stops cleanly on SIGINT.
///
/// Skipped when the test program started with SIGINT ignored, which the service would inherit, and keep.
///
BOOST_AUTO_TEST_CASE(test_rest_service_stops_cleanly_on_sigint,
                     *boost::unit_test::precondition(ecf::test::rest::sigint_reaches_children)) {
    ECF_NAME_THIS_TEST();
    check_clean_stop_on(SIGINT);
}

///
/// @brief Listens on a port of the loopback address, without ever answering, to observe a connection attempt.
///
class SilentListener {
public:
    ///
    /// @brief Listens on the given port.
    ///
    /// @param[in] port The port, held by the test
    /// @throws std::system_error when the port cannot be bound.
    ///
    explicit SilentListener(int port)
        : fd_{::socket(AF_INET, SOCK_STREAM, 0)} {
        if (fd_ < 0) {
            throw std::system_error(errno, std::generic_category(), "socket");
        }
        const int yes = 1;
        ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        sockaddr_in address{};
        address.sin_family      = AF_INET;
        address.sin_port        = htons(static_cast<std::uint16_t>(port));
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::bind(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 || ::listen(fd_, 4) != 0) {
            const int error = errno;
            ::close(fd_);
            throw std::system_error(error, std::generic_category(), "bind or listen on port " + std::to_string(port));
        }
    }

    SilentListener(const SilentListener&)            = delete;
    SilentListener& operator=(const SilentListener&) = delete;

    ~SilentListener() { ::close(fd_); }

    ///
    /// @brief Waits, within the given time, for a connection attempt.
    ///
    /// @param[in] timeout The longest wait
    /// @return True when a connection is pending, false otherwise.
    ///
    [[nodiscard]] bool connection_within(std::chrono::milliseconds timeout) const {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        for (;;) {
            const auto left =
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            pollfd pending{fd_, POLLIN, 0};
            const int ready = ::poll(&pending, 1, static_cast<int>(std::max(left.count(), decltype(left.count()){0})));
            if (ready < 0 && errno == EINTR && left.count() > 0) {
                continue;
            }
            return ready == 1 && pending.revents != 0;
        }
    }

private:
    int fd_;
};

///
/// @brief Verifies that a service that does not listen yet, waiting for its ecFlow server, ends at once on SIGTERM.
///
/// The signal is sent once the service attempts to connect to its server, after it sets up the handling of the stop
/// signals.
///
BOOST_AUTO_TEST_CASE(test_rest_service_ends_on_sigterm_before_it_listens) {
    ECF_NAME_THIS_TEST();

    // The server port has a listener that never answers: the service waits for its server, and so never listens
    const auto port   = reserve_port();
    const auto absent = reserve_port();
    const SilentListener silent(static_cast<int>(absent->value()));
    auto directory = ecf::test::scaffold::MakeDirectory{}.create();
    ecf::test::scaffold::Process service(RestService::executable(),
                                         {"--no_ssl",
                                          "--port",
                                          std::to_string(port->value()),
                                          "--ecflow_host",
                                          "127.0.0.1",
                                          "--ecflow_port",
                                          std::to_string(absent->value()),
                                          "--listen_report_file",
                                          (directory.path() / "listen").string()},
                                         directory.path());
    BOOST_REQUIRE_MESSAGE(silent.connection_within(std::chrono::seconds(30)),
                          "the service did not attempt to connect to its server");

    BOOST_REQUIRE_EQUAL(::kill(service.pid(), SIGTERM), 0);
    // The status of a child ended by a signal is the number of the signal
    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), SIGTERM);
    BOOST_CHECK(!fs::exists(directory.path() / "listen"));
}

///
/// @brief Ignores a signal for as long as the object exists, so that the children started meanwhile inherit it ignored.
///
class IgnoredSignal {
public:
    ///
    /// @brief Ignores the given signal.
    ///
    /// @param[in] signal The signal
    /// @throws std::system_error when the signal cannot be ignored.
    ///
    explicit IgnoredSignal(int signal)
        : signal_{signal} {
        struct sigaction ignore{};
        ignore.sa_handler = SIG_IGN;
        sigemptyset(&ignore.sa_mask);
        if (::sigaction(signal_, &ignore, &previous_) != 0) {
            throw std::system_error(errno, std::generic_category(), "sigaction");
        }
    }

    IgnoredSignal(const IgnoredSignal&)            = delete;
    IgnoredSignal& operator=(const IgnoredSignal&) = delete;

    ~IgnoredSignal() { ::sigaction(signal_, &previous_, nullptr); }

private:
    int signal_;
    struct sigaction previous_{};
};

///
/// @brief Verifies that a service started with SIGTERM and SIGINT ignored keeps them ignored, and still stops through
///        the shutdown route.
///
BOOST_AUTO_TEST_CASE(test_rest_service_keeps_the_stop_signals_ignored_at_start) {
    ECF_NAME_THIS_TEST();

    auto server     = start_server("");
    const auto held = reserve_port();
    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "listen";

    std::unique_ptr<Launched> service;
    {
        const IgnoredSignal term(SIGTERM);
        const IgnoredSignal interrupt(SIGINT);
        service = std::make_unique<Launched>(*server,
                                             std::to_string(held->value()),
                                             directory.path(),
                                             std::vector<std::string>{"--listen_report_file", file.string()});
    }
    BOOST_REQUIRE_MESSAGE(service->answers(), "the service does not answer on port " << held->value());
    BOOST_REQUIRE(ecf::ListenReport::reports(file, service->pid(), static_cast<int>(held->value())));

    BOOST_REQUIRE_EQUAL(::kill(service->pid(), SIGTERM), 0);
    BOOST_REQUIRE_EQUAL(::kill(service->pid(), SIGINT), 0);
    // A signal handled would stop the service at once: it still runs, and answers, after a bounded wait for its exit
    BOOST_CHECK(!service->exit_within(std::chrono::seconds(2)));
    BOOST_REQUIRE(service->answers());

    BOOST_REQUIRE(Launched::get(std::to_string(held->value()), "/v1/shutdown"));
    const auto status = service->exit_within(std::chrono::seconds(10));
    BOOST_REQUIRE_MESSAGE(status, "the service still runs after the shutdown request");
    BOOST_CHECK_EQUAL(status.value_or(-1), 0);
    BOOST_CHECK(!fs::exists(file));
}

///
/// @brief Verifies that a service starts on the port of a service just stopped, whose connections are in TIME_WAIT.
///
BOOST_AUTO_TEST_CASE(test_service_restarts_on_the_port_of_a_stopped_service) {
    ECF_NAME_THIS_TEST();

    auto server     = start_server("");
    const auto held = reserve_port();
    const auto port = std::to_string(held->value());

    auto first_directory = ecf::test::scaffold::MakeDirectory{}.create();
    {
        // A connection kept open, and idle, while the first service is killed: the service side closes it first, which
        // leaves a connection on the port in TIME_WAIT
        httplib::Client idle("localhost", std::stoi(port));
        idle.set_keep_alive(true);
        idle.set_connection_timeout(std::chrono::seconds(5));
        idle.set_read_timeout(std::chrono::seconds(10));
        {
            Launched first(*server, port, first_directory.path());
            BOOST_REQUIRE_MESSAGE(first.answers(), "the first service does not answer on port " << port);
            auto response = idle.Get("/v1/server/ping");
            BOOST_REQUIRE(response);
            BOOST_REQUIRE_EQUAL(response->status, 200);
        }
        idle.stop();
    }
    BOOST_REQUIRE_MESSAGE(refused_as_in_use(port),
                          "no connection on port " << port << " in TIME_WAIT: the test cannot verify the restart");

    auto second_directory = ecf::test::scaffold::MakeDirectory{}.create();
    Launched second(*server, port, second_directory.path());
    BOOST_CHECK_MESSAGE(second.answers(), "the second service does not answer on port " << port);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(T_RestPermissions)

///
/// @brief Verifies that a service whose refresh is refused, the server using Permissions and not listing the account
///        of the service, starts, and refuses every request, from the start.
///
BOOST_AUTO_TEST_CASE(test_refresh_refused) {
    ECF_NAME_THIS_TEST();

    auto server = start_server(R"([{"user": "admin", "permissions": "rwxlops"}])");
    load(*server);

    RestService service(*server, service_port_min, service_port_max, http_backend);
    check_every_request_refused(service);
}

///
/// @brief Verifies that a service whose account is listed, and whose copy of the tree therefore carries the server
///        Permissions attribute, refuses every request.
///
BOOST_AUTO_TEST_CASE(test_server_attribute_in_the_tree) {
    ECF_NAME_THIS_TEST();

    auto server = start_server(listing_login_user());
    load(*server);

    RestService service(*server, service_port_min, service_port_max, http_backend);
    check_every_request_refused(service);
}

///
/// @brief Verifies that against a server without Permissions, the service works as before.
///
BOOST_AUTO_TEST_CASE(test_unrestricted_server) {
    ECF_NAME_THIS_TEST();

    auto server = start_server("");
    load(*server);

    RestService service(*server, service_port_min, service_port_max, http_backend);
    check_served(service);
}

///
/// @brief Verifies the transitions of a running service, as the server behind it changes: a usable copy becoming
///        refused when the server restarts with Permissions, the refusal kept through a change of the server attribute
///        and while the server is unreachable, and the service usable again once a refresh succeeds against a server
///        without Permissions.
///
BOOST_AUTO_TEST_CASE(test_transitions) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    // The servers succeed one another on the same port, held by the test
    auto held       = MakePort{}.with(AutomaticPortValue{3141}).create_owned();
    const auto port = std::to_string(held->value());

    auto server = start_server("", port);
    load(*server);
    RestService service(*server, service_port_min, service_port_max, http_backend);
    check_served(service);

    // The server restarts with Permissions, not listing the account of the service: the copy is dropped
    server->stop();
    server.reset();
    server = start_server(R"([{"user": "admin", "permissions": "rwxlops"}])", port);
    load(*server);
    BOOST_REQUIRE(eventually(service, true));
    check_every_request_refused(service);

    // The account of the service is listed: the refresh succeeds, the tree carries the server attribute
    auto admin = server->administrator();
    BOOST_REQUIRE_MESSAGE(admin->permissions("update", "/", listing_login_user(), false) == 0, admin->errorMsg());
    BOOST_CHECK(stays(service, true));

    // The account is no longer listed: its news are denied, and so is its refresh
    BOOST_REQUIRE_MESSAGE(
        admin->permissions("update", "/", R"([{"user": "admin", "permissions": "rwxlops"}])", false) == 0,
        admin->errorMsg());
    BOOST_CHECK(stays(service, true));

    // The server is unreachable: the refusal holds
    server->stop();
    server.reset();
    BOOST_CHECK(stays(service, true));

    // The server restarts without Permissions: the service is usable again
    server = start_server("", port);
    load(*server);
    BOOST_REQUIRE(eventually(service, false));
    check_served(service);

    // The server restarts with Permissions, the account of the service keeping r, with the same suites (and change
    // numbers close to those of the copy): the service refuses, without having been denied anything
    server->stop();
    server.reset();
    server = start_server(listing_login_user(), port);
    load(*server);
    BOOST_REQUIRE(eventually(service, true));
    check_every_request_refused(service);
    BOOST_CHECK(stays(service, true));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
