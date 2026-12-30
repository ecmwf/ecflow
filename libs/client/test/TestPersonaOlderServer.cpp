// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "ecflow/base/ServerToClientResponse.hpp"
#include "ecflow/base/stc/PreAllocatedReply.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_PersonaOlderServer)

namespace {

/// The reply of a server unable to decode a request, as sent by TcpBaseServer::handle_read_error
std::string decoding_error(const std::string& version) {
    return " ->Server:iona@9417 (" + version + ") replied with: Invalid argument";
}

/// The reply recorded from a server without the persona command (5.19.0), which cannot decode the request
const std::string older_server_reply = decoding_error("5.19.0");

/// A file descriptor, closed when the object is destroyed
struct Descriptor
{
    explicit Descriptor(int fd)
        : fd(fd) {}
    Descriptor(const Descriptor&)            = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    ~Descriptor() {
        if (fd >= 0) {
            ::close(fd);
        }
    }

    int fd;
};

/// Removes, for the lifetime of the object, the settings that would make a client use another transport than plain TCP
struct PlainTcp
{
    ecf::test::scaffold::WithoutTestEnvironmentVariable ssl{"ECF_SSL"};
    ecf::test::scaffold::WithoutTestEnvironmentVariable protocol{"ECF_HOST_PROTOCOL"};
};

/// A server answering every request with the given error, as a server does for a request it cannot decode
class OlderServer {
public:
    OlderServer(unsigned port, int requests, std::string reply = older_server_reply)
        : reply_(std::move(reply)),
          listener_(::socket(AF_INET, SOCK_STREAM, 0)) {
        ECF_REQUIRE(listener_.fd >= 0);
        int yes = 1;
        ECF_REQUIRE(::setsockopt(listener_.fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == 0);
        sockaddr_in address{};
        address.sin_family      = AF_INET;
        address.sin_port        = htons(static_cast<uint16_t>(port));
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ECF_REQUIRE(::bind(listener_.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
        ECF_REQUIRE(::listen(listener_.fd, 4) == 0);
        // A nonblocking listener: a readiness that yields no connection cannot block the worker, nor its join
        ECF_REQUIRE(set_blocking(listener_.fd, false));
        thread_ = std::thread([this, requests]() {
            // A failure of the worker is reported to the test, rather than ending the process
            try {
                while (served_ < requests && !stop_) {
                    pollfd ready{listener_.fd, POLLIN, 0};
                    if (::poll(&ready, 1, 100) > 0 &&
                        (static_cast<unsigned>(ready.revents) & static_cast<unsigned>(POLLIN)) != 0 && serve_one()) {
                        ++served_;
                    }
                }
            }
            catch (const std::exception& e) {
                const std::scoped_lock lock(mutex_);
                error_ = e.what();
            }
        });
    }

    /// The number of connections served
    int served() const { return served_; }

    /// Stops the worker, then returns the number of connections made to the server: those accepted, whether served
    /// or not, and one more when a connection is still queued
    int stop_and_count_connections() {
        stop();
        pollfd queued{listener_.fd, POLLIN, 0};
        const bool pending =
            ::poll(&queued, 1, 0) > 0 && (static_cast<unsigned>(queued.revents) & static_cast<unsigned>(POLLIN)) != 0;
        return accepted_ + (pending ? 1 : 0);
    }

    /// The failure of the worker, empty when none
    std::string error() const {
        const std::scoped_lock lock(mutex_);
        return error_;
    }

    OlderServer(const OlderServer&)            = delete;
    OlderServer& operator=(const OlderServer&) = delete;
    ~OlderServer() {
        stop();
        ECF_CHECKM(error().empty(), {"The fake server failed: ", error()});
    }

private:
    void stop() {
        stop_ = true;
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    /// Sets a descriptor blocking or not, returning whether it succeeded
    static bool set_blocking(int fd, bool blocking) {
        const int flags = ::fcntl(fd, F_GETFL, 0);
        if (flags < 0) {
            return false;
        }
        const auto bits = static_cast<unsigned>(flags);
        const auto mode = static_cast<unsigned>(O_NONBLOCK);
        return ::fcntl(fd, F_SETFL, static_cast<int>(blocking ? (bits & ~mode) : (bits | mode))) == 0;
    }

    /// Serves one connection; returns false when none was ready (a transient failure of accept), to try again
    bool serve_one() const {
        const Descriptor accepted(::accept(listener_.fd, nullptr, nullptr));
        const int connection = accepted.fd;
        if (connection < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ECONNABORTED) {
                return false;
            }
            throw std::runtime_error("accept failed");
        }
        ++accepted_;
        // The connection inherits the nonblocking mode of the listener on some platforms: it is made blocking, with
        // its reads and writes bounded below
        if (!set_blocking(connection, true)) {
            throw std::runtime_error("unable to make a connection blocking");
        }
        // Every read and write of the connection is bounded, so that a stalled client cannot block the test, and a
        // client gone away makes a write fail rather than raise SIGPIPE
        timeval timeout{5, 0};
        if (::setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
            ::setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0) {
            throw std::runtime_error("unable to bound the reads and writes of a connection");
        }
#if defined(SO_NOSIGPIPE)
        int no_sigpipe = 1;
        if (::setsockopt(connection, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe)) != 0) {
            throw std::runtime_error("unable to suppress SIGPIPE on a connection");
        }
#endif
        // Read the request (a fixed-length header holding the size in hex, then the data), and ignore it
        std::array<char, 8> header{};
        if (read_all(connection, header.data(), header.size())) {
            std::size_t size = std::stoul(std::string(header.data(), header.size()), nullptr, 16);
            std::string data(size, '\0');
            read_all(connection, data.data(), size);

            ServerToClientResponse response;
            response.set_cmd(PreAllocatedReply::error_cmd(reply_));
            std::string reply;
            ecf::save_as_string(reply, response);
            std::ostringstream reply_header;
            reply_header << std::setw(8) << std::hex << reply.size();
            const std::string message = reply_header.str() + reply;
            if (!write_all(connection, message.data(), message.size())) {
                throw std::runtime_error("unable to send the reply");
            }
        }
        return true;
    }

    static bool write_all(int connection, const char* buffer, std::size_t size) {
        while (size > 0) {
#if defined(MSG_NOSIGNAL)
            ssize_t n = ::send(connection, buffer, size, MSG_NOSIGNAL);
#else
            ssize_t n = ::send(connection, buffer, size, 0);
#endif
            if (n <= 0) {
                return false;
            }
            buffer += n;
            size -= static_cast<std::size_t>(n);
        }
        return true;
    }

    static bool read_all(int connection, char* buffer, std::size_t size) {
        while (size > 0) {
            ssize_t n = ::read(connection, buffer, size);
            if (n <= 0) {
                return false;
            }
            buffer += n;
            size -= static_cast<std::size_t>(n);
        }
        return true;
    }

    std::string reply_;
    Descriptor listener_;
    std::atomic<bool> stop_{false};
    std::atomic<int> served_{0};
    mutable std::atomic<int> accepted_{0};
    mutable std::mutex mutex_;
    std::string error_;
    std::thread thread_;
};

/// A server speaking HTTP that, as a server without the persona command does, closes the connection without a reply
/// to a request it cannot decode (here, a persona command), and answers a request of its version: with the version
/// given, or as told by one of the special values below
class OlderHttpServer {
public:
    static constexpr const char* closes  = "";         ///< closes the version request too, without a reply
    static constexpr const char* garbles = "!garbles"; ///< answers it with a body that cannot be decoded
    static constexpr const char* refuses = "!refuses"; ///< answers it with an error, as for a user not authorised

    OlderHttpServer(unsigned port, std::string version)
        : version_(std::move(version)),
          listener_(::socket(AF_INET, SOCK_STREAM, 0)) {
        ECF_REQUIRE(listener_.fd >= 0);
        int yes = 1;
        ECF_REQUIRE(::setsockopt(listener_.fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == 0);
        sockaddr_in address{};
        address.sin_family      = AF_INET;
        address.sin_port        = htons(static_cast<uint16_t>(port));
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ECF_REQUIRE(::bind(listener_.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
        ECF_REQUIRE(::listen(listener_.fd, 4) == 0);
        thread_ = std::thread([this]() {
            try {
                while (!stop_) {
                    pollfd ready{listener_.fd, POLLIN, 0};
                    if (::poll(&ready, 1, 100) > 0 &&
                        (static_cast<unsigned>(ready.revents) & static_cast<unsigned>(POLLIN)) != 0) {
                        serve_one();
                    }
                }
            }
            catch (const std::exception& e) {
                const std::scoped_lock lock(mutex_);
                error_ = e.what();
            }
        });
    }

    OlderHttpServer(const OlderHttpServer&)            = delete;
    OlderHttpServer& operator=(const OlderHttpServer&) = delete;
    ~OlderHttpServer() {
        stop_ = true;
        if (thread_.joinable()) {
            thread_.join();
        }
        const std::scoped_lock lock(mutex_);
        ECF_CHECKM(error_.empty(), {"The fake server failed: ", error_});
    }

    /// The number of requests holding a persona command, and of requests of the version, received
    int persona_requests() const { return persona_requests_; }
    int version_requests() const { return version_requests_; }

private:
    void serve_one() {
        const Descriptor accepted(::accept(listener_.fd, nullptr, nullptr));
        if (accepted.fd < 0) {
            return; // a transient failure: tried again at the next readiness
        }
        timeval timeout{5, 0};
        if (::setsockopt(accepted.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
            ::setsockopt(accepted.fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0) {
            throw std::runtime_error("unable to bound the reads and writes of a connection");
        }
#if defined(SO_NOSIGPIPE)
        int no_sigpipe = 1;
        ::setsockopt(accepted.fd, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe));
#endif
        // The head of the request, then its body, of the length given by Content-Length
        std::string request;
        std::array<char, 4096> buffer{};
        std::size_t end = std::string::npos;
        while ((end = request.find("\r\n\r\n")) == std::string::npos) {
            const ssize_t n = ::read(accepted.fd, buffer.data(), buffer.size());
            if (n <= 0) {
                return;
            }
            request.append(buffer.data(), static_cast<std::size_t>(n));
        }
        std::size_t length = 0;
        if (auto at = request.find("Content-Length:"); at != std::string::npos && at < end) {
            length = std::stoul(request.substr(at + 15));
        }
        while (request.size() < end + 4 + length) {
            const ssize_t n = ::read(accepted.fd, buffer.data(), buffer.size());
            if (n <= 0) {
                return;
            }
            request.append(buffer.data(), static_cast<std::size_t>(n));
        }
        const std::string body = request.substr(end + 4, length);

        if (body.find("PersonaCmd") != std::string::npos) {
            ++persona_requests_;
            return; // closed without a reply, as by a server that cannot decode the request
        }
        if (body.find("ServerVersionCmd") == std::string::npos) {
            throw std::runtime_error("unexpected request: " + body);
        }
        ++version_requests_;
        if (version_ == closes) {
            return;
        }
        std::string reply = "{\"not\": \"a reply\"}";
        if (version_ != garbles) {
            ServerToClientResponse response;
            response.set_cmd(version_ == refuses ? PreAllocatedReply::error_cmd("Authorisation failed for the version")
                                                 : PreAllocatedReply::string_cmd(version_));
            reply.clear();
            ecf::save_as_string(reply, response);
        }
        const std::string message = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\n"
                                    "Content-Length: " +
                                    std::to_string(reply.size()) + "\r\n\r\n" + reply;
        std::size_t sent = 0;
        while (sent < message.size()) {
#if defined(MSG_NOSIGNAL)
            const ssize_t n = ::send(accepted.fd, message.data() + sent, message.size() - sent, MSG_NOSIGNAL);
#else
            const ssize_t n = ::send(accepted.fd, message.data() + sent, message.size() - sent, 0);
#endif
            if (n <= 0) {
                throw std::runtime_error("unable to send the reply");
            }
            sent += static_cast<std::size_t>(n);
        }
    }

    std::string version_;
    Descriptor listener_;
    std::atomic<bool> stop_{false};
    std::atomic<int> persona_requests_{0};
    std::atomic<int> version_requests_{0};
    mutable std::mutex mutex_;
    std::string error_;
    std::thread thread_;
};

} // namespace

///
/// @brief Verifies that, when a server older than --persona closes an HTTP connection, the client asks its version once
///        and explains the failure, for a request alone, in command line mode or in a group.
///
ECF_TEST_CASE(test_older_server_over_http_is_explained_by_the_client) {
    PlainTcp plain_tcp; // the transport is chosen below

    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    OlderHttpServer server(port.value(), "5.19.0");

    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    client.enable_http();
    client.set_throw_on_error(false);

    ECF_CHECK(client.persona("create", "/s", "alice") == 1);
    ECF_CHECKM(client.errorMsg().find("server (5.19.0) does not support the persona command") != std::string::npos,
               client.errorMsg());
    // The diagnosis is that of the failed request, on the invoker and on the reply, with its endpoint; the change was
    // sent once, its version asked once
    ECF_CHECK(client.connection_diagnosis().failure == ecf::ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK(client.server_reply().diagnosis().failure == ecf::ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(client.server_reply().diagnosis().port, ecf::convert_to<std::string>(port.value()));
    ECF_CHECK_EQUAL(client.server_reply().host(), "127.0.0.1");
    ECF_CHECK_EQUAL(client.server_reply().port(), ecf::convert_to<std::string>(port.value()));
    ECF_CHECK_EQUAL(server.persona_requests(), 1);
    ECF_CHECK_EQUAL(server.version_requests(), 1);

    // In the mode of the command line interface, the version is not printed, and the mode is kept
    {
        client.set_cli(true);
        std::ostringstream captured;
        struct Redirect
        {
            std::streambuf* previous;
            ~Redirect() { std::cout.rdbuf(previous); }
        };
        int result = 0;
        {
            // Restored at the end of the call, even if it throws, before the checks write their messages
            Redirect redirect{std::cout.rdbuf(captured.rdbuf())};
            result = client.persona("read", "/s");
        }
        ECF_CHECK_EQUAL(result, 1);
        ECF_CHECKM(captured.str().find("5.19.0") == std::string::npos, captured.str());
        ECF_CHECKM(client.errorMsg().find("does not support the persona command") != std::string::npos,
                   client.errorMsg());
        ECF_CHECK(client.cli());
        client.set_cli(false);
    }
    ECF_CHECK_EQUAL(server.persona_requests(), 2);
    ECF_CHECK_EQUAL(server.version_requests(), 2);

    // Within a group too
    ECF_CHECK(client.group("persona read /s; persona read /s/t") == 1);
    ECF_CHECKM(client.errorMsg().find("does not support the persona command") != std::string::npos, client.errorMsg());
    ECF_CHECK_EQUAL(server.persona_requests(), 3);
    ECF_CHECK_EQUAL(server.version_requests(), 3);
}

///
/// @brief Verifies that a connection closed over HTTP is reported unchanged when the server supports --persona, or when
///        its version cannot be obtained.
///
ECF_TEST_CASE(test_closed_connection_of_a_current_server_over_http_is_reported_as_it_is) {
    PlainTcp plain_tcp; // the transport is chosen below

    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    OlderHttpServer server(port.value(), "5.20.0");

    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    client.enable_http();
    client.set_throw_on_error(false);

    ECF_CHECK(client.persona("read", "/s") == 1);
    const std::string error = client.errorMsg();
    ECF_CHECKM(error.find("does not support the persona command") == std::string::npos, error);
    ECF_CHECK(client.connection_diagnosis().failure == ecf::ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(server.version_requests(), 1);

    // When the version cannot be had (no reply, a reply that cannot be decoded, a refusal): the error of the failed
    // request, reported as it is, the same as for a current server but for the port; the change sent once
    auto expected = [](std::string text, unsigned from, unsigned to) {
        const std::string a = std::to_string(from), b = std::to_string(to);
        for (auto at = text.find(a); at != std::string::npos; at = text.find(a, at + b.size())) {
            text.replace(at, a.size(), b);
        }
        return text;
    };
    for (const auto* mode : {OlderHttpServer::closes, OlderHttpServer::garbles, OlderHttpServer::refuses}) {
        auto other_port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19500}).create();
        OlderHttpServer other_server(other_port.value(), mode);
        ClientInvoker other("127.0.0.1", ecf::convert_to<std::string>(other_port.value()));
        other.enable_http();
        other.set_throw_on_error(false);
        ECF_CHECK(other.persona("read", "/s") == 1);
        ECF_CHECK_EQUAL(other_server.persona_requests(), 1);
        ECF_CHECK_EQUAL(other_server.version_requests(), 1);
        ECF_CHECK_EQUAL(other.errorMsg(), expected(error, port.value(), other_port.value()));
        ECF_CHECK(other.connection_diagnosis().failure == ecf::ConnectionFailure::ClosedWithoutReply);
        ECF_CHECK_EQUAL(other.server_reply().port(), ecf::convert_to<std::string>(other_port.value()));
    }
}

///
/// @brief Verifies that a decoding error of an older server is explained as a lack of support for --persona, alone or
///        in a group, but not for a ping.
///
ECF_TEST_CASE(test_older_server_error_is_explained_by_the_client) {
    PlainTcp plain_tcp; // the fake server speaks plain TCP only

    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    OlderServer server(port.value(), 3);

    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    client.set_throw_on_error(false);

    // A single command, and a group holding one
    ECF_CHECK(client.persona("read", "/s") == 1);
    ECF_CHECKM(client.errorMsg().find("does not support the persona command") != std::string::npos, client.errorMsg());
    ECF_CHECKM(client.errorMsg().find("5.20.0 or later") != std::string::npos, client.errorMsg());
    ECF_CHECKM(client.errorMsg().find(older_server_reply) != std::string::npos, client.errorMsg());

    ECF_CHECK(client.group("persona read /s; ping") == 1);
    ECF_CHECKM(client.errorMsg().find("does not support the persona command") != std::string::npos, client.errorMsg());

    // Other commands are reported as before
    ECF_CHECK(client.pingServer() == 1);
    ECF_CHECKM(client.errorMsg().find("does not support the persona command") == std::string::npos, client.errorMsg());
    ECF_CHECKM(client.errorMsg().find(older_server_reply) != std::string::npos, client.errorMsg());
}

///
/// @brief Verifies that invalid arguments of a Persona request are refused by the client, by return value or exception,
///        without a connection to the server.
///
ECF_TEST_CASE(test_client_api_checks_the_arguments_before_contacting_the_server) {
    PlainTcp plain_tcp; // the fake server speaks plain TCP only

    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    OlderServer server(port.value(), 1);

    struct Invalid
    {
        std::string op, path, user, expected_in_reason;
    };
    const std::vector<Invalid> invalid{{"delete", "/s", "", "expected an operation"},
                                       {"", "/s", "", "expected an operation"},
                                       {"read", "s", "", "absolute"},
                                       {"read", "", "", "absolute"},
                                       {"create", "/s", "", "requires a user"},
                                       {"update", "/s", "", "requires a user"},
                                       {"read", "/s", "alice", "does not take a user"},
                                       {"remove", "/s", "alice", "does not take a user"},
                                       {"create", "/s", "1000", "Invalid Persona"},
                                       {"update", "/s", "-alice", "Invalid Persona"}};

    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    for (const auto& i : invalid) {
        // Reported through the return value and the error message
        client.set_throw_on_error(false);
        ECF_CHECKM(client.persona(i.op, i.path, i.user) == 1, {i.op, " ", i.path, " ", i.user});
        ECF_CHECKM(client.errorMsg().find(i.expected_in_reason) != std::string::npos, client.errorMsg());

        // Or by an exception
        client.set_throw_on_error(true);
        ECF_CHECK_EXCEPTION(client.persona(i.op, i.path, i.user), std::runtime_error, [&](const std::runtime_error& e) {
            return std::string(e.what()).find(i.expected_in_reason) != std::string::npos;
        });
    }
    // None of these requests reached the server
    ECF_CHECK_EQUAL(server.stop_and_count_connections(), 0);
}

///
/// @brief Verifies that a Persona request refused by the client reports no transport failure, although the ping before
///        it was refused by the network.
///
ECF_TEST_CASE(test_arguments_refused_after_a_failed_request_report_no_transport_failure) {
    // Nothing listens on the port: the ping is refused
    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    client.set_throw_on_error(false);
    client.set_connection_attempts(1);
    client.set_retry_connection_period(std::chrono::milliseconds{100});
    ECF_REQUIRE_EQUAL(client.pingServer(), 1);
    ECF_REQUIRE(client.connection_diagnosis().failure == ecf::ConnectionFailure::ConnectionRefused);

    // A request refused before it is sent is diagnosed afresh, not with the failure of the previous one
    ECF_CHECK_EQUAL(client.persona("create", "/s", "not a user"), 1);
    ECF_CHECKM(client.errorMsg().find("Invalid Persona") != std::string::npos, client.errorMsg());
    ECF_CHECK(client.connection_diagnosis().failure == ecf::ConnectionFailure::None);
    ECF_CHECK(client.server_reply().diagnosis().failure == ecf::ConnectionFailure::None);
}

///
/// @brief Verifies that a decoding error of a server that supports --persona is reported unchanged, without blaming its
///        version.
///
ECF_TEST_CASE(test_decoding_error_of_a_current_server_is_reported_as_it_is) {
    PlainTcp plain_tcp; // the fake server speaks plain TCP only

    // A server that supports the command, yet cannot decode a request, is not reported as an older one
    const std::string reply = decoding_error("5.20.0");
    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    OlderServer server(port.value(), 1, reply);

    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    client.set_throw_on_error(false);

    ECF_CHECK(client.persona("read", "/s") == 1);
    ECF_CHECKM(client.errorMsg().find("does not support the persona command") == std::string::npos, client.errorMsg());
    ECF_CHECKM(client.errorMsg().find(reply) != std::string::npos, client.errorMsg());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
