// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <netinet/in.h>
#include <sys/socket.h>

#include "PermissionsServer.hpp"
#include "RestService.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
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
/// @brief Reserves the first port of the given range that is free.
///
/// @param[in] min The lowest port of the range
/// @param[in] max The highest port of the range
/// @return The reserved port, held until the returned object is destroyed.
/// @throws std::runtime_error when no port of the range can be reserved.
///
std::unique_ptr<ecf::test::scaffold::Port> reserve(int min, int max) {
    using namespace ecf::test::scaffold;
    for (int port = min; port <= max; ++port) {
        try {
            return MakePort{}.with(SpecificPortValue{static_cast<Port::port_t>(port)}).create_owned();
        }
        catch (const MakePort::UnableToLockPort&) {
            // locked by another test, or bound: try the next port
        }
    }
    throw std::runtime_error("no free port in [" + std::to_string(min) + ", " + std::to_string(max) + "]");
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
    ///
    Launched(const PermissionsServer& server, std::string port, const fs::path& directory)
        : port_{std::move(port)},
          output_{directory / "service.out"} {
        const auto tokens = directory / "tokens.json";
        std::ofstream(tokens) << "[]\n";

        ecf::test::scaffold::WithoutTestEnvironmentVariable user("ECF_USER");
        ecf::test::scaffold::WithoutTestEnvironmentVariable protocol("ECF_HOST_PROTOCOL");
        ecf::test::scaffold::WithTestEnvironmentVariable host("ECF_HOST", "localhost");
        ecf::test::scaffold::WithTestEnvironmentVariable server_port("ECF_PORT", server.port());

        std::vector<std::string> args{"--no_ssl",
                                      "--port",
                                      port_,
                                      "--ecflow_host",
                                      "localhost",
                                      "--ecflow_port",
                                      server.port(),
                                      "--polling_interval",
                                      "1",
                                      "--tokens_file",
                                      tokens.string()};
        if (http_backend) {
            args.emplace_back("--http");
        }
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

    std::string port;
    {
        RestService service(server, service_port_min, service_port_max);
        port = service.port();

        auto response = service.get("/v1/suites");
        BOOST_REQUIRE(response);
        BOOST_CHECK_EQUAL(response->status, 200);
    }
    // The reservation of the port is released
    BOOST_CHECK(!fs::exists(ecf::test::scaffold::LockFile::port_lock_path(port)));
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

    ecf::test::scaffold::Process service(RestService::executable(), {"--listen_report_file", ""});
    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 1);
    BOOST_CHECK(service.read_stderr().find("--listen_report_file requires a file name") != std::string::npos);
}

///
/// @brief Verifies that the service refuses --listen_report_file with --port 0, whose report would not name the port.
///
BOOST_AUTO_TEST_CASE(test_rest_service_refuses_a_listen_report_on_port_0) {
    ECF_NAME_THIS_TEST();

    // In a directory of the test, so that a service that accepts the option leaves no report elsewhere
    auto directory  = ecf::test::scaffold::MakeDirectory{}.create();
    const auto file = directory.path() / "listen";

    ecf::test::scaffold::Process service(RestService::executable(),
                                         {"--port", "0", "--listen_report_file", file.string()});
    BOOST_CHECK_EQUAL(exit_status_within_10s(service).value_or(-1), 1);
    BOOST_CHECK(service.read_stderr().find("--listen_report_file cannot be used with port 0") != std::string::npos);
}

///
/// @brief Verifies that a service that cannot refresh its copy of the tree is reported, killed, and its port released.
///
BOOST_AUTO_TEST_CASE(test_rest_service_start_failure_cleans_up) {
    ECF_NAME_THIS_TEST();

    // A server that requires a password from the login user: the service cannot authenticate, and stops. Its port is
    // reserved among those of the other tests, before the reservations of the service move to a directory of the
    // test's own
    PermissionsServer server(Credentials{"admin", "admin-secret"}, {}, "");

    auto locks = ecf::test::scaffold::MakeDirectory{}.create();
    ecf::test::scaffold::WithTestEnvironmentVariable lock_directory("ECF_PORT_LOCK_DIR", locks.path().string());

    BOOST_CHECK_THROW(RestService(server, service_port_min, service_port_max), std::runtime_error);

    for (const auto& entry : fs::directory_iterator(locks.path())) {
        const auto port = std::stoi(entry.path().stem().string());
        BOOST_CHECK_MESSAGE(port < service_port_min || port > service_port_max,
                            "the port of the service is still locked: " << port);
    }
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
/// @brief Verifies that a service starts on the port of a service just stopped, whose connections are in TIME_WAIT.
///
BOOST_AUTO_TEST_CASE(test_service_restarts_on_the_port_of_a_stopped_service) {
    ECF_NAME_THIS_TEST();

    auto server     = start_server("");
    const auto held = reserve(service_port_min, service_port_max);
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
