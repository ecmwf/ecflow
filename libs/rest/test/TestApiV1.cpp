// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <fstream>
#include <future>
#include <initializer_list>
#include <memory>
#include <pwd.h>
#include <random>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

#include <boost/asio.hpp>

#include "Certificate.hpp"
#include "InheritedSignals.hpp"
#include "InvokeServer.hpp"
#include "TokenFile.hpp"
#include "ecflow/base/Stats.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/HttpLibrary.hpp"
#include "ecflow/core/PasswordEncryption.hpp"
#include "ecflow/http/ApiV1Impl.hpp"
#include "ecflow/http/BasicAuth.hpp"
#include "ecflow/http/DefsStorage.hpp"
#include "ecflow/http/HttpServer.hpp"
#include "ecflow/http/HttpServerException.hpp"
#include "ecflow/http/JSON.hpp"
#include "ecflow/http/TypeToJson.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Http)

ECF_TEST_SUITE(T_ApiV1)

using ecf::http::HttpServer;
using ecf::http::HttpStatusCode;
using ecf::http::ojson;

const std::string API_HOST        = "localhost";
const std::string API_KEY         = TokenFile::generate_token();
const std::string API_KEY_pbkdf2  = TokenFile::generate_token();
const std::string API_KEY_expired = TokenFile::generate_token();
const std::string API_KEY_revoked = TokenFile::generate_token();

// The range of TCP ports considered when selecting the port used by the REST API server under test.
//
// Both ranges lie below the ephemeral port range allocated by the operating system (Linux allocates from
// 32768 upwards, macOS from 49152 upwards), since a port in the ephemeral range may be assigned by
// the OS, making it unavailable to bind.
//
// The ranges are disjoint, as the test binaries for the two backends are allowed to run concurrently.

#if defined(ECF_TEST_HTTP_BACKEND)
static const int ECF_TEST_HTTP_PORT_MIN            = 20000;
static const int ECF_TEST_HTTP_PORT_MAX            = 24999;
static const int ECF_TEST_ECFLOW_PORT_MIN          = 30000;
static const int ECF_TEST_ECFLOW_PORT_MAX          = 30999; // [30000, 30999], 1000 ports to be randomly selected from.
static const std::string ECF_TEST_HTTP_TOKENS_FILE = "api-tokens.using_http_backend.json";
#else
static const int ECF_TEST_HTTP_PORT_MIN            = 25000;
static const int ECF_TEST_HTTP_PORT_MAX            = 29999;
static const int ECF_TEST_ECFLOW_PORT_MIN          = 31000;
static const int ECF_TEST_ECFLOW_PORT_MAX          = 31999; // [31000, 31999], 1000 ports to be randomly selected from.
static const std::string ECF_TEST_HTTP_TOKENS_FILE = "api-tokens.using_tcpip_backend.json";
#endif

///
/// @brief Reserves a TCP port, available on the local host, from the range [@p min, @p max].
///
/// Candidate ports are drawn at random, and each candidate is reserved by locking it (which creates the
/// related lock file, and confirms the port can be bound); the first candidate that can be reserved is
/// selected. The reservation is held until the returned Port is destroyed, so that concurrent test runs
/// do not select the same port.
///
/// @param[in] min The lowest port number considered
/// @param[in] max The highest port number considered
/// @param[in] attempts The maximum number of candidate ports considered
/// @return The reserved port
/// @throws std::runtime_error if no available port is found within the given number of attempts
///
std::unique_ptr<ecf::test::scaffold::Port> reserve_available_port(int min, int max, int attempts = 100) {
    using namespace ecf::test::scaffold;

    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution<> distrib(min, max);

    for (int i = 0; i < attempts; ++i) {
        auto candidate = static_cast<Port::port_t>(distrib(gen));
        try {
            return MakePort{}.with(SpecificPortValue{candidate}).create_owned();
        }
        catch (const MakePort::UnableToLockPort&) {
            // candidate is locked by another test, or already bound; try another
        }
    }

    throw std::runtime_error("Unable to find an available port in the range [" + std::to_string(min) + ", " +
                             std::to_string(max) + "], after " + std::to_string(attempts) + " attempts");
}

///
/// @brief Provides the TCP port used by the REST API server under test.
///
/// The port is reserved on first use, and remains unchanged (and reserved) for the remainder of the test run.
///
/// @return The selected port number
/// @throws std::runtime_error if no available port is found
///
int api_port() {
    static const auto port = reserve_available_port(ECF_TEST_HTTP_PORT_MIN, ECF_TEST_HTTP_PORT_MAX);
    return static_cast<int>(port->value());
}

///
/// @brief Provides the TCP port used by the REST API server under test, in textual form.
///
/// @return The selected port number, as a string
/// @throws std::runtime_error if no available port is found
///
const std::string& api_port_str() {
    static const std::string port = std::to_string(api_port());
    return port;
}

///
/// @brief Provides the TCP port of the ecFlow server that backs the REST API server under test.
///
/// When ECF_PORT is already set in the environment, that exact port is reserved, so that a run can be
/// pinned to a known server port; otherwise a port is drawn from the range assigned to this test, which
/// lies below the ephemeral range of Linux (32768-60999) and macOS (49152-65535), so that an outgoing
/// connection of a concurrent test is never assigned one of these ports as its source port. Either
/// way the reservation confirms that nothing is bound to the port, so that concurrent test runs, including
/// build jobs of other repositories sharing the host, never talk to each other's ecFlow server. The port
/// is reserved on first use, and remains unchanged (and reserved) for the remainder of the test run.
///
/// @return The selected port number
/// @throws ecf::test::scaffold::MakePort::UnableToLockPort if the port given by ECF_PORT is not available
/// @throws std::runtime_error if no available port is found in the assigned range
///
int ecflow_port() {
    using namespace ecf::test::scaffold;

    static const auto port = []() -> std::unique_ptr<Port> {
        if (ecf::environment::has("ECF_PORT")) {
            auto requested = ecf::convert_to<Port::port_t>(ecf::environment::get("ECF_PORT"));
            return MakePort{}.with(SpecificPortValue{requested}).create_owned();
        }
        return reserve_available_port(ECF_TEST_ECFLOW_PORT_MIN, ECF_TEST_ECFLOW_PORT_MAX);
    }();
    return static_cast<int>(port->value());
}

///
/// @brief Provisions the certificate used by the REST API server under test.
///
/// The certificate is provisioned in the directory given by ECF_RESTAPI_CERT_DIRECTORY, as defined by the
/// build system, and is removed once the test completes. The same variable directs the server under test
/// to the certificate.
///
/// The ECF_RESTAPI_CERT_DIRECTORY must be provided, and be specific for the test. The sharing of this
/// directory between multiple tests causes a race condition, where certificates can potentially be overwritten.
/// Two concurrent provisions write server.key and server.crt in turn, and an interleaving of those writes
/// leaves behind a certificate and a private key that do not belong together. The server is then unable to
/// create an SSL context, and reports that as an inability to acquire the port, since bind_to_port() declines
/// to bind a server that is not in a usable state.
///
/// @return The provisioned Certificate, which removes the certificate files once destroyed
/// @throws std::runtime_error if ECF_RESTAPI_CERT_DIRECTORY is undefined or empty
///
std::unique_ptr<Certificate> create_certificate() {
    auto configured = ecf::environment::fetch("ECF_RESTAPI_CERT_DIRECTORY");

    if (!configured || configured.value().empty()) {
        throw std::runtime_error("No valid ECF_RESTAPI_CERT_DIRECTORY provided. A certificate directory is required "
                                 "for this test, typically provided by the build system; falling back to a "
                                 "default/shared directory would cause a race condition with tests overwriting each "
                                 "other's certificate.");
    }

    const std::string path_to_cert = configured.value();

    fs::create_directories(path_to_cert);

    auto cert = std::make_unique<Certificate>(path_to_cert);

    ECF_TEST_MESSAGE("Certificates at " << path_to_cert);

    return cert;
}

std::unique_ptr<TokenFile> create_token_file() {
    fs::path cwd(fs::current_path());
    std::string tokens_file = cwd.string() + ECF_TEST_HTTP_TOKENS_FILE;

    // Generate 4 random bearer tokens with different configurations
    std::vector<BearerToken> entries = {
        {API_KEY, "test-app-1", "", ""},                             // valid, no expiry
        {API_KEY_pbkdf2, "test-app-2", "2100-01-01T00:00:00Z", ""},  // valid, future expiry
        {API_KEY_expired, "test-app-3", "2000-01-01T00:00:00Z", ""}, // expired
        {API_KEY_revoked, "test-app-4", "", "2000-01-01T00:00:00Z"}, // revoked
    };

    auto tokenfile = std::make_unique<TokenFile>(tokens_file, entries);
    ECF_TEST_MESSAGE("Token file " << tokens_file);
    return tokenfile;
}

static std::unique_ptr<std::thread> api_server;

///
/// @brief The state of the REST API server under test, as observed by the test.
///
enum class ApiServerStatus {
    starting, ///< The server thread has been launched, but the server is not yet accepting connections
    ready,    ///< The server is accepting connections
    failed,   ///< The server thread terminated with an error (for example, the port could not be bound)
    stopped   ///< The server terminated normally
};

static std::atomic<ApiServerStatus> api_server_status{ApiServerStatus::starting};

///
/// @brief The error reported by the server thread; only meaningful once the status is @c failed.
///
/// The value is published by the store to @c api_server_status that accompanies it, and must not be read
/// before that store has been observed.
///
static std::string api_server_error;

void start_api_server() {
    if (ecf::environment::has("NO_API_SERVER")) {
        return; // terminate early, for debugging purposes
    }

    api_server_status = ApiServerStatus::starting;
    api_server_error.clear();

    api_server = std::make_unique<std::thread>([] {
        std::string port = api_port_str();
        fs::path cwd(fs::current_path());
        std::string tokens_file = cwd.string() + ECF_TEST_HTTP_TOKENS_FILE;

        // clang-format off
        std::array argv = {
            "ecflow_http"
            , "-v"
            , "--polling_interval", "1"
            , "--port", port.c_str()
            , "--tokens_file", tokens_file.c_str()
    #if defined(ECF_TEST_HTTP_BACKEND)
            , "--http"
    #endif
        };
        // clang-format on

        try {
            HttpServer server(argv.size(), const_cast<char**>(argv.data()));
            // The server reports the acquisition of the port itself, which is the only reliable indication
            // that it is ready: a probe performed by the test cannot distinguish the server under test from
            // an unrelated process holding the same port.
            auto on_bound = [&] { api_server_status = ApiServerStatus::ready; };
            server.run(on_bound);
            api_server_status = ApiServerStatus::stopped;
        }
        catch (const std::exception& e) {
            // Report the failure, rather than letting the exception escape the thread and terminate the process.
            api_server_error  = e.what();
            api_server_status = ApiServerStatus::failed;
        }
    });

    // Wait up to 10 seconds (100 * 100ms) for the server to acquire the port, giving up as soon as the
    // server thread reports a failure.
    for (int i = 0; i < 100 && api_server_status == ApiServerStatus::starting; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    if (api_server_status == ApiServerStatus::failed) {
        ECF_FAIL("REST API server failed to start on port " + api_port_str() + ": " + api_server_error);
        return;
    }

    if (api_server_status != ApiServerStatus::ready) {
        ECF_FAIL("REST API server did not acquire port " + api_port_str() + " within 10 seconds");
        return;
    }
}

std::unique_ptr<InvokeServer> start_ecflow_server() {
    if (ecf::environment::has("NO_ECFLOW_SERVER")) {
        return nullptr;
    }

    bool use_http_backend = false;
#if defined(ECF_TEST_HTTP_BACKEND)
    use_http_backend = true;
#endif

    auto srv = std::make_unique<InvokeServer>(use_http_backend);

    auto port = ecf::environment::get("ECF_PORT");
    ECF_REQUIREM(srv->server_started, {"Server failed to start on port ", port});
    ECF_TEST_MESSAGE("ecflow server at localhost:" << port);

    return srv;
}

httplib::Result request(const std::string& method,
                        const std::string& resource,
                        const std::string& payload             = "",
                        const std::string& token               = "",
                        const httplib::Headers& custom_headers = {}) {
    httplib::SSLClient c(API_HOST, api_port());

    c.enable_server_certificate_verification(false);
    // Set connection timeout
    c.set_connection_timeout(3);
    // Set read and write timeouts
    // This prevents blocking indefinitely, after connection established, during the SSL handshake.
    c.set_read_timeout(5);
    c.set_write_timeout(5);

    ECF_TEST_MESSAGE("Request URL: " << method << " " << API_HOST << resource);
    ECF_TEST_MESSAGE("Request body: " << payload);

    httplib::Headers h = {{"Content-type", "application/json"}};

    if ((method == "post" || method == "put" || method == "delete") && token.empty() == false) {
        h.insert(std::make_pair("Authorization", "Bearer " + token));
    }

    for (const auto& kv : custom_headers) {
        h.insert(kv);
    }

    c.set_default_headers(h);

    if (method == "get" || method == "head") {
        return c.Get(resource);
    }
    else if (method == "post") {
        return c.Post(resource, payload, "application/json");
    }
    else if (method == "put") {
        return c.Put(resource, payload, "application/json");
    }
    else if (method == "delete") {
        return c.Delete(resource, payload, "application/json");
    }

    ECF_FAIL("Unknown HTTP method");

    return httplib::Result(nullptr, httplib::Error::Unknown); // to silence compiler warnings
}

struct SetupTest
{
    SetupTest()
        : tokenfile(create_token_file()),
          cert(create_certificate()) {
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGPIPE);

        if (pthread_sigmask(SIG_BLOCK, &set, nullptr) != 0) {
            throw std::runtime_error("Failed to set signal mask");
        }

        // The ecFlow server port is reserved for the whole run, so that no other test (or build job on the
        // same host) can bind it or be mistaken for the server under test
        setenv("ECF_PORT", std::to_string(ecflow_port()).c_str(), 1);
        setenv("ECF_HOST", "localhost", 1);

        // Ensure each separate test uses its own ECF_HOME...
        std::string ecf_home = (fs::current_path() / ("ecf_home_" + ecf::environment::get("ECF_PORT"))).string();
        fs::create_directories(ecf_home);
        setenv("ECF_HOME", ecf_home.c_str(), 1);
    }
    void setup() {
        // This needs to be initialized in setup() instead
        // of constructor... really do not know why
        srv = start_ecflow_server();
        start_api_server();
        printf("======= TESTS STARTING ========\n");
    }

    void teardown() {
        if (api_server && api_server->joinable()) {
            if (api_server_status == ApiServerStatus::ready) {
                // Request server to shut down gracefully.
                printf("Shutting down REST API\n");
                auto s = request("get", "/v1/shutdown");
                if (s && s->status != 200) {
                    ECF_TEST_MESSAGE("WARNING: REST API shutdown request returned status " << s->status);
                }
                else if (!s) {
                    ECF_TEST_MESSAGE("WARNING: REST API shutdown request received no response");
                }
            }
            printf("Waiting for REST API thread to finish\n");
            api_server->join();
        }

        printf("Shutting down Token file\n");
        tokenfile.reset();

        printf("Shutting down Certificate\n");
        cert.reset();

        printf("Shutting down ecFlow (main) server\n");
        srv.reset();
    }

    ~SetupTest() { printf("======= TESTS FINISHED ========\n"); }

    std::unique_ptr<TokenFile> tokenfile{nullptr};
    std::unique_ptr<Certificate> cert{nullptr};
    std::unique_ptr<InvokeServer> srv{nullptr};
};

ECF_TEST_GLOBAL_FIXTURE(SetupTest);

httplib::Response handle_response(const httplib::Result& r,
                                  HttpStatusCode expected_code = HttpStatusCode::success_ok,
                                  bool throw_on_error          = false) {
    if (r) {
        ECF_TEST_MESSAGE("Return code: " << r->status);
        ECF_TEST_MESSAGE("Return value: " << r->body);
    }
    else {
        ECF_TEST_MESSAGE("Null reply from server");
    }

    if (throw_on_error) {
        if (!r) {
            throw std::runtime_error("nullptr reply from server");
        }
        else if (r->status != expected_code) {
            throw std::runtime_error(
                "Expected status code: " + ecf::convert_to<std::string>(static_cast<int>(expected_code)) +
                " got: " + ecf::convert_to<std::string>(r->status));
        }
    }
    else {
        ECF_REQUIREM(r, "ERROR: no response");
        ECF_REQUIREM(r->status == expected_code,
                     "ERROR: status code is not " + ecf::convert_to<std::string>(static_cast<int>(expected_code)));
    }

    return httplib::Response(*r);
}

template <typename F>
bool wait_until(F f, int wait_time = 1, int wait_count = 10) {
    int c = 0;

    while (f() == false) {
        c++;
        if (c > wait_count) {
            ECF_FAIL("Test failed");
        }
        sleep(wait_time);
    }
    return true;
}

bool check_for_path(const std::string& path) {
    try {
        handle_response(request("head", path), HttpStatusCode::success_ok, true);
        return true;
    }
    catch (...) {
        return false;
    }
}

bool check_for_element(const std::string& path,
                       const std::string& key_name,
                       const std::string& attr_name,
                       const std::string& value) {

    try {
        auto r = handle_response(request("get", path), HttpStatusCode::success_ok, true);
        auto j = ojson::parse(r.body);

        if (j.is_null()) {
            return false;
        }
        else if (j.is_array() == false) {
            j = ojson::array({j});
            ECF_TEST_DBG("json is " << j);
        }

        for (const auto& x : j) {
            if (attr_name.empty() == false) {
                // { "name": "foo", "value": "bar"}
                if (attr_name == x["name"] && value == ecf::http::json_type_to_string(x[key_name])) {
                    return true;
                }
            }
            else if (key_name.empty() == false) {
                // { "foo" : "bar" }
                if (ecf::http::json_type_to_string(x[key_name]) == value) {
                    return true;
                }
            }
            else {
                // "bar"
                if (value == ecf::http::json_type_to_string(x)) {
                    return true;
                }
            }
        }
    }
    catch (const std::exception& e) {
        ECF_TEST_MESSAGE(e.what());
    }
    return false;
}

///
/// @brief Verifies that a child started by the test program, while the server of the global fixture runs, ends on
///        SIGINT: the test program does not leave SIGINT ignored for its children.
///
/// Skipped when the program itself started with SIGINT ignored.
///
ECF_TEST_CASE(test_child_ends_on_sigint, *ecf::test::precondition(ecf::test::rest::sigint_reaches_children)) {
    // A child that survives exits with status 0; the status of a child ended by a signal is the number of the signal
    ecf::test::scaffold::Process child("/bin/sh", {"-c", "kill -INT $$; exit 0"});
    ECF_CHECK_EQUAL(child.wait(), SIGINT);
    // An error of the shell, which could also exit with status 2, writes a message
    ECF_CHECK_EQUAL(child.read_stderr(), "");
}

///
/// @brief Verifies that the ecFlow server of the REST tests is reported as not started, as soon as it exits, when its
///        port is held by another listener, and that nothing is sent to that listener.
///
ECF_TEST_CASE(test_invoke_server_rejects_a_port_held_by_another_listener) {
    using namespace ecf::test::scaffold;
    auto port = reserve_available_port(ECF_TEST_ECFLOW_PORT_MIN, ECF_TEST_ECFLOW_PORT_MAX);
    auto home = MakeDirectory{}.create();
    WithTestEnvironmentVariable ecf_port("ECF_PORT", std::to_string(port->value()));
    WithTestEnvironmentVariable ecf_home("ECF_HOME", home.path().string());

    // A listener that is not an ecFlow server holds the port; it binds with SO_REUSEADDR, so that connections of
    // earlier tests still in TIME_WAIT on the port do not prevent it
    boost::asio::io_context io;
    boost::asio::ip::tcp::acceptor foreign(
        io, {boost::asio::ip::tcp::v4(), static_cast<unsigned short>(port->value())}, /*reuse_addr=*/true);

    bool use_http_backend = false;
#if defined(ECF_TEST_HTTP_BACKEND)
    use_http_backend = true;
#endif

    const auto started = std::chrono::steady_clock::now();
    {
        InvokeServer server(use_http_backend);
        ECF_CHECKM(!server.server_started, {"a server was taken as started on port ", port->value()});
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECKM(elapsed < std::chrono::seconds(10),
               {"failed after ", std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), " s"});

    // Nothing was sent to the listener: neither a request for an answer, nor a request to terminate
    foreign.non_blocking(true);
    boost::asio::ip::tcp::socket connection(io);
    boost::system::error_code error;
    foreign.accept(connection, error);
    ECF_CHECKM(error == boost::asio::error::would_block,
               {"the listener received a connection: ", (error ? error.message() : "accepted")});
}

///
/// @brief Verifies that the REST API reports a running server, answers a ping, and creates, updates and deletes a
///        server variable.
///
ECF_TEST_CASE(test_server) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    handle_response(request("get", "/v1/server/ping"));

    handle_response(
        request("post", "/v1/server/attributes", R"({"type":"variable","name":"foo","value":"bar"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] { return check_for_element("/v1/server/attributes?filter=variables", "value", "foo", "bar"); });

    handle_response(
        request("put", "/v1/server/attributes", R"({"type":"variable","name":"foo","value":"baz"})", API_KEY));
    wait_until([] { return check_for_element("/v1/server/attributes?filter=variables", "value", "foo", "baz"); });

    handle_response(request("delete", "/v1/server/attributes", R"({"type":"variable","name":"foo"})", API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until(
        [] { return false == check_for_element("/v1/server/attributes?filter=variables", "value", "foo", "baz"); });
}

///
/// @brief Verifies that a copy of the tree already obtained does not change when a refresh publishes a new copy with an
///        added server variable.
///
ECF_TEST_CASE(test_copy_of_the_tree_is_not_changed_by_a_refresh) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    // A request holds the copy it was given while the service refreshes the tree: the refresh publishes a new copy,
    // and never changes the one in use
    const auto before = ecf::http::get_defs();
    std::string value;
    ECF_REQUIRE(!before->server_state().find_user_variable("refresh_probe", value));

    handle_response(
        request(
            "post", "/v1/server/attributes", R"({"type":"variable","name":"refresh_probe","value":"set"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/server/attributes?filter=variables", "value", "refresh_probe", "set"); });

    ECF_CHECKM(!before->server_state().find_user_variable("refresh_probe", value),
               "the copy in use was changed by the refresh");
    ECF_CHECK(ecf::http::get_defs()->server_state().find_user_variable("refresh_probe", value));
    ECF_CHECK_EQUAL(value, "set");

    handle_response(
        request("delete", "/v1/server/attributes", R"({"type":"variable","name":"refresh_probe"})", API_KEY),
        HttpStatusCode::success_no_content);
}

///
/// @brief Verifies that a node taken from a copy of the tree keeps that copy alive, and can still give its path, after
///        a refresh publishes a new copy.
///
ECF_TEST_CASE(test_node_keeps_its_copy_of_the_tree_alive) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    request("delete", "/v1/suites/lifetime/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/lifetime/definition"); });
    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite lifetime\n  family f\n    task t\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/lifetime/definition"); });

    // A request reading a node walks its ancestors, which belong to the copy of the tree it was taken from: the node
    // keeps that copy alive while a refresh publishes a new one
    // The node and the copy it belongs to, taken from the same publication
    std::weak_ptr<Defs> copy;
    node_ptr node;
    wait_until([&copy, &node] {
        const auto defs = ecf::http::get_defs();
        node            = ecf::http::get_node("/lifetime/f/t");
        copy            = defs;
        return node->defs() == defs.get();
    });

    handle_response(
        request(
            "post", "/v1/server/attributes", R"({"type":"variable","name":"lifetime_probe","value":"set"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] {
        std::string value;
        return ecf::http::get_defs()->server_state().find_user_variable("lifetime_probe", value);
    });

    ECF_REQUIREM(!copy.expired(), "the copy of the tree of a node in use was destroyed by a refresh");
    ECF_CHECK_EQUAL(node->absNodePath(), "/lifetime/f/t");

    handle_response(
        request("delete", "/v1/server/attributes", R"({"type":"variable","name":"lifetime_probe"})", API_KEY),
        HttpStatusCode::success_no_content);
    handle_response(request("delete", "/v1/suites/lifetime/definition", "", API_KEY),
                    HttpStatusCode::success_no_content);
}

///
/// @brief Gets a resource of the REST API without writing to the output, for use by several threads.
///
/// @param[in] resource The path of the resource.
/// @return The body of the response, or a marker of the failure.
///
std::string quiet_get(const std::string& resource) {
    httplib::SSLClient c(API_HOST, api_port());
    c.enable_server_certificate_verification(false);
    c.set_connection_timeout(3);
    c.set_read_timeout(5);
    c.set_write_timeout(5);
    auto response = c.Get(resource, httplib::Headers{{"Content-type", "application/json"}});
    if (!response) {
        return "<no response>";
    }
    if (response->status != 200) {
        return "<status " + std::to_string(response->status) + ">";
    }
    return response->body;
}

///
/// @brief Verifies that simultaneous requests for the attributes and the status of a task, on a fresh copy of the tree,
///        all receive the same answers.
///
ECF_TEST_CASE(test_concurrent_reads_of_a_copy_of_the_tree_agree) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    request("delete", "/v1/suites/concurrent/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/concurrent/definition"); });
    // Once begun, the task t stays queued with its trigger evaluated and false, and no task is submitted
    handle_response(
        request(
            "post",
            "/v1/suites",
            R"({"definition" : "suite concurrent\n  limit L 1\n  family f\n    inlimit L\n    task a\n      defstatus complete\n    task t\n      trigger a == aborted\n      meter m 0 10 5\n  endfamily\n  task other\n    defstatus complete\nendsuite"})",
            API_KEY),
        HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/concurrent/definition"); });
    handle_response(request("put", "/v1/suites/concurrent/status", R"({"action":"begin"})", API_KEY));
    wait_until([] { return check_for_element("/v1/suites/concurrent/other/status", "status", "", "complete"); });

    // A change elsewhere publishes a copy of the tree, which none of the reads below has read yet; waiting for it
    // reads no state kept by the task t
    handle_response(request("post",
                            "/v1/suites/concurrent/other/attributes",
                            R"({"type":"variable","name":"fresh_copy","value":"1"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element("/v1/suites/concurrent/other/attributes?filter=variables", "value", "fresh_copy", "1");
    });

    // Reads that create or rewrite the state kept by a node (the explanations of a status, which evaluate the
    // trigger, and the generated variables), made at once by several requests on the same fresh copy of the tree,
    // all give the same answer
    const std::vector<std::string> resources{"/v1/suites/concurrent/f/t/attributes",
                                             "/v1/suites/concurrent/f/t/status"};
    constexpr int readers = 8;
    std::vector<std::future<std::vector<std::string>>> results;
    for (int r = 0; r < readers; ++r) {
        results.push_back(std::async(std::launch::async, [&resources] {
            std::vector<std::string> bodies;
            for (int i = 0; i < 5; ++i) {
                for (const auto& resource : resources) {
                    bodies.push_back(quiet_get(resource));
                }
            }
            return bodies;
        }));
    }
    std::vector<std::vector<std::string>> all_bodies;
    for (auto& result : results) {
        all_bodies.push_back(result.get());
    }

    std::vector<std::string> expected;
    for (const auto& resource : resources) {
        expected.push_back(handle_response(request("get", resource)).body);
    }
    ECF_CHECKM(expected[1].find("a(complete) == aborted") != std::string::npos,
               {"the status explains the trigger: ", expected[1]});
    for (const auto& bodies : all_bodies) {
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            ECF_CHECK_EQUAL(bodies[i], expected[i % resources.size()]);
        }
    }

    handle_response(request("delete", "/v1/suites/concurrent/definition", "", API_KEY),
                    HttpStatusCode::success_no_content);
}

///
/// @brief Verifies that a suite created through the REST API appears in the list and the trees, returns its definition,
///        and can be begun and suspended.
///
ECF_TEST_CASE(test_suite) {
    // remove test-suite if it exists; disregard any problems with the call
    request("delete", "/v1/suites/test/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/test/definition"); });

    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite test\n  family a\n    task a\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/test/definition"); });

    auto result = handle_response(request("get", "/v1/suites"));

    auto content = ojson::parse(result.body);
    bool found   = false;

    for (const auto& suite : content) {
        if (suite.get<std::string>() == "test") {
            found = true;
            break;
        }
    }
    ECF_REQUIRE(found);

    result  = handle_response(request("get", "/v1/suites/tree"));
    content = ojson::parse(result.body);
    found   = false;

    for (const auto& suite : content.items()) {
        if (suite.key() == "test") {
            found = true;
            break;
        }
    }

    ECF_REQUIRE(found);

    result  = handle_response(request("get", "/v1/suites/test/a/tree"));
    content = ojson::parse(result.body);
    found   = false;

    for (const auto& node : content.items()) {
        if (node.key() == "a") {
            found = true;
            break;
        }
    }

    ECF_REQUIRE(found);

    handle_response(request("put", "/v1/suites/test/status", R"({"action":"begin"})", API_KEY));

    auto response = ojson::parse(handle_response(request("get", "/v1/suites/test/definition")).body);

    const std::string& correct = "suite test\n  family a\n    task a\n  endfamily\nendsuite\n";

    ECF_REQUIRE(response.at("definition").get<std::string>() == correct);

    handle_response(request("put", "/v1/suites/test/status", R"({"action":"suspend"})", API_KEY));
    wait_until([] { return check_for_element("/v1/suites/test/status?filter=status", "", "", "suspended"); });
}

///
/// @brief Verifies that the tree holds the nested names of the suites, families and tasks, by default and with
///        content=basic, for all suites or one node.
///
ECF_TEST_CASE(test_node_basic_tree) {
    // Clean up -- in case there is any left-over from passed/failed tests
    request("delete", "/v1/suites/basic_suite/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/basic_suite/definition"); });

    // Publish 'basic_suite' suite

    std::string suite_definition =
        R"({"definition" : "suite basic_suite\n  family f\n    task t\n      label l \"value\"\n      meter m 0 100 50\n      event e\n  endfamily\nendsuite\n# comment"})";
    handle_response(request("post", "/v1/suites", suite_definition, API_KEY), HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/basic_suite/definition"); });

    // Retrieve 'basic_suite' suite tree
    {
        auto result  = handle_response(request("get", "/v1/suites/tree"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.contains("basic_suite"));
        ECF_REQUIRE(content["basic_suite"].contains("f"));
        ECF_REQUIRE(content["basic_suite"]["f"].contains("t"));
    }

    // Retrieve 'basic_suite' suite tree, explicitly specifying basic content
    {
        auto result  = handle_response(request("get", "/v1/suites/tree?content=basic"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.contains("basic_suite"));
        ECF_REQUIRE(content["basic_suite"].contains("f"));
        ECF_REQUIRE(content["basic_suite"]["f"].contains("t"));
    }

    // Retrieve specific node tree
    {
        auto result  = handle_response(request("get", "/v1/suites/basic_suite/f/tree?content=basic"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.contains("f"));
        ECF_REQUIRE(content["f"].contains("t"));
    }

    // Clean up
    request("delete", "/v1/suites/basic_suite/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/basic_suite/definition"); });
}

///
/// @brief Verifies that content=full shows node states, nested children, three task attributes and an empty task alias
///        list in both the complete tree and the family subtree.
///
ECF_TEST_CASE(test_node_full_tree) {
    // Clean up -- in case there is any left-over from passed/failed tests
    request("delete", "/v1/suites/full_suite/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/full_suite/definition"); });

    // Publish 'full_tree' suite

    std::string suite_definition =
        R"({"definition" : "suite full_suite\n  family f\n    task t\n      label l \"value\"\n      meter m 0 100 50\n      event e\n  endfamily\nendsuite\n# comment"})";
    handle_response(request("post", "/v1/suites", suite_definition, API_KEY), HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/full_suite/definition"); });

    // Retrieve 'full_suite' suite tree, explicitly specifying full content
    {
        auto result  = handle_response(request("get", "/v1/suites/tree?content=full"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.contains("full_suite"));
        ECF_REQUIRE(content["full_suite"].contains("type"));
        ECF_REQUIRE(content["full_suite"]["type"] == "suite");
        ECF_REQUIRE(content["full_suite"].contains("state"));
        ECF_REQUIRE(content["full_suite"]["state"].contains("node"));
        ECF_REQUIRE(content["full_suite"]["state"].contains("default"));
        ECF_REQUIRE(content["full_suite"].contains("children"));

        ECF_REQUIRE(content["full_suite"]["children"].contains("f"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"].contains("type"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["type"] == "family");
        ECF_REQUIRE(content["full_suite"]["children"]["f"].contains("state"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["state"].contains("node"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["state"].contains("default"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"].contains("children"));

        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"].contains("t"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"].contains("type"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"]["type"] == "task");
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"].contains("state"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"]["state"].contains("node"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"]["state"].contains("default"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"].contains("attributes"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"]["attributes"].size() == 3);
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"].contains("aliases"));
        ECF_REQUIRE(content["full_suite"]["children"]["f"]["children"]["t"]["aliases"].size() == 0);
    }

    // Retrieve 'full_suite' suite tree, explicitly specifying full content
    {
        auto result  = handle_response(request("get", "/v1/suites/full_suite/f/tree?content=full"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.contains("f"));
        ECF_REQUIRE(content["f"].contains("state"));
        ECF_REQUIRE(content["f"]["state"].contains("node"));
        ECF_REQUIRE(content["f"]["state"].contains("default"));
        ECF_REQUIRE(content["f"].contains("children"));

        ECF_REQUIRE(content["f"]["children"].contains("t"));
        ECF_REQUIRE(content["f"]["children"]["t"].contains("state"));
        ECF_REQUIRE(content["f"]["children"]["t"]["state"].contains("node"));
        ECF_REQUIRE(content["f"]["children"]["t"]["state"].contains("default"));
        ECF_REQUIRE(content["f"]["children"]["t"].contains("attributes"));
        ECF_REQUIRE(content["f"]["children"]["t"]["attributes"].size() == 3);
        ECF_REQUIRE(content["f"]["children"]["t"].contains("aliases"));
        ECF_REQUIRE(content["f"]["children"]["t"]["aliases"].size() == 0);
    }

    // Clean up
    request("delete", "/v1/suites/full_suite/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/full_suite/definition"); });
}

///
/// @brief Verifies that the full tree with gen_vars=true also lists the generated variables of a family and a task,
///        marked as generated.
///
ECF_TEST_CASE(test_node_full_tree_with_generated_variables) {
    std::cout << "======== " << ecf::test::current_test()->name << " =========" << std::endl;

    // Clean up -- in case there is any left-over from passed/failed tests
    request("delete", "/v1/suites/full_suite/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/full_suite/definition"); });

    // Publish 'full_tree' suite

    std::string suite_definition =
        R"({"definition" : "suite full_suite\n  family f\n    task t\n      label l \"value\"\n      meter m 0 100 50\n      event e\n  endfamily\nendsuite\n# comment"})";
    handle_response(request("post", "/v1/suites", suite_definition, API_KEY), HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/full_suite/definition"); });

    // Retrieve 'full_suite' suite tree, explicitly requesting generated variables
    {
        auto result  = handle_response(request("get", "/v1/suites/full_suite/f/tree?content=full&gen_vars=true"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.contains("f"));
        // Check family attributes
        ECF_REQUIRE(content["f"].contains("attributes"));
        ECF_REQUIRE(content["f"]["attributes"].size() == 4);
        {
            size_t count = 0;
            for (const auto& attr : content["f"]["attributes"]) {
                ECF_REQUIRE(attr.contains("type"));
                if (attr["type"] == "variable") {
                    ECF_REQUIRE(attr.contains("name"));
                    ECF_REQUIRE(attr.contains("value"));
                    if (attr.contains("generated")) {
                        ECF_REQUIRE(attr["generated"] == true);
                        ++count;
                    }
                }
            }
            ECF_REQUIRE(count >= 2);
        }
        ECF_REQUIRE(content["f"].contains("children"));
        ECF_REQUIRE(content["f"]["children"].contains("t"));
        // Check task attributes
        ECF_REQUIRE(content["f"]["children"]["t"].contains("attributes"));
        ECF_REQUIRE(content["f"]["children"]["t"]["attributes"].size() == 13);
        {
            size_t count = 0;
            for (const auto& attr : content["f"]["children"]["t"]["attributes"]) {
                ECF_REQUIRE(attr.contains("type"));
                if (attr["type"] == "variable") {
                    ECF_REQUIRE(attr.contains("name"));
                    ECF_REQUIRE(attr.contains("value"));
                    if (attr.contains("generated")) {
                        ECF_REQUIRE(attr["generated"] == true);
                        ++count;
                    }
                }
            }
            ECF_REQUIRE(count >= 2);
        }
    }

    // Clean up
    request("delete", "/v1/suites/full_suite/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/full_suite/definition"); });
}

///
/// @brief Verifies that the info of a node can be recursive, filtered by type and state, sorted and limited, and that
///        invalid parameters and unknown nodes are refused.
///
ECF_TEST_CASE(test_node_info) {
    // Clean up
    request("delete", "/v1/suites/suiteX/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/suiteX/definition"); });

    // Create suite 'suiteX'
    //       `-- suiteX
    //         `-- f
    //           `-- t
    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite suiteX\n  family f\n    task t\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/suiteX/definition"); });

    // Check single-element array with correct path, "unknown" state, null time change
    //     This is done before beginning to ensure we handle the "unknown" state, and null time change correctly
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        const auto& entry = content[0];
        ECF_REQUIRE(entry.contains("path"));
        ECF_REQUIRE(entry["path"] == "/suiteX");
        ECF_REQUIRE(entry.contains("state"));
        ECF_REQUIRE(entry["state"] == "unknown");
        ECF_REQUIRE(entry.contains("state_change_time"));
        ECF_REQUIRE(entry["state_change_time"].is_null());
    }

    // Check single-element array with correct full path
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/f/t/info"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f/t");
        ECF_REQUIRE(content[0]["state"] == "unknown");
    }

    // Check recursive=1, must include all nodes in the tree (suite + family + task = 3)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3); // suiteX, f, t

        ECF_REQUIRE(content[0]["path"] == "/suiteX");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f");
        ECF_REQUIRE(content[2]["path"] == "/suiteX/f/t");
    }

    // Check recursive=1 + type=task, must return only the task
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&type=task"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f/t");
    }

    // Check recursive=1 + type=family,task, must return family and task (2 nodes)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&type=family,task"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 2);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f/t");
    }

    // Check type=task without recursive on a suite node, must return empty array since suite is not a task
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?type=task"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.empty());
    }

    // Check type=task directly on the task node, must return the task itself
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/f/t/info?type=task"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f/t");
    }

    // Check type=suite on the suite node, must return the suite itself
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?type=suite"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX");
    }

    // Check that can handle invalid type value (invalid) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?type=invalid"), HttpStatusCode::client_error_bad_request);

    // Check that can handle invalid type value (uppercase type not accepted) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?type=Task"), HttpStatusCode::client_error_bad_request);

    // Check that a separator-only type value (no actual tokens) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?type=,"), HttpStatusCode::client_error_bad_request);
    handle_response(request("get", "/v1/suites/suiteX/info?type=,,"), HttpStatusCode::client_error_bad_request);

    // Check state=unknown, must return suite (n.b. no recursive)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?state=unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX");
    }

    // Check recursive=1&state=unknown, must return all 3 nodes
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&state=unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
    }

    // Check recursive=1&state=complete, must return empty array as all nodes are in unknown state before begin
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&state=complete"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.empty());
    }

    // Check state=queued,unknown, must consider both valid states (OR)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?state=queued,unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1); // suite is unknown, matches first term
    }

    // Check that can handle invalid state value (uppercase state name) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?state=Active"), HttpStatusCode::client_error_bad_request);

    // Check that can handle invalid state value (invalid state name) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?state=invalid"), HttpStatusCode::client_error_bad_request);

    // Check that a separator-only state value (no actual tokens) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?state=,"), HttpStatusCode::client_error_bad_request);
    handle_response(request("get", "/v1/suites/suiteX/info?state=,,"), HttpStatusCode::client_error_bad_request);

    // Check combined type+state (AND semantics): type=suite AND state=unknown
    //      must return exactly the suite root (1 result, non-recursive)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?type=suite&state=unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX");
    }

    // Check combined type+state: type=task AND state=unknown AND recursive=1
    //      must return only the task (not the suite or family)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&type=task&state=unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f/t");
    }

    // Check combined type+state: type=task AND state=complete AND recursive=1
    //      must return empty (no completed tasks before begin)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&type=task&state=complete"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.empty());
    }

    // Check combined type+state: type=suite,family AND state=unknown AND recursive=1
    //      must return suite + family (2 results), not the task
    {
        auto result =
            handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&type=suite,family&state=unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 2);
        ECF_REQUIRE(content[0]["path"] == "/suiteX");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f");
    }

    // Check combined type+state: type=task AND state=queued AND recursive=1
    //      must return empty before begin (task is unknown, not queued)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&type=task&state=queued"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.empty());
    }

    // Begin the suite
    handle_response(request("put", "/v1/suites/suiteX/status", R"({"action":"begin"})", API_KEY));

    // Check that state_change_time is populated and state is no longer "unknown"
    wait_until([] {
        try {
            auto r       = handle_response(request("get", "/v1/suites/suiteX/info"), HttpStatusCode::success_ok, true);
            auto content = ojson::parse(r.body);
            return content.is_array() && !content[0]["state_change_time"].is_null() &&
                   content[0]["state"].get<std::string>() != "unknown";
        }
        catch (...) {
            return false;
        }
    });

    // Check that can handle non-existent node returns 404
    auto missing_node =
        handle_response(request("get", "/v1/suites/suiteX/nonexistent/info"), HttpStatusCode::client_error_not_found);
    auto missing_node_body = ojson::parse(missing_node.body);
    ECF_CHECK(!missing_node_body.contains("error_code")); // REST-local node lookup

    // Check that filter=[0] returns the first element as an object
    //      n.b. the filter query parameter is a generic functionality, applied to all endpoints
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?filter=[0]"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_object());
        ECF_REQUIRE(content.contains("path"));
        ECF_REQUIRE(content.contains("state"));
        ECF_REQUIRE(content.contains("state_change_time"));

        // The time is written as YYYY-MM-DDTHH:MM:SS, without a time zone; the times of a server are whole seconds.
        // The order requested by sortby=state_change_time compares these texts
        const std::string time = content["state_change_time"].get<std::string>();
        ECF_CHECKM(std::regex_match(time, std::regex(R"(\d{4}-[01]\d-[0-3]\dT[0-2]\d:[0-5]\d:[0-5]\d)")),
                   {"Unexpected format: ", time});
    }

    // Check sortby=+path, must return output in ascending lexicographic order of the path
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=%2Bpath"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
        ECF_REQUIRE(content[0]["path"] == "/suiteX");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f");
        ECF_REQUIRE(content[2]["path"] == "/suiteX/f/t");
    }

    // Check sortby=-path, must return output in descending lexicographic order of the path
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=-path"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f/t");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f");
        ECF_REQUIRE(content[2]["path"] == "/suiteX");
    }

    // Check sortby=path, must return output (by default) in ascending lexicographic order of the path
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=path"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
        ECF_REQUIRE(content[0]["path"] == "/suiteX");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f");
        ECF_REQUIRE(content[2]["path"] == "/suiteX/f/t");
    }

    // Check sortby=state, must return output (by default) in ascending alphabetical order of the state
    //
    // Note: The check verifies only that the order is correct, but not the values themselves because at this
    // point the suite is running and the states change as the suite progresses, so the exact values are not known.
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=state"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
        for (size_t i = 1; i < content.size(); ++i) {
            ECF_REQUIRE(content[i - 1]["state"].get<std::string>() <= content[i]["state"].get<std::string>());
        }
    }

    // Check sortby=-state, must return output in descending alphabetical order of the state
    //
    // Note: The check verifies only that the order is correct, but not the values themselves because at this
    // point the suite is running and the states change as the suite progresses, so the exact values are not known.
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=-state"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
        for (size_t i = 1; i < content.size(); ++i) {
            ECF_REQUIRE(content[i - 1]["state"].get<std::string>() >= content[i]["state"].get<std::string>());
        }
    }

    // Check sortby=state_change_time, must return output in ascending order of the time (nulls first, then ISO
    // strings)
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=state_change_time"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
        for (size_t i = 1; i < content.size(); ++i) {
            const bool a_null = content[i - 1]["state_change_time"].is_null();
            const bool b_null = content[i]["state_change_time"].is_null();
            if (!a_null && !b_null) {
                ECF_REQUIRE(content[i - 1]["state_change_time"].get<std::string>() <=
                            content[i]["state_change_time"].get<std::string>());
            }
            else {
                ECF_REQUIRE(!b_null || a_null); // null must not follow a non-null (null comes first)
            }
        }
    }

    // Check that can handle invalid sortby value → 400
    handle_response(request("get", "/v1/suites/suiteX/info?sortby=invalid_field"),
                    HttpStatusCode::client_error_bad_request);

    // Check count=2, must return only 2 items
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&count=2"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 2);
    }

    // Check count=0, must return empty array
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&count=0"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.empty());
    }

    // Check count=10, must return all 3 items, since N is larger than the result set
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&count=10"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
    }

    // Check that can handle invalid count values (negative values) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?count=-1"), HttpStatusCode::client_error_bad_request);

    // Check that can handle invalid count values (alphanumerical values) → 400
    handle_response(request("get", "/v1/suites/suiteX/info?count=abc1"), HttpStatusCode::client_error_bad_request);

    // Check sortby=-path&count=2, must sort by descending path, and then truncate output to 2
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteX/info?recursive=1&sortby=-path&count=2"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 2);
        ECF_REQUIRE(content[0]["path"] == "/suiteX/f/t");
        ECF_REQUIRE(content[1]["path"] == "/suiteX/f");
    }

    // Check HEAD requests: must return 200 with an empty body on both /info endpoints
    //       HEAD is declared as an allowed method in the OPTIONS handler; cpp-httplib automatically
    //       serves HEAD by running the GET handler and stripping the response body.
    {
        httplib::SSLClient c(API_HOST, api_port());
        c.enable_server_certificate_verification(false);
        c.set_connection_timeout(3);
        c.set_read_timeout(5);
        c.set_write_timeout(5);
        c.set_default_headers(httplib::Headers{{"Content-type", "application/json"}});

        // HEAD /v1/suites/suiteX/info
        auto r1 = c.Head("/v1/suites/suiteX/info");
        ECF_REQUIRE(r1);
        ECF_REQUIRE_EQUAL(r1->status, HttpStatusCode::success_ok);
        ECF_REQUIRE(r1->body.empty());

        // HEAD /v1/suites/info
        auto r2 = c.Head("/v1/suites/info");
        ECF_REQUIRE(r2);
        ECF_REQUIRE_EQUAL(r2->status, HttpStatusCode::success_ok);
        ECF_REQUIRE(r2->body.empty());
    }

    // Clean up
    request("delete", "/v1/suites/suiteX/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/suiteX/definition"); });
}

///
/// @brief Verifies that the info of all suites covers each suite, with its nodes when recursive, and follows the type,
///        state, sortby and count parameters.
///
ECF_TEST_CASE(test_suites_info) {
    // Clean up
    //       |-- suite1
    //       | `-- fa
    //       |   `-- ta
    //       `-- suite2
    //         `-- fb
    //           `-- tb
    request("delete", "/v1/suites/suite1/definition", "", API_KEY);
    request("delete", "/v1/suites/suite2/definition", "", API_KEY);
    wait_until([] {
        return !check_for_path("/v1/suites/suite1/definition") && !check_for_path("/v1/suites/suite2/definition");
    });

    // Create two suites: suite1 (family fa, task ta) and suite2 (family fb, task tb)
    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite suite1\n  family fa\n    task ta\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite suite2\n  family fb\n    task tb\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] {
        return check_for_path("/v1/suites/suite1/definition") && check_for_path("/v1/suites/suite2/definition");
    });

    // Check without recursive, must return both suite roots
    {
        auto result  = handle_response(request("get", "/v1/suites/info"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() >= 2);
        bool has_a = false, has_b = false;
        for (const auto& entry : content) {
            if (entry["path"] == "/suite1") {
                has_a = true;
            }
            if (entry["path"] == "/suite2") {
                has_b = true;
            }
        }
        ECF_REQUIRE(has_a);
        ECF_REQUIRE(has_b);
    }

    // Check with recursive=1: must return suite1 and suite2 (each with 3 nodes)
    {
        auto result  = handle_response(request("get", "/v1/suites/info?recursive=1"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        size_t count_a = 0, count_b = 0;
        for (const auto& entry : content) {
            const auto path = entry["path"].get<std::string>();
            if (path == "/suite1" || path.rfind("/suite1/", 0) == 0) {
                ++count_a;
            }
            if (path == "/suite2" || path.rfind("/suite2/", 0) == 0) {
                ++count_b;
            }
        }
        ECF_REQUIRE(count_a == 3); // suite + family + task
        ECF_REQUIRE(count_b == 3); // suite + family + task
    }

    // Check recursive=1 + type=task, must return 2 tasks, one from each suite
    {
        auto result  = handle_response(request("get", "/v1/suites/info?recursive=1&type=task"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        bool has_ta = false, has_tb = false;
        for (const auto& entry : content) {
            const auto path = entry["path"].get<std::string>();
            if (path == "/suite1/fa/ta") {
                has_ta = true;
                ECF_REQUIRE(entry["state"] == "unknown");
            }
            if (path == "/suite2/fb/tb") {
                has_tb = true;
                ECF_REQUIRE(entry["state"] == "unknown");
            }
        }
        ECF_REQUIRE(has_ta);
        ECF_REQUIRE(has_tb);
    }

    // Check sortby=-path with recursive=1, must return entries in descending path order
    {
        auto result  = handle_response(request("get", "/v1/suites/info?recursive=1&sortby=-path"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() >= 2);
        std::string first = content[0]["path"].get<std::string>();
        std::string last  = content[content.size() - 1]["path"].get<std::string>();
        ECF_REQUIRE(first > last);
    }

    // Check count=3, must truncate the result to exactly 3 entries
    {
        auto result  = handle_response(request("get", "/v1/suites/info?recursive=1&count=3"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 3);
    }

    // Check state=unknown without recursive, must return both suite1 and suite2
    {
        auto result  = handle_response(request("get", "/v1/suites/info?state=unknown"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        bool has_a = false, has_b = false;
        for (const auto& entry : content) {
            if (entry["path"] == "/suite1") {
                has_a = true;
            }
            if (entry["path"] == "/suite2") {
                has_b = true;
            }
        }
        ECF_REQUIRE(has_a);
        ECF_REQUIRE(has_b);
    }

    // Check state=active without recursive, must return an empty array since neither suite is active
    {
        auto result  = handle_response(request("get", "/v1/suites/info?state=active"));
        auto content = ojson::parse(result.body);
        ECF_REQUIRE(content.is_array());
        for (const auto& entry : content) {
            // Neither of our test suites should appear as active
            ECF_REQUIRE(entry["path"] != "/suite1");
            ECF_REQUIRE(entry["path"] != "/suite2");
        }
    }

    // Clean up
    request("delete", "/v1/suites/suite1/definition", "", API_KEY);
    request("delete", "/v1/suites/suite2/definition", "", API_KEY);
    wait_until([] {
        return !check_for_path("/v1/suites/suite1/definition") && !check_for_path("/v1/suites/suite2/definition");
    });
}

///
/// @brief Verifies that recursive suite information includes the task alias, that type=alias selects it alone within
///        the suite, and that it also appears in the filtered result for all suites.
///
ECF_TEST_CASE(test_node_info_aliases) {
    // Aliases are 'special' children of a Task.
    //
    // This test ensures that the traversal of the .../info endpoint reaches aliases, when using 'type=alias' filter

    // Clean up
    request("delete", "/v1/suites/suiteY/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/suiteY/definition"); });

    // Create suite 'suiteY'
    //       `-- suiteY
    //         `-- f
    //           `-- t
    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite suiteY\n  family f\n    task t\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/suiteY/definition"); });

    // Create an alias under the task '/suiteY/f/t' directly on the ecFlow server.
    //     Note: we use ecFlow Python API to create aliases.
    {
        std::string port = ecf::environment::get("ECF_PORT");
        ClientInvoker client("localhost", port);
#if defined(ECF_TEST_HTTP_BACKEND)
        client.enable_http();
#endif
        std::vector<std::string> user_file_contents = {"%comment", "%end", "echo \"alias body\""};
        ECF_REQUIRE_NO_THROW(client.edit_script_submit(
            "/suiteY/f/t", NameValueVec{}, user_file_contents, true /* create_alias */, false /* run */));
    }

    // Wait for the REST server to pick up the newly created alias '/suiteY/f/t/alias0'
    wait_until([] {
        try {
            auto r = handle_response(
                request("get", "/v1/suites/suiteY/info?recursive=1&type=alias"), HttpStatusCode::success_ok, true);
            auto content = ojson::parse(r.body);
            return content.is_array() && !content.empty() && content[0]["path"] == "/suiteY/f/t/alias0";
        }
        catch (...) {
            return false;
        }
    });

    // Check recursive=1, must return 4 nodes, including suite + family + task + alias
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteY/info?recursive=1"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        bool has_alias = false;
        for (const auto& entry : content) {
            if (entry["path"] == "/suiteY/f/t/alias0") {
                has_alias = true;
            }
        }
        ECF_REQUIRE(has_alias);
    }

    // Check recursive=1 + type=alias, must return exactly only the alias
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteY/info?recursive=1&type=alias"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteY/f/t/alias0");
    }

    // Check recursive=1 + type=task,alias, must return both the task and its alias
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteY/info?recursive=1&type=task,alias"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 2);
        bool has_task = false, has_alias = false;
        for (const auto& entry : content) {
            if (entry["path"] == "/suiteY/f/t") {
                has_task = true;
            }
            if (entry["path"] == "/suiteY/f/t/alias0") {
                has_alias = true;
            }
        }
        ECF_REQUIRE(has_task);
        ECF_REQUIRE(has_alias);
    }

    // Check that querying the alias node directly (without recursive) returns the alias itself
    {
        auto result  = handle_response(request("get", "/v1/suites/suiteY/f/t/alias0/info"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        ECF_REQUIRE(content.size() == 1);
        ECF_REQUIRE(content[0]["path"] == "/suiteY/f/t/alias0");
    }

    // Check that aliases are accessible through /v1/suites/info endpoint
    {
        auto result  = handle_response(request("get", "/v1/suites/info?recursive=1&type=alias"));
        auto content = ojson::parse(result.body);

        ECF_REQUIRE(content.is_array());
        bool has_alias = false;
        for (const auto& entry : content) {
            if (entry["path"] == "/suiteY/f/t/alias0") {
                has_alias = true;
            }
        }
        ECF_REQUIRE(has_alias);
    }

    // Clean up
    request("delete", "/v1/suites/suiteY/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/suiteY/definition"); });
}

///
/// @brief Verifies that a valid token is accepted as a bearer token, in the X-API-Key header or as the key parameter,
///        and that expired and revoked tokens are refused.
///
ECF_TEST_CASE(test_token_authentication) {
    handle_response(
        request("post", "/v1/server/attributes", R"({"type":"variable","name":"xfoo","value":"xbar"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] { return check_for_element("/v1/server/attributes?filter=variables", "value", "xfoo", "xbar"); });

    handle_response(request("put",
                            "/v1/server/attributes",
                            R"({"type":"variable","name":"xfoo","value":"xbaz"})",
                            "",
                            {{"X-API-Key", API_KEY}}));
    wait_until([] { return check_for_element("/v1/server/attributes?filter=variables", "value", "xfoo", "xbaz"); });

    handle_response(
        request("delete", "/v1/server/attributes?key=" + API_KEY, R"({"type":"variable","name":"xfoo"})", ""),
        HttpStatusCode::success_no_content);
    wait_until(
        [] { return false == check_for_element("/v1/server/attributes?filter=variables", "value", "xfoo", "xbaz"); });

    handle_response(
        request("post", "/v1/server/attributes", R"({"type":"variable","name":"xfoo","value":"xbar"})", API_KEY_pbkdf2),
        HttpStatusCode::success_created);
    wait_until([] { return check_for_element("/v1/server/attributes?filter=variables", "value", "xfoo", "xbar"); });

    handle_response(
        request(
            "post", "/v1/server/attributes", R"({"type":"variable","name":"xfoo","value":"xbar"})", API_KEY_expired),
        HttpStatusCode::client_error_unauthorized);

    handle_response(
        request(
            "post", "/v1/server/attributes", R"({"type":"variable","name":"xfoo","value":"xbar"})", API_KEY_revoked),
        HttpStatusCode::client_error_unauthorized);
}

///
/// @brief Verifies that a family can be added to an existing suite by updating the definition of the suite.
///
ECF_TEST_CASE(test_family_add, *ecf::test::depends_on("S_Http/T_ApiV1/test_suite")) {
    handle_response(
        request("put", "/v1/suites/test/definition", R"({"definition": "family dynamic\nendfamily"})", API_KEY));
    wait_until([] { return check_for_path("/v1/suites/test/dynamic/definition"); });
}

// REPEAT

///
/// @brief Verifies that a repeat can be changed through the REST API with options or a plain value, and that a refused
///        change leaves it unchanged.
///
ECF_TEST_CASE(test_repeat, *ecf::test::depends_on("S_Http/T_ApiV1/test_suite")) {
    handle_response(request("put",
                            "/v1/suites/test/definition",
                            R"({"definition": "family repeating\n  repeat integer N 0 10\nendfamily"})",
                            API_KEY));
    wait_until([] { return check_for_path("/v1/suites/test/repeating/definition"); });

    auto repeat_is = [](int end, int step, int value) {
        try {
            auto r = handle_response(
                request("get", "/v1/suites/test/repeating/attributes"), HttpStatusCode::success_ok, true);
            auto repeat = ojson::parse(r.body)["repeat"];
            return repeat["end"] == end && repeat["step"] == step && repeat["value"] == value;
        }
        catch (...) {
            return false;
        }
    };

    // The value of the attribute holds the options, as given to --alter change repeat
    handle_response(request("put",
                            "/v1/suites/test/repeating/attributes",
                            R"({"type":"repeat","value":"--end 20 --step 2 --current 4"})",
                            API_KEY));
    ECF_CHECK(wait_until([&] { return repeat_is(20, 2, 4); }));

    // ... or a plain value
    handle_response(
        request("put", "/v1/suites/test/repeating/attributes", R"({"type":"repeat","value":"6"})", API_KEY));
    ECF_CHECK(wait_until([&] { return repeat_is(20, 2, 6); }));

    // A refused change leaves the Repeat unchanged
    auto refused =
        request("put", "/v1/suites/test/repeating/attributes", R"({"type":"repeat","value":"--step 0"})", API_KEY);
    ECF_REQUIRE(refused);
    ECF_CHECK_GE(refused->status, 400);
    ECF_CHECK(repeat_is(20, 2, 6));
}

// STATUS

///
/// @brief Verifies that the status actions abort, complete, requeue, suspend, defstatus, archive and restore take
///        effect on a family.
///
ECF_TEST_CASE(test_status, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    const std::map<std::string, std::string> statuses{
        {"abort", "aborted"}, {"complete", "complete"}, {"requeue", "queued"}, {"suspend", "suspended"}};

    for (const auto& status : statuses) {
        ojson j = {{"action", status.first}};
        handle_response(request("put", "/v1/suites/test/dynamic/status", j.dump(), API_KEY));

        wait_until(
            [&] { return check_for_element("/v1/suites/test/dynamic/status?filter=status", "", "", status.second); });
    }

    handle_response(request(
        "put", "/v1/suites/test/dynamic/status", R"({"action":"defstatus","defstatus_value":"complete"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/status?filter=default_status", "", "", "complete"); });

    handle_response(request("put", "/v1/suites/test/a/status", R"({"action":"archive"})", API_KEY));
    wait_until([] { return false == check_for_path("/v1/suites/test/a/a/definition"); });

    handle_response(request("put", "/v1/suites/test/a/status", R"({"action":"restore"})", API_KEY));
    wait_until([] { return check_for_path("/v1/suites/test/a/a/definition"); });
}

// VARIABLE

///
/// @brief Verifies that a variable of a family can be created, updated and deleted through the REST API.
///
ECF_TEST_CASE(test_variable, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request(
            "post", "/v1/suites/test/dynamic/attributes", R"({"type":"variable","name":"foo","value":"bar"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=variables", "value", "foo", "bar"); });

    handle_response(request(
        "put", "/v1/suites/test/dynamic/attributes", R"({"type":"variable","name":"foo","value":"baz"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=variables", "value", "foo", "baz"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"variable","name":"foo"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=variables", "value", "foo", "baz");
    });
}

// METER

///
/// @brief Verifies that a meter of a family can be created, updated and deleted through the REST API.
///
ECF_TEST_CASE(test_meter, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(request("post",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"meter","name":"foo","value":"10","min":"0","max":"20"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=meters", "value", "foo", "10"); });

    handle_response(
        request("put", "/v1/suites/test/dynamic/attributes", R"({"type":"meter","name":"foo","value":"15"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=meters", "value", "foo", "15"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"meter","name":"foo"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=meters", "value", "foo", "15");
    });
}

// LIMIT

///
/// @brief Verifies that a limit of a family can be created, updated and deleted through the REST API.
///
ECF_TEST_CASE(test_limit, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"limit","name":"foo","value":"0"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=limits", "value", "foo", "0"); });

    handle_response(
        request("put", "/v1/suites/test/dynamic/attributes", R"({"type":"limit","name":"foo","value":"6"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=limits", "value", "foo", "6"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"limit","name":"foo"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=limits", "value", "foo", "6");
    });
}

// EVENT

///
/// @brief Verifies that an event of a family can be created as set, cleared with a boolean value, and deleted through
///        the REST API.
///
ECF_TEST_CASE(test_event, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request(
            "post", "/v1/suites/test/dynamic/attributes", R"({"type":"event","name":"foo","value":"set"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=events", "value", "foo", "true"); });

    handle_response(request(
        "put", "/v1/suites/test/dynamic/attributes", R"({"type":"event","name":"foo","value":false})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=events", "value", "foo", "false"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"event","name":"foo"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=events", "value", "foo", "false");
    });
}

// LABEL

///
/// @brief Verifies that a label of a family can be created, updated and deleted through the REST API.
///
ECF_TEST_CASE(test_label, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request(
            "post", "/v1/suites/test/dynamic/attributes", R"({"type":"label","name":"foo","value":"bar"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=labels", "value", "foo", "bar"); });

    handle_response(request(
        "put", "/v1/suites/test/dynamic/attributes", R"({"type":"label","name":"foo","value":"baz"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=labels", "value", "foo", "baz"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"label","name":"foo"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=labels", "value", "foo", "baz");
    });
}

// TIME

///
/// @brief Verifies that a relative time attribute of a family can be created, replaced given its old value, and deleted
///        through the REST API.
///
ECF_TEST_CASE(test_time, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"time","value":"+00:20"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=times", "value", "", "+00:20"); });

    handle_response(request("put",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"time","old_value":"+00:20","value":"+00:25"})",
                            API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=times", "value", "", "+00:25"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"time","value":"+00:25"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=times", "value", "", "+00:25");
    });
}

// DAY

///
/// @brief Verifies that a day attribute of a family can be created, replaced given its old value, and deleted through
///        the REST API.
///
ECF_TEST_CASE(test_day, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"day","value":"monday"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=days", "value", "", "monday"); });

    handle_response(request("put",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"day","old_value":"monday","value":"tuesday"})",
                            API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=days", "value", "", "tuesday"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"day","value":"tuesday"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=days", "value", "", "tuesday");
    });
}

// DATE

///
/// @brief Verifies that a date attribute with wildcards can be created, replaced given its old value, and deleted
///        through the REST API.
///
ECF_TEST_CASE(test_date, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"date","value":"1.*.*"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=dates", "value", "", "1.*.*"); });

    handle_response(request("put",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"date","old_value":"1.*.*","value":"2.*.*"})",
                            API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=dates", "value", "", "2.*.*"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"date","value":"2.*.*"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=dates", "value", "", "2.*.*");
    });
}

// TODAY

///
/// @brief Verifies that a today attribute can be created, replaced by a time series given its old value, and deleted
///        through the REST API.
///
ECF_TEST_CASE(test_today, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"today","value":"03:00"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=todays", "value", "", "03:00"); });

    handle_response(request("put",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"today","old_value":"03:00","value":"03:00 05:00 01:00"})",
                            API_KEY));
    wait_until([] {
        return check_for_element("/v1/suites/test/dynamic/attributes?filter=todays", "value", "", "03:00 05:00 01:00");
    });

    handle_response(
        request(
            "delete", "/v1/suites/test/dynamic/attributes", R"({"type":"today","value":"03:00 05:00 01:00"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false ==
               check_for_element("/v1/suites/test/dynamic/attributes?filter=todays", "value", "", "03:00 05:00 01:00");
    });
}

// CRON

///
/// @brief Verifies that a cron attribute with week days can be created, replaced given its old value, and deleted
///        through the REST API.
///
ECF_TEST_CASE(test_cron, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"cron","value":"-w 0,1 10:00"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element("/v1/suites/test/dynamic/attributes?filter=crons", "value", "", "-w 0,1 10:00");
    });

    handle_response(request("put",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"cron","old_value":"-w 0,1 10:00","value":"23:00"})",
                            API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=crons", "value", "", "23:00"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"cron","value":"23:00"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=crons", "value", "", "23:00");
    });
}

// LATE

///
/// @brief Verifies that a late attribute can be created with all its options, replaced by one with fewer options, and
///        deleted through the REST API.
///
ECF_TEST_CASE(test_late, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(request("post",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"late","value":"-s +00:01 -a 14:30 -c +00:01"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element(
            "/v1/suites/test/dynamic/attributes?filter=late", "value", "", "-s +00:01 -a 14:30 -c +00:01");
    });

    handle_response(request("put",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"late","old_value":"-s +00:01 -a 14:30 -c +00:01","value":"-c +00:01"})",
                            API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=late", "value", "", "-c +00:01"); });

    handle_response(
        request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"late","value":"-c +00:01"})", API_KEY),
        HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=late", "value", "", "-c +00:01");
    });
}

// COMPLETE

///
/// @brief Verifies that a complete expression can be created and replaced through the REST API, and that the request to
///        delete it is accepted.
///
ECF_TEST_CASE(test_complete, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(request("post",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"complete","value":"/test/a eq complete"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element(
            "/v1/suites/test/dynamic/attributes?filter=complete", "value", "", "/test/a eq complete");
    });

    handle_response(request(
        "put", "/v1/suites/test/dynamic/attributes", R"({"type":"complete","value":"/test/a eq active"})", API_KEY));
    wait_until([] {
        return check_for_element(
            "/v1/suites/test/dynamic/attributes?filter=complete", "value", "", "/test/a eq active");
    });

    handle_response(request("delete",
                            "/v1/suites/test/dynamic/attributes",
                            R"({"type":"complete","value":"/test/a eq active"})",
                            API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=complete", "value", "", "");
    });
}

// AUTOCANCEL

///
/// @brief Verifies that an autocancel attribute can be created with a relative time, updated to a number of days, and
///        deleted through the REST API.
///
ECF_TEST_CASE(test_autocancel, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"autocancel","value":"+01:00"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element("/v1/suites/test/dynamic/attributes?filter=autocancel", "value", "", "+01:00");
    });

    //
    // The following update of the autocancel must never actually trigger the node cancellation (i.e. node removal).
    //
    // At this point of the test, /test/dynamic is COMPLETE and the server will remove the node as soon as the
    // auto-cancel attribute is "free". The value set on creation is 1 hour. The following update makes the
    // cancellation happen in 1 day (in terms of testing timeframe, this will never actually happen), and this is
    // important as it ensures the explicit delete test to succeed. Otherwise, the node would be automatically removed,
    // and the following tests would consequently fail.
    //
    handle_response(
        request("put", "/v1/suites/test/dynamic/attributes", R"({"type":"autocancel","value":"1"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=autocancel", "value", "", "1"); });

    handle_response(request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"autocancel"})", API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=autocancel", "value", "", "1");
    });
}

// AUTOARCHIVE

///
/// @brief Verifies that an autoarchive attribute can be created and updated through the REST API, and that the request
///        to delete it is accepted.
///
ECF_TEST_CASE(test_autoarchive, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"autoarchive","value":"+01:00"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element("/v1/suites/test/dynamic/attributes?filter=autoarchive", "value", "", "+01:00");
    });

    handle_response(
        request("put", "/v1/suites/test/dynamic/attributes", R"({"type":"autoarchive","value":"0"})", API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/dynamic/attributes?filter=autoarchive", "value", "", "0"); });

    handle_response(request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"autoarchive"})", API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until([] {
        return false == check_for_element("/v1/suites/test/dynamic/attributes?filter=autoarchive", "value", "", "");
    });
}

// AUTORESTORE

///
/// @brief Verifies that an autorestore attribute can be created, updated with another path, and deleted through the
///        REST API.
///
ECF_TEST_CASE(test_autorestore, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    handle_response(
        request("post", "/v1/suites/test/dynamic/attributes", R"({"type":"autorestore","value":"/test/a"})", API_KEY),
        HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element("/v1/suites/test/dynamic/attributes?filter=autorestore", "value", "", "/test/a");
    });

    handle_response(
        request("put", "/v1/suites/test/dynamic/attributes", R"({"type":"autorestore","value":"/test"})", API_KEY));
    wait_until([] {
        return check_for_element("/v1/suites/test/dynamic/attributes?filter=autorestore", "value", "", "/test");
    });

    handle_response(request("delete", "/v1/suites/test/dynamic/attributes", R"({"type":"autorestore"})", API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until([] {
        return false ==
               check_for_element("/v1/suites/test/dynamic/attributes?filter=autorestore", "value", "", "/test");
    });
}

// AVISO

///
/// @brief Verifies that an Aviso attribute of a task can be created, updated with another listener and the repeat
///        option, and deleted through the REST API.
///
ECF_TEST_CASE(test_aviso, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    // An Aviso attribute is only allowed on a task
    handle_response(request(
        "put", "/v1/suites/test/definition", R"({"definition": "family aviso\n  task t\nendfamily"})", API_KEY));
    wait_until([] { return check_for_path("/v1/suites/test/aviso/t/definition"); });

    handle_response(request("post",
                            "/v1/suites/test/aviso/t/attributes",
                            R"({"type":"aviso","name":"A","value":"--listener '{ \"event\": \"mars\" }'"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] {
        return check_for_element(
            "/v1/suites/test/aviso/t/attributes?filter=avisos", "listener", "A", R"('{ "event": "mars" }')");
    });

    // The update names the attribute, and replaces its configuration
    handle_response(request("put",
                            "/v1/suites/test/aviso/t/attributes",
                            R"({"type":"aviso","name":"A","value":"--listener '{ \"event\": \"dissemination\" }'"})",
                            API_KEY));
    wait_until([] {
        return check_for_element(
            "/v1/suites/test/aviso/t/attributes?filter=avisos", "listener", "A", R"('{ "event": "dissemination" }')");
    });
    ECF_CHECK(check_for_element("/v1/suites/test/aviso/t/attributes?filter=avisos", "repeat", "A", "false"));

    handle_response(
        request("put",
                "/v1/suites/test/aviso/t/attributes",
                R"({"type":"aviso","name":"A","value":"--listener '{ \"event\": \"dissemination\" }' --repeat"})",
                API_KEY));
    wait_until(
        [] { return check_for_element("/v1/suites/test/aviso/t/attributes?filter=avisos", "repeat", "A", "true"); });

    handle_response(request("delete", "/v1/suites/test/aviso/t/attributes", R"({"type":"aviso","name":"A"})", API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until(
        [] { return false == check_for_element("/v1/suites/test/aviso/t/attributes?filter=avisos", "name", "", "A"); });
}

// OUTPUT

///
/// @brief Verifies that a request for the output of a task without an output file gives 404 Not Found with the
///        FILE_UNAVAILABLE error code.
///
ECF_TEST_CASE(test_output, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    auto response =
        handle_response(request("get", "/v1/suites/test/a/a/output"), HttpStatusCode::client_error_not_found);
    auto body = ojson::parse(response.body);
    ECF_REQUIRE(body.contains("error_code"));
    ECF_CHECK_EQUAL(body["error_code"].get<int>(), static_cast<int>(ecf::ErrorCode::FILE_UNAVAILABLE));
    ECF_CHECK_EQUAL(body["code"].get<int>(), 404);
}

///
/// @brief Verifies that the output of a task is returned with empty kill and status outputs, and no error code, when
///        only the job output exists.
///
ECF_TEST_CASE(test_output_keeps_optional_kill_and_status, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    auto jobout = fs::path(ecf::environment::get("ECF_HOME")) / "rest_optional.jobout";
    std::ofstream(jobout) << "job output\n";
    ojson variable = {{"type", "variable"}, {"name", "ECF_JOBOUT"}, {"value", jobout.string()}};
    handle_response(request("post", "/v1/suites/test/a/a/attributes", variable.dump(), API_KEY),
                    HttpStatusCode::success_created);

    auto response = handle_response(request("get", "/v1/suites/test/a/a/output"));
    auto body     = ojson::parse(response.body);
    ECF_CHECK(body["job_output"].get<std::string>().find("job output") != std::string::npos);
    ECF_CHECK_EQUAL(body["kill_output"].get<std::string>(), "");
    ECF_CHECK_EQUAL(body["status_output"].get<std::string>(), "");
    ECF_CHECK(!body.contains("error_code"));

    handle_response(
        request("delete", "/v1/suites/test/a/a/attributes", R"({"type":"variable","name":"ECF_JOBOUT"})", API_KEY),
        HttpStatusCode::success_no_content);
    fs::remove(jobout);
}

// SCRIPT

///
/// @brief Verifies that a request for a missing script or an unknown task gives 404 Not Found, with an error code only
///        when the ecFlow server refuses it.
///
ECF_TEST_CASE(test_script, *ecf::test::depends_on("S_Http/T_ApiV1/test_family_add")) {
    auto response =
        handle_response(request("get", "/v1/suites/test/a/a/script"), HttpStatusCode::client_error_not_found);
    auto body = ojson::parse(response.body);
    ECF_REQUIRE(body.contains("error_code"));
    ECF_CHECK_EQUAL(body["error_code"].get<int>(), static_cast<int>(ecf::ErrorCode::FILE_UNAVAILABLE));

    auto unknown =
        handle_response(request("get", "/v1/suites/test/no-such-task/script"), HttpStatusCode::client_error_not_found);
    auto unknown_body = ojson::parse(unknown.body);
    ECF_CHECK(!unknown_body.contains("error_code")); // rejected by the REST router, not the ecFlow server

    auto missing_node =
        handle_response(request("get", "/v1/suites/test/nosuchtask/script"), HttpStatusCode::client_error_not_found);
    auto missing_node_body = ojson::parse(missing_node.body);
    ECF_REQUIRE(missing_node_body.contains("error_code"));
    ECF_CHECK_EQUAL(missing_node_body["error_code"].get<int>(), static_cast<int>(ecf::ErrorCode::UNCLASSIFIED));
}

// DELETE FAMILY

///
/// @brief Verifies that deleting a family preserves its suite, that the suite can then be deleted, and that deleting it
///        again returns HTTP 404 with an error code.
///
ECF_TEST_CASE(test_suite_family_delete, *ecf::test::depends_on("S_Http/T_ApiV1/test_autorestore")) {
    handle_response(request("delete", "/v1/suites/test/dynamic/definition", "", API_KEY),
                    HttpStatusCode::success_no_content);
    wait_until([] { return false == check_for_path("/v1/suites/test/dynamic/definition"); });
    wait_until([] { return check_for_path("/v1/suites/test/definition"); });

    handle_response(request("delete", "/v1/suites/test/definition", "", API_KEY), HttpStatusCode::success_no_content);
    wait_until([] { return false == check_for_path("/v1/suites/test/definition"); });
    auto missing      = handle_response(request("delete", "/v1/suites/test/definition", "", API_KEY),
                                   HttpStatusCode::client_error_not_found);
    auto missing_body = ojson::parse(missing.body);
    ECF_REQUIRE(missing_body.contains("error_code"));
    ECF_CHECK_EQUAL(missing_body["error_code"].get<int>(), static_cast<int>(ecf::ErrorCode::UNCLASSIFIED));
}

///
/// @brief Verifies that persona_from_reply converts the reply of the server to JSON, with null for absent values, and
///        refuses any other text as a bad gateway.
///
ECF_TEST_CASE(test_persona_from_reply) {
    // <n/a> is an absent value
    auto j = ecf::persona_from_reply("/s/f/t", "persona=<n/a>\neffective=alice\norigin=/s");
    ECF_CHECK_EQUAL(j.at("path").get<std::string>(), "/s/f/t");
    ECF_CHECK(j.at("persona").is_null());
    ECF_CHECK_EQUAL(j.at("effective_persona").get<std::string>(), "alice");
    ECF_CHECK_EQUAL(j.at("effective_persona_origin").get<std::string>(), "/s");

    j = ecf::persona_from_reply("/s", "persona=bob\neffective=bob\norigin=/s\n");
    ECF_CHECK_EQUAL(j.at("persona").get<std::string>(), "bob");
    j = ecf::persona_from_reply("/s", "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");
    ECF_CHECK(j.at("persona").is_null() && j.at("effective_persona").is_null() &&
              j.at("effective_persona_origin").is_null());

    // Anything else is not a reply to a read: refused, rather than reported as absent values
    for (const auto* reply : {"",
                              "persona=<n/a>\neffective=alice",
                              "persona=<n/a>\norigin=/s",
                              "effective=alice\norigin=/s",
                              "persona=<n/a>\neffective=alice\norigin=/s\nsurprise=1",
                              "persona=<n/a>\neffective=alice\n\norigin=/s",
                              "persona=<n/a>\neffective=alice\norigin=/s\norigin=/t",
                              "persona=<n/a>\neffective=alice\norigin=/s\nno separator",
                              "owner=<n/a>\neffective=alice\norigin=/s"}) {
        // A failure of the server behind the API, not of the request: 502
        ECF_CHECK_EXCEPTION(ecf::persona_from_reply("/s", reply),
                            ecf::http::HttpServerException,
                            [](const ecf::http::HttpServerException& e) {
                                return e.code() == HttpStatusCode::server_error_bad_gateway &&
                                       std::string(e.what()).find("Unexpected reply") != std::string::npos;
                            });
    }
}

///
/// @brief Verifies that persona_after_change reads the persona after a change, passes on a refused change, and reports
///        a failed read back as a bad gateway.
///
ECF_TEST_CASE(test_persona_after_change) {
    std::vector<std::string> calls;
    auto change = [&] { calls.emplace_back("change"); };
    auto read   = [&] {
        calls.emplace_back("read");
        return std::string("persona=bob\neffective=bob\norigin=/s");
    };

    // The change, then the read: its reply answers
    auto j = ecf::persona_after_change("/s", "update", change, read);
    ECF_CHECK(calls == (std::vector<std::string>{"change", "read"}));
    ECF_CHECK_EQUAL(j.at("persona").get<std::string>(), "bob");

    // A refused change is reported as it is, without a read
    calls.clear();
    ECF_CHECK_EXCEPTION(
        ecf::persona_after_change(
            "/s", "create", [] { throw std::runtime_error("the node already has a Persona"); }, read),
        std::runtime_error,
        [](const std::runtime_error& e) { return std::string(e.what()) == "the node already has a Persona"; });
    ECF_CHECK(calls.empty());

    // An applied change whose read back fails: 502, saying that the change was applied, with the reason
    calls.clear();
    ECF_CHECK_EXCEPTION(
        ecf::persona_after_change(
            "/s", "remove", change, []() -> std::string { throw std::runtime_error("connection lost"); }),
        ecf::http::HttpServerException,
        [](const ecf::http::HttpServerException& e) {
            const std::string what = e.what();
            return e.code() == HttpStatusCode::server_error_bad_gateway &&
                   what.find("'/s' was changed (remove)") != std::string::npos &&
                   what.find("connection lost") != std::string::npos;
        });
    ECF_CHECK(calls == (std::vector<std::string>{"change"}));

    // An applied change whose read back replies unexpectedly: likewise
    ECF_CHECK_EXCEPTION(ecf::persona_after_change("/s", "create", change, [] { return std::string("surprise"); }),
                        ecf::http::HttpServerException,
                        [](const ecf::http::HttpServerException& e) {
                            const std::string what = e.what();
                            return e.code() == HttpStatusCode::server_error_bad_gateway &&
                                   what.find("'/s' was changed (create)") != std::string::npos &&
                                   what.find("Unexpected reply") != std::string::npos;
                        });
}

///
/// @brief Verifies that a persona can be read, created, updated and removed through its own route, that invalid
///        requests change nothing, and that the full tree shows it.
///
ECF_TEST_CASE(test_persona) {
    request("delete", "/v1/suites/personas/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/personas/definition"); });
    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite personas\n  family f\n    task t\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/personas/f/t/definition"); });

    auto read = [](const std::string& path, const httplib::Headers& headers = {}) {
        return ojson::parse(handle_response(request("get", "/v1/suites" + path + "/persona", "", "", headers),
                                            HttpStatusCode::success_ok,
                                            true)
                                .body);
    };
    auto persona = [](const std::string& path, const ojson& own, const ojson& effective, const ojson& origin) {
        return ojson{
            {"path", path}, {"persona", own}, {"effective_persona", effective}, {"effective_persona_origin", origin}};
    };
    // Reads come from the definitions held by the API, which follow the server shortly after a change
    auto eventually = [&read](const std::string& path, const ojson& expected) {
        wait_until([&] { return read(path) == expected; });
    };

    // Read, without authentication, and with a token
    for (const auto& headers : {httplib::Headers{}, httplib::Headers{{"X-API-Key", API_KEY}}}) {
        ECF_CHECK_EQUAL(read("/personas/f/t", headers), persona("/personas/f/t", nullptr, nullptr, nullptr));
    }

    // Create, update and remove, each answered with the Persona as the server reads it after the change
    auto created = handle_response(request("post", "/v1/suites/personas/persona", R"({"persona":"alice"})", API_KEY),
                                   HttpStatusCode::success_created);
    ECF_CHECK_EQUAL(ojson::parse(created.body), persona("/personas", "alice", "alice", "/personas"));
    ECF_CHECK_EQUAL(created.get_header_value("Location"), "/v1/suites/personas/persona");
    eventually("/personas/f/t", persona("/personas/f/t", nullptr, "alice", "/personas"));

    handle_response(request("post", "/v1/suites/personas/f/t/persona", R"({"persona":"bob"})", API_KEY),
                    HttpStatusCode::success_created);
    auto updated =
        handle_response(request("put", "/v1/suites/personas/f/t/persona", R"({"persona":"carol"})", API_KEY));
    ECF_CHECK_EQUAL(ojson::parse(updated.body), persona("/personas/f/t", "carol", "carol", "/personas/f/t"));
    eventually("/personas/f/t", persona("/personas/f/t", "carol", "carol", "/personas/f/t"));

    auto removed = handle_response(request("delete", "/v1/suites/personas/f/t/persona", "", API_KEY));
    ECF_CHECK_EQUAL(ojson::parse(removed.body), persona("/personas/f/t", nullptr, "alice", "/personas"));
    eventually("/personas/f/t", persona("/personas/f/t", nullptr, "alice", "/personas"));

    // Refusals, each with its reason, which change nothing on the server
    auto refused = [](const std::string& method,
                      const std::string& path,
                      const std::string& payload,
                      HttpStatusCode code,
                      const std::string& reason) {
        ECF_REQUIRE(!reason.empty());
        auto response      = handle_response(request(method, "/v1/suites" + path + "/persona", payload, API_KEY), code);
        const auto message = ojson::parse(response.body).at("message").get<std::string>();
        ECF_CHECKM(message.find(reason) != std::string::npos,
                   {method, " ", path, ": expected '", reason, "' in '", message, "'"});
    };
    // The Persona as the server itself reads it, not as the definitions held by the API show it
    auto on_server = [](const std::string& path) {
        ClientInvoker client("localhost", ecf::environment::get("ECF_PORT"));
#if defined(ECF_TEST_HTTP_BACKEND)
        client.enable_http();
#endif
        client.persona("read", path);
        return ecf::persona_from_reply(path, client.server_reply().get_string());
    };
    refused(
        "post", "/personas", R"({"persona":"bob"})", HttpStatusCode::client_error_conflict, "already has a Persona");
    refused("put", "/personas/f", R"({"persona":"bob"})", HttpStatusCode::client_error_not_found, "has no Persona");
    refused("delete", "/personas/f", "", HttpStatusCode::client_error_not_found, "has no Persona");
    refused("post",
            "/personas/f",
            R"({"persona":"not a user"})",
            HttpStatusCode::client_error_bad_request,
            "Invalid Persona");
    // A name quoting the rejection of credentials is still an invalid Persona, not a rejection of the request's
    // credentials
    refused("post",
            "/personas/f",
            R"({"persona":"Authentication (user) failed"})",
            HttpStatusCode::client_error_bad_request,
            "Invalid Persona");
    refused("post",
            "/personas/f",
            R"({"persona":"authentication failed for ECF_CUSTOM_PASSWD | ECF_PASSWD"})",
            HttpStatusCode::client_error_bad_request,
            "Invalid Persona");
    refused("post", "/personas/f", R"({"user":"bob"})", HttpStatusCode::client_error_bad_request, "persona");
    // Only a string names a Persona: null, true or a number, converted to text, would be valid names
    for (const auto* value : {"null", "true", "false", "7", R"(["bob"])", R"({"user":"bob"})"}) {
        const std::string payload = std::string(R"({"persona":)") + value + "}";
        refused("post", "/personas/f", payload, HttpStatusCode::client_error_bad_request, "must be a string");
        refused("put", "/personas", payload, HttpStatusCode::client_error_bad_request, "must be a string");
    }
    refused("post", "/personas/f", "not json", HttpStatusCode::client_error_bad_request, "parse error");
    // Unknown nodes, for each operation: the cached read, and the changes refused by the server
    refused("get", "/personas/no/such/node", "", HttpStatusCode::client_error_not_found, "/personas/no/such/node");
    for (const auto* method : {"post", "put"}) {
        refused(method,
                "/personas/no/such/node",
                R"({"persona":"bob"})",
                HttpStatusCode::client_error_not_found,
                "/personas/no/such/node");
    }
    refused("delete", "/personas/no/such/node", "", HttpStatusCode::client_error_not_found, "/personas/no/such/node");
    // An alias holds no Persona: its read refused, as by the server; its attributes show the Persona of its task
    {
        ClientInvoker client("localhost", ecf::environment::get("ECF_PORT"));
#if defined(ECF_TEST_HTTP_BACKEND)
        client.enable_http();
#endif
        std::vector<std::string> body = {"%comment", "%end", "echo alias"};
        ECF_REQUIRE_NO_THROW(client.edit_script_submit("/personas/f/t", NameValueVec{}, body, true, false));
    }
    wait_until([] { return check_for_path("/v1/suites/personas/f/t/alias0/attributes"); });
    refused("get", "/personas/f/t/alias0", "", HttpStatusCode::client_error_bad_request, "names an alias");
    auto alias = ojson::parse(handle_response(request("get", "/v1/suites/personas/f/t/alias0/attributes")).body);
    ECF_CHECK_EQUAL(alias.at("effective_persona"), "alice");
    ECF_CHECK_EQUAL(alias.at("effective_persona_origin"), "/personas");
    ECF_CHECK_EQUAL(on_server("/personas/f"), persona("/personas/f", nullptr, "alice", "/personas"));
    ECF_CHECK_EQUAL(on_server("/personas"), persona("/personas", "alice", "alice", "/personas"));
    ECF_CHECK_EQUAL(on_server("/personas/f/t"), persona("/personas/f/t", nullptr, "alice", "/personas"));

    // Changes require authentication
    for (const auto* method : {"post", "put", "delete"}) {
        handle_response(request(method, "/v1/suites/personas/persona", R"({"persona":"bob"})"),
                        HttpStatusCode::client_error_unauthorized);
    }
    ECF_CHECK_EQUAL(on_server("/personas"), persona("/personas", "alice", "alice", "/personas"));

    // The generic attribute routes refuse the Persona, pointing to its own route, given a payload otherwise complete
    for (const auto* method : {"post", "put", "delete"}) {
        auto response      = handle_response(request(method,
                                                "/v1/suites/personas/attributes",
                                                R"({"type":"persona","name":"persona","value":"bob"})",
                                                API_KEY),
                                        HttpStatusCode::client_error_bad_request);
        const auto message = ojson::parse(response.body).at("message").get<std::string>();
        ECF_CHECKM(message.find("not an attribute of this route: use /v1/suites/<path>/persona") != std::string::npos,
                   {method, ": ", message});
    }
    ECF_CHECK_EQUAL(on_server("/personas"), persona("/personas", "alice", "alice", "/personas"));

    // The Persona in the attributes and in the tree, as the route reads it
    auto attributes = ojson::parse(handle_response(request("get", "/v1/suites/personas/f/t/attributes")).body);
    for (const auto* key : {"persona", "effective_persona", "effective_persona_origin"}) {
        ECF_REQUIREM(attributes.contains(key), {"the attributes have no ", key, ": ", attributes.dump()});
        ECF_CHECK_EQUAL(attributes.at(key), read("/personas/f/t").at(key));
    }
    auto tree   = ojson::parse(handle_response(request("get", "/v1/suites/personas/tree?content=full")).body);
    auto suite  = tree.at("personas");
    auto family = suite.at("children").at("f");
    auto task   = family.at("children").at("t");
    for (const auto& [path, node] : std::initializer_list<std::pair<const char*, ojson*>>{
             {"/personas", &suite}, {"/personas/f", &family}, {"/personas/f/t", &task}}) {
        auto expected = read(path);
        for (const auto* key : {"persona", "effective_persona", "effective_persona_origin"}) {
            ECF_REQUIREM(node->contains(key), {path, " has no ", key, ": ", node->dump()});
            ECF_CHECKM(node->at(key) == expected.at(key), {path, " ", key, ": ", node->at(key).dump()});
        }
    }
    ECF_CHECK_EQUAL(suite.at("persona").get<std::string>(), "alice");
    // The compact tree, of the names of the nodes only, is unchanged: no Persona
    auto compact = handle_response(request("get", "/v1/suites/personas/tree")).body;
    ECF_CHECKM(compact.find("persona\"") == std::string::npos, compact);
    ECF_CHECKM(ojson::parse(compact).at("personas").contains("f"), compact);

    request("delete", "/v1/suites/personas/definition", "", API_KEY);
}

///
/// @brief Verifies that a persona request reaches the server as the service account when made with a token, and as the
///        given user when made with basic credentials.
///
ECF_TEST_CASE(test_persona_requested_with_a_token_reaches_the_server_as_the_service_account) {
    // The account the REST service uses for a request made with a token: ECF_USER, with ECF_PASS, else its own
    const auto user     = ecf::environment::fetch(ecf::environment::ECF_USER);
    const auto password = ecf::environment::fetch(ecf::environment::ECF_PASS);
    std::string service = user && password ? user.value() : std::string{};
    if (service.empty()) {
        const auto* account = ::getpwuid(::geteuid());
        ECF_REQUIRE(account != nullptr);
        service = account->pw_name;
    }

    request("delete", "/v1/suites/requester/definition", "", API_KEY);
    wait_until([] { return false == check_for_path("/v1/suites/requester/definition"); });
    handle_response(request("post", "/v1/suites", R"({"definition" : "suite requester\n  task t\nendsuite"})", API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/requester/t/definition"); });

    // With a token: sent as the service account
    handle_response(request("post", "/v1/suites/requester/persona", R"({"persona":"alice"})", API_KEY),
                    HttpStatusCode::success_created);

    // With the credentials of a user, by contrast: sent as that user, whom the test server does not know, so that the
    // server rejects the credentials and the REST service answers 401 Unauthorized
    const httplib::Headers basic = {
        {"Authorization", "Basic " + httplib::detail::base64_encode("ecflow-test-bob:secret")}};
    auto refused =
        handle_response(request("post", "/v1/suites/requester/t/persona", R"({"persona":"alice"})", "", basic),
                        HttpStatusCode::client_error_unauthorized);
    ECF_CHECKM(refused.body.find("/requester/t alice :ecflow-test-bob@") != std::string::npos, refused.body);
    ECF_CHECKM(refused.body.find("Authentication (user) failed") != std::string::npos, refused.body);

    ClientInvoker client("localhost", ecf::environment::get("ECF_PORT"));
#if defined(ECF_TEST_HTTP_BACKEND)
    client.enable_http();
#endif
    ECF_REQUIRE_NO_THROW(client.getLog(200));
    const std::string log = client.server_reply().get_string();
    auto requester_of     = [&log](const std::string& path) {
        std::istringstream lines(log);
        std::string found;
        for (std::string line; std::getline(lines, line);) {
            if (line.find("persona") != std::string::npos && line.find(path + " alice :") != std::string::npos) {
                const auto at = line.rfind('@');
                const auto by = line.rfind(" :", at);
                found         = line.substr(by + 2, at - by - 2);
            }
        }
        return found;
    };
    ECF_CHECK_EQUAL(requester_of("/requester"), service);
    ECF_CHECK_EQUAL(requester_of("/requester/t"), "ecflow-test-bob"); // the server logs refused requests too

    request("delete", "/v1/suites/requester/definition", "", API_KEY);
}

///
/// @brief Verifies that basic credentials are split at the first colon, so that a password can hold a colon, and that
///        malformed credentials give no result.
///
ECF_TEST_CASE(test_basic_credentials_are_split_at_the_first_colon) {
    using ecf::http::BasicAuth;
    auto encoded = [](const std::string& text) { return httplib::detail::base64_encode(text); };

    const auto credentials = BasicAuth::get_credentials(encoded("user:pa:ss"));
    ECF_REQUIRE(credentials);
    ECF_CHECK_EQUAL(credentials->first, "user");
    ECF_CHECK_EQUAL(credentials->second, PasswordEncryption::encrypt("pa:ss", "user"));

    const auto empty_password = BasicAuth::get_credentials(encoded("user:"));
    ECF_REQUIRE(empty_password);
    ECF_CHECK_EQUAL(empty_password->first, "user");
    ECF_CHECK_EQUAL(empty_password->second, PasswordEncryption::encrypt("", "user"));

    // Without a colon or a user, with a control character, or not valid base64 (misplaced padding, which decodes to
    // "us:er" when not refused): no credentials
    for (const auto& token : {encoded("user"),
                              encoded(":pass"),
                              encoded(""),
                              encoded(std::string("user:pa\0ss", 10)),
                              encoded("us\ter:pass"),
                              std::string("not base64!"),
                              std::string("dXM=OmVy")}) {
        ECF_TEST_INFO("token: '" << token << "'");
        ECF_CHECK(!BasicAuth::get_credentials(token));
    }
}

///
/// @brief Verifies that the REST service refuses a write as unauthorised when the Authorization header is incomplete,
///        malformed or followed by extra text.
///
ECF_TEST_CASE(test_malformed_authorization_is_unauthorized) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    const std::string body = R"({"type":"variable","name":"unauthorized_probe","value":"set"})";
    // No credentials, credentials that are not valid, and parts beyond the credentials; the message shows that the REST
    // service refused the header itself, rather than the server refusing the credentials
    for (const std::string& value : {std::string("Basic"),
                                     std::string("Bearer"),
                                     "Basic " + httplib::detail::base64_encode("user"),
                                     "Basic " + httplib::detail::base64_encode(":pass"),
                                     std::string("Basic not-base64!"),
                                     "Bearer " + std::string(API_KEY) + " extra",
                                     "Basic " + httplib::detail::base64_encode("user:pass") + " extra"}) {
        ECF_TEST_INFO("Authorization: '" << value << "'");
        const auto r = handle_response(request("post", "/v1/server/attributes", body, "", {{"Authorization", value}}),
                                       HttpStatusCode::client_error_unauthorized);
        ECF_CHECK_EQUAL(ojson::parse(r.body).at("message").get<std::string>(), "Unauthorized");
    }
}

///
/// @brief Retrieves the definition of a node, as given by the service.
///
/// @param[in] path The path of the node.
/// @return The definition, or an empty string when the node does not exist.
///
std::string definition_of(const std::string& path) {
    const auto r = request("get", "/v1/suites" + path + "/definition");
    if (!r || r->status != HttpStatusCode::success_ok) {
        return {};
    }
    return ojson::parse(r->body).at("definition").get<std::string>();
}

///
/// @brief Removes the indentation of a definition, which depends on the level of each node.
///
/// @param[in] definition The definition.
/// @return The definition, with each line starting at its first character that is not a blank.
///
std::string without_indentation(const std::string& definition) {
    std::string result;
    std::istringstream lines(definition);
    for (std::string line; std::getline(lines, line);) {
        const auto start = line.find_first_not_of(' ');
        result += (start == std::string::npos ? "" : line.substr(start)) + "\n";
    }
    return result;
}

///
/// @brief Provides the statements of a node that are valid, each with the text expected in the definition.
///
/// @return The pairs of statements and expected text.
///
std::vector<std::pair<std::string, std::string>> valid_statements() {
    std::vector<std::pair<std::string, std::string>> cases{
        {"  task t\n# note\n\n;\n;; # note\n  task u\n", "task t\n"}};
    for (const std::string keyword : {"trigger", "complete"}) {
        const std::string start = "  task t\n    " + keyword + " a == complete";
        cases.emplace_back(start + " \\\n\n  task u\n", keyword + " a == complete\n");
        cases.emplace_back(start + "\\\n;\n\n  task u\n", keyword + " a == complete\n");
        cases.emplace_back(start + " \\\n\\\n and b == complete\n  task u\n",
                           keyword + " a == complete and b == complete\n");
    }

    // Several statements on a line, and a ';' at the end of a line
    cases.emplace_back("  task t;\n    trigger a == complete;\n  task u;\n", "trigger a == complete\n");
    cases.emplace_back("  task t ;; \n    trigger a == complete; # it's a note\n  task u;# note; with more\n",
                       "trigger a == complete\n");
    cases.emplace_back("  task t; trigger a == complete; task u\n", "trigger a == complete\n");
    cases.emplace_back("  family g; task t; endfamily; task u; # note\n", "family g\n");

    // Each attribute with the form that is then stored
    const std::vector<std::pair<std::string, std::string>> attributes{
        {"edit V 'x';", "edit V 'x'\n"},
        {"edit V 'x';# it's", "edit V 'x'\n"},
        {"edit V 'x;y'", "edit V 'x;y'\n"},
        {"edit V 'x'; edit W 'y';", "edit V 'x'\nedit W 'y'\n"},
        {"edit V a;", "edit V 'a'\n"},
        {"edit V a; # note", "edit V 'a;'\n"},
        {"edit V a;b;", "edit V 'a;b;'\n"},
        {"edit V a;b;# note", "edit V 'a;b;'\n"},
        {"edit V a=\"1\";b=\"2\";", "edit V 'a=\"1\";b=\"2\";'\n"},
        {"label l \"x;y\"", "label l \"x;y\"\n"},
        {"label l \"x\"; # note", "label l \"x\"\n"},
        {"repeat enumerated R \"x\" \"y\"; # it's", "repeat enumerated R \"x\" \"y\"\n"},
        {"label l 'x' # it's", "label l \"x\"\n"},
        {"meter m 0 10 5; event e; # note", "meter m 0 10 5\nevent e\n"},
        {"meter m 0 10 5 # note", "meter m 0 10 5\n"},
        {"limit L 5 # note", "limit L 5\n"},
        {"event e # set", "event e\n"},
        {"queue q x y # note", "queue q x y\n"},
        {"repeat integer N 0 10 # note", "repeat integer N 0 10\n"}};
    for (const auto& [attribute, stored] : attributes) {
        cases.emplace_back("  task t\n    " + attribute + "\n  task u\n", stored);
    }
    return cases;
}

///
/// @brief Provides the statements of a node that hold an invalid line, each with that line.
///
/// @return The pairs of statements and invalid line.
///
std::vector<std::pair<std::string, std::string>> invalid_statements() {
    std::vector<std::pair<std::string, std::string>> cases{{"  task t\n    unknown x\n  task u\n", "unknown x"},
                                                           {"  unknown x\n  task t\n", "unknown x"}};
    for (const std::string keyword : {"trigger", "complete"}) {
        const std::string start = "  task t\n    " + keyword + " a == complete";
        cases.emplace_back(start + "\n    b == complete\n  task u\n", "b == complete");
        cases.emplace_back(start + " \\\n\n    b == complete\n", "b == complete");
        cases.emplace_back(start + "\\\n   \n    and b == complete\n", "and b == complete");
    }
    cases.emplace_back("  task t; unknown x; task u\n", "unknown x");
    cases.emplace_back("  task t;\n    unknown x;\n  task u;\n", "unknown x");
    cases.emplace_back("  task t\n    edit V ;\n", "edit V");
    // A quoted value cannot be followed by a ';' and a blank, nor by a ';' when it holds one itself
    cases.emplace_back("  task t\n    edit V 'x'; # note\n", "edit V 'x'; ");
    cases.emplace_back("  task t\n    edit V 'a;b';\n", "edit V 'a;b';");
    return cases;
}

///
/// @brief Checks that the service refuses a definition as a bad request, and names the invalid line.
///
/// @param[in] method The method of the request.
/// @param[in] resource The resource of the request.
/// @param[in] definition The definition to send.
/// @param[in] line The invalid line.
/// @param[in] reason The expected reason.
///
void check_definition_is_refused(const std::string& method,
                                 const std::string& resource,
                                 const std::string& definition,
                                 const std::string& line,
                                 const std::string& reason = "") {
    ECF_TEST_CONTEXT("Definition:\n" << definition) {
        const ojson payload = {{"definition", definition}};
        const auto r        = request(method, resource, payload.dump(), API_KEY);
        ECF_REQUIRE(r);
        ECF_CHECK_EQUAL(r->status, static_cast<int>(HttpStatusCode::client_error_bad_request));
        ECF_CHECKM(r->body.find("Could not parse '") != std::string::npos &&
                       r->body.find(line + "' around line number") != std::string::npos &&
                       r->body.find(reason) != std::string::npos,
                   r->body);
    }
}

///
/// @brief Checks that the service refuses each kind of definition that holds no node, as a bad request.
///
/// @param[in] method The method of the request.
/// @param[in] resource The resource of the request.
/// @param[in] reason The expected reason, for a definition that has only valid lines.
///
void check_definition_without_node_is_refused(const std::string& method,
                                              const std::string& resource,
                                              const std::string& reason) {
    const std::vector<std::pair<std::string, std::string>> definitions{
        {"# note", reason},
        {"\n\n", reason},
        {";\n ;; # note\n", reason},
        {"extern /elsewhere/x\n", reason},
        {"", "Unable to parse empty string"},
        {"edit V 'x'\n", method == "post" ? reason : "Unexpected keyword edit"}};
    for (const auto& [definition, expected] : definitions) {
        ECF_TEST_CONTEXT("Definition:\n" << definition) {
            const ojson payload = {{"definition", definition}};
            const auto r        = request(method, resource, payload.dump(), API_KEY);
            ECF_REQUIRE(r);
            ECF_CHECK_EQUAL(r->status, static_cast<int>(HttpStatusCode::client_error_bad_request));
            ECF_CHECKM(r->body.find(expected) != std::string::npos, r->body);
        }
    }
}

///
/// @brief Verifies that a creation request containing an invalid line or no suite returns HTTP 400 with the reason and
///        creates none of the requested suites.
///
ECF_TEST_CASE(test_create_suite_with_invalid_line_is_refused) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    std::vector<std::string> refused;
    for (const auto& [statements, line] : invalid_statements()) {
        refused.push_back("refused_" + std::to_string(refused.size()));
        check_definition_is_refused("post",
                                    "/v1/suites",
                                    "suite " + refused.back() + "\n  task a\n  task b\n" + statements + "endsuite\n",
                                    line);
    }

    refused.emplace_back("refused_family");
    check_definition_is_refused(
        "post",
        "/v1/suites",
        "suite refused_family\n  family f\n    task a\n    unknown x\n    task b\n  endfamily\nendsuite\n",
        "unknown x");

    // The valid suite, given before the one that holds the invalid line, is not created either
    refused.insert(refused.end(), {"refused_first", "refused_second"});
    check_definition_is_refused(
        "post",
        "/v1/suites",
        "suite refused_first\n  task a\nendsuite\nsuite refused_second\n  unknown x\n  task b\nendsuite\n",
        "unknown x");

    check_definition_without_node_is_refused("post", "/v1/suites", "no suite found");

    // Once a later suite is visible, an earlier one would be too
    handle_response(request("post", "/v1/suites", R"({"definition" : "suite after_refused\nendsuite"})", API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/after_refused/definition"); });
    for (const auto& suite : refused) {
        ECF_CHECKM(!check_for_path("/v1/suites/" + suite + "/definition"), {"Unexpected suite ", suite});
    }

    handle_response(request("delete", "/v1/suites/after_refused/definition", "", API_KEY),
                    HttpStatusCode::success_no_content);
}

///
/// @brief Verifies that suites with comments, continued expressions, joined statements and externs are created as
///        expected, and that several can be created at once.
///
ECF_TEST_CASE(test_create_suite_with_valid_lines_is_accepted) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    std::vector<std::string> suites;
    auto create = [&suites](const std::string& before, const std::string& statements, bool add_externs) {
        suites.push_back("accepted_" + std::to_string(suites.size()));
        const std::string definition =
            before + "suite " + suites.back() + "\n  task a\n  task b\n" + statements + "endsuite;\n";
        ECF_TEST_CONTEXT("Definition:\n" << definition) {
            ojson payload = {{"definition", definition}};
            if (add_externs) {
                payload["auto_add_externs"] = true;
            }
            handle_response(request("post", "/v1/suites", payload.dump(), API_KEY), HttpStatusCode::success_created);
        }
    };

    std::vector<std::string> expected;
    for (const auto& [statements, line] : valid_statements()) {
        create("", statements, false);
        expected.push_back(line);
    }

    // A trigger on a node that is not in the definition
    const std::string external = "trigger /elsewhere/x == complete\n";
    create("extern /elsewhere/x\n", "  task t\n    " + external + "  task u\n", false);
    expected.push_back(external);
    create("", "  task t\n    " + external + "  task u\n", true);
    expected.push_back(external);

    for (std::size_t i = 0; i < suites.size(); ++i) {
        wait_until([&] { return check_for_path("/v1/suites/" + suites[i] + "/definition"); });
        const auto definition = without_indentation(definition_of("/" + suites[i]));
        ECF_CHECKM(definition.find(expected[i]) != std::string::npos, definition);
        ECF_CHECKM(definition.find("task u\n") != std::string::npos, definition);
    }

    // Several suites are created together, and the location is the one of the last suite
    const auto created =
        handle_response(request("post",
                                "/v1/suites",
                                R"({"definition" : "suite accepted_first\nendsuite;\nsuite accepted_last; endsuite"})",
                                API_KEY),
                        HttpStatusCode::success_created);
    ECF_CHECK_EQUAL(created.get_header_value("Location"), "/v1/suites/accepted_last/definition");
    for (const std::string suite : {"accepted_first", "accepted_last"}) {
        suites.push_back(suite);
        wait_until([&suite] { return check_for_path("/v1/suites/" + suite + "/definition"); });
    }

    // Without the extern the server is not reached, and the answer is not the one for an invalid line
    const ojson payload = {{"definition", "suite no_extern\n  task t\n    " + external + "endsuite\n"}};
    handle_response(request("post", "/v1/suites", payload.dump(), API_KEY), HttpStatusCode::client_error_not_found);

    for (const auto& suite : suites) {
        handle_response(request("delete", "/v1/suites/" + suite + "/definition", "", API_KEY),
                        HttpStatusCode::success_no_content);
    }
    wait_until([&] { return !check_for_path("/v1/suites/" + suites.back() + "/definition"); });
}

///
/// @brief Verifies that an update containing an invalid line, no node or multiple top-level nodes is rejected without
///        changing the family, while valid updates are applied.
///
ECF_TEST_CASE(test_update_node_with_invalid_line_is_refused) {
    wait_until([] { return check_for_element("/v1/server/status?filter=status", "", "", "RUNNING"); });

    handle_response(request("post",
                            "/v1/suites",
                            R"({"definition" : "suite update\n  family f\n    task old\n  endfamily\nendsuite"})",
                            API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/update/f/definition"); });
    const auto before = definition_of("/update/f");

    const std::string resource = "/v1/suites/update/definition";
    for (const auto& [statements, line] : invalid_statements()) {
        check_definition_is_refused(
            "put", resource, "family f\n  task a\n  task b\n" + statements + "endfamily\n", line);
    }
    check_definition_without_node_is_refused("put", resource, "no node found");
    const std::vector<std::pair<std::string, std::string>> several_nodes{
        {"task b\ntask c\n", "task c"},
        {"task b; task c\n", "task c"},
        {"task b\nendtask\ntask c\n", "task c"},
        {"family f\nendfamily\nfamily g\nendfamily\n", "family g"},
        {"family f; endfamily; family g; endfamily\n", "family g"},
        {"task b\nfamily f\nendfamily\n", "family f"},
        {"family f\n  task b\nendfamily\ntask c\n", "task c"}};
    for (const auto& [definition, second] : several_nodes) {
        check_definition_is_refused("put", resource, definition, second, "Only one node is expected");
    }
    handle_response(
        request("put", resource, R"({"definition" : "suite update\nfamily f\nendfamily\nendsuite"})", API_KEY),
        HttpStatusCode::client_error_bad_request);
    handle_response(request("put", "/v1/suites/update/f/old/definition", R"({"definition" : "task t"})", API_KEY),
                    HttpStatusCode::client_error_bad_request);

    // Once a later suite is visible, an earlier update would be too
    handle_response(request("post", "/v1/suites", R"({"definition" : "suite after_update\nendsuite"})", API_KEY),
                    HttpStatusCode::success_created);
    wait_until([] { return check_for_path("/v1/suites/after_update/definition"); });
    ECF_CHECK_EQUAL(definition_of("/update/f"), before);
    handle_response(request("delete", "/v1/suites/after_update/definition", "", API_KEY),
                    HttpStatusCode::success_no_content);

    // The same request with valid lines; the label tells each update from the previous one
    const auto cases = valid_statements();
    int update       = 0;
    auto check       = [&](const std::string& first, const std::string& statements, const std::string& expected) {
        const std::string label = "label update \"" + std::to_string(update++) + "\"\n";
        const std::string definition =
            first + "family f\n  task a\n    " + label + "  task b\n" + statements + "endfamily;\n";
        ECF_TEST_CONTEXT("Definition:\n" << definition) {
            const ojson payload = {{"definition", definition}};
            handle_response(request("put", resource, payload.dump(), API_KEY));
            wait_until([&label] { return definition_of("/update/f").find(label) != std::string::npos; });
            const auto updated = without_indentation(definition_of("/update/f"));
            ECF_CHECKM(updated.find(expected) != std::string::npos, updated);
            ECF_CHECKM(updated.find("task u\n") != std::string::npos, updated);
        }
    };
    for (const auto& [statements, expected] : cases) {
        check("", statements, expected);
    }
    // An extern has no effect on a node
    check("extern /elsewhere/x\n", cases.back().first, cases.back().second);

    // A trigger on a node that does not exist does not give the answer for an invalid line
    handle_response(
        request("put", resource, R"({"definition" : "task t\n  trigger /elsewhere/x == complete"})", API_KEY),
        HttpStatusCode::client_error_not_found);

    handle_response(request("delete", resource, "", API_KEY), HttpStatusCode::success_no_content);
}

///
/// @brief Verifies that a definition with a line made only of semicolons, sent without credentials, is refused as
///        unauthorised and does not stop the service.
///
ECF_TEST_CASE(test_definition_line_without_any_statement) {
    // The request is refused for the lack of credentials, and the service answers the next one
    for (const std::string line : {";", ";;", ";# note"}) {
        ECF_TEST_CONTEXT("Line: '" << line << "'") {
            const ojson payload = {{"definition", "suite no_statement\n" + line + "\n  task t\nendsuite"}};
            handle_response(request("post", "/v1/suites", payload.dump()), HttpStatusCode::client_error_unauthorized);
            handle_response(request("get", "/v1/suites"), HttpStatusCode::success_ok);
        }
    }
}

///
/// @brief Verifies that a definition with a trigger continued onto a blank line, sent without credentials, is refused
///        as unauthorised and does not stop the service.
///
ECF_TEST_CASE(test_definition_expression_continued_onto_blank_line) {
    // The request is refused for the lack of credentials, and the service answers the next one
    for (const std::string rest : {"", "   \nendsuite", ";\nendsuite"}) {
        ECF_TEST_CONTEXT("Rest of the definition: '" << rest << "'") {
            const ojson payload = {
                {"definition", "suite continued\n  task a\n  task t\n    trigger a == complete \\\n" + rest}};
            handle_response(request("post", "/v1/suites", payload.dump()), HttpStatusCode::client_error_unauthorized);
            handle_response(request("get", "/v1/suites"), HttpStatusCode::success_ok);
        }
    }
}

///
/// @brief Verifies that the server statistics in JSON give the protocol by its short name, and as null when the server
///        does not report it.
///
ECF_TEST_CASE(test_server_status_reports_an_absent_protocol_as_null) {
    // A server predating the reporting of the protocol leaves the field empty, and the JSON must not
    // present that as a protocol whose designation is the empty string.

    {
        // SSL is chosen because its encoding (SSL) differs from its designation (TCP/IP with SSL): the API
        // reports the encoding, which is stable, rather than the phrasing chosen for readability.
        Stats reported;
        reported.protocol_ = "SSL";

        ojson j = reported;
        ECF_REQUIRE(j["protocol"].is_string());
        ECF_REQUIRE_EQUAL(j["protocol"].get<std::string>(), "SSL");
    }
    {
        Stats absent; // as restored from an archive written before `protocol_` existed

        ojson j = absent;
        ECF_REQUIREM(j["protocol"].is_null(), {"expected a null protocol but found ", j["protocol"].dump()});
    }
}

///
/// @brief Verifies that is_authentication_failure recognises a rejection by the server or the client only at the start
///        of the message, and not when quoted in it.
///
ECF_TEST_CASE(test_authentication_failure_is_recognised_only_at_the_start_of_its_message) {
    using ecf::http::is_authentication_failure;
    const auto unclassified = static_cast<int>(ecf::ErrorCode::UNCLASSIFIED);
    const std::string rejected =
        "Command not accepted, due to: Authentication (user) failed, due to: User 'bob' is not known";
    const std::string refused = "Invalid custom user(ECF_USER || --user <user>) or authentication failed for "
                                "ECF_CUSTOM_PASSWD | ECF_PASSWD";

    // The rejection of the server: an unclassified reply, starting with the rejection
    const ecf::CodedError server_rejection("Error: " + rejected, unclassified, rejected);
    ECF_CHECK(is_authentication_failure(server_rejection, &server_rejection));
    const ecf::CodedError other_code(
        "Error: " + rejected, static_cast<int>(ecf::ErrorCode::PERMISSION_DENIED), rejected);
    ECF_CHECK(!is_authentication_failure(other_code, &other_code));
    const ecf::CodedError quoted("Error: x", unclassified, "Invalid Persona 'Authentication (user) failed'");
    ECF_CHECK(!is_authentication_failure(quoted, &quoted));

    // The refusal of the client, raised before a request is sent: a failure without classification, starting with
    // the refusal
    const std::runtime_error client_refusal(refused);
    ECF_CHECK(is_authentication_failure(client_refusal, nullptr));
    const std::runtime_error quoted_refusal("Invalid Persona '" + refused + "'");
    ECF_CHECK(!is_authentication_failure(quoted_refusal, nullptr));
    // The same sentence in a server reply is the data of the request, not a refusal of the client
    const ecf::CodedError coded_refusal(refused, unclassified, "Invalid Persona");
    ECF_CHECK(!is_authentication_failure(coded_refusal, &coded_refusal));
}

///
/// @brief Verifies that the statistics of the REST API count at least one request and one error after the previous
///        tests.
///
ECF_TEST_CASE(test_statistics, *ecf::test::depends_on("S_Http/T_ApiV1/test_server")) {
    auto response = handle_response(request("get", "/v1/statistics"));
    auto j        = ojson::parse(response.body);

    ECF_REQUIRE(j["num_requests"].get<int>() > 0);
    ECF_REQUIRE(j["num_errors"].get<int>() > 0);
}

///
/// @brief Verifies that the status of the server gives the time of its start in the form YYYY-Mon-DD HH:MM:SS.
///
ECF_TEST_CASE(test_server_status_reports_the_start_of_the_server,
              *ecf::test::depends_on("S_Http/T_ApiV1/test_server")) {
    // The start of the server is written as YYYY-Mon-DD HH:MM:SS
    const auto status       = ojson::parse(handle_response(request("get", "/v1/server/status")).body);
    const std::string since = status.at("up_since").get<std::string>();
    ECF_CHECKM(std::regex_match(since, std::regex(R"(\d{4}-[A-Z][a-z]{2}-[0-3]\d [0-2]\d:[0-5]\d:[0-5]\d)")),
               {"Unexpected format: ", since});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
