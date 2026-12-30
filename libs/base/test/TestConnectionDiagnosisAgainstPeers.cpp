// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio.hpp>

#include "ecflow/base/Client.hpp"
#include "ecflow/base/ConnectionDiagnosis.hpp"
#include "ecflow/base/HttpClient.hpp"
#include "ecflow/base/ServerProtocolProbe.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Tests that each client transport diagnoses a failure from what the peer actually did
///
/// A protocol mismatch is, from the point of view of a client, a peer that accepts the connection
/// and then behaves in a way the transport does not expect. These tests stand in a peer that
/// behaves in each of those ways, and check that the resulting diagnosis names what happened.
///
/// Standing in a peer, rather than launching a real ecFlow server in each of its four
/// configurations, keeps the tests deterministic, fast, and free of any need for certificates.
/// The full client/server matrix belongs to the integration tests.
///

using ecf::ConnectionDiagnosis;
using ecf::ConnectionFailure;
using ecf::Protocol;

namespace {

const auto SHORT_TIMEOUT = std::chrono::milliseconds{1500};

///
/// @brief A TCP peer that accepts connections and then misbehaves in a chosen, specific way.
///
/// The peer binds to an ephemeral port on the loopback interface, so that concurrent tests never
/// contend for a fixed port. It serves connections until it is destroyed.
///
class FakePeer {
public:
    ///
    /// @brief What the peer does with each connection it accepts.
    ///
    enum class Behaviour {
        CloseImmediately, ///< Accept, then close without reading or replying
        SendGarbage,      ///< Accept, then send bytes that are not a valid ecFlow frame
        StaySilent,       ///< Accept, then hold the connection open without ever replying
        AnswerHttp        ///< Accept, then answer with a well-formed HTTP error response
    };

    explicit FakePeer(Behaviour behaviour)
        : behaviour_(behaviour),
          acceptor_(io_, boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), 0)) {
        port_ = ecf::convert_to<std::string>(acceptor_.local_endpoint().port());
        accept_next();
        worker_ = std::thread([this]() { io_.run(); });
    }

    FakePeer(const FakePeer&)            = delete;
    FakePeer& operator=(const FakePeer&) = delete;
    FakePeer(FakePeer&&)                 = delete;
    FakePeer& operator=(FakePeer&&)      = delete;

    ~FakePeer() {
        // The acceptor, the sockets, and the vector of retained sockets are all used by the worker
        // thread, and none of them is safe to share between threads. The worker is therefore
        // stopped and joined first, and only then are those objects touched from this thread.
        io_.stop();
        if (worker_.joinable()) {
            worker_.join();
        }
        boost::system::error_code ignored;
        acceptor_.close(ignored);
    }

    static std::string host() { return "127.0.0.1"; }
    const std::string& port() const { return port_; }

private:
    void accept_next() {
        auto socket = std::make_shared<boost::asio::ip::tcp::socket>(io_);
        acceptor_.async_accept(*socket, [this, socket](const boost::system::error_code& error) {
            if (error) {
                return; // The acceptor was closed: the peer is going away
            }
            serve(socket);
            accept_next();
        });
    }

    void serve(const std::shared_ptr<boost::asio::ip::tcp::socket>& socket) {
        switch (behaviour_) {
            case Behaviour::CloseImmediately: {
                boost::system::error_code ignored;
                socket->close(ignored);
                break;
            }
            case Behaviour::SendGarbage: {
                // "ZZZZZZZZ" cannot be read as the hexadecimal payload length that the ecFlow
                // framing expects, so the client rejects the reply as undecodable.
                boost::system::error_code ignored;
                boost::asio::write(*socket, boost::asio::buffer(std::string("ZZZZZZZZnot a frame")), ignored);
                socket->close(ignored);
                break;
            }
            case Behaviour::StaySilent: {
                // Retain the socket, so that it stays open, and never reply on it
                held_.push_back(socket);
                break;
            }
            case Behaviour::AnswerHttp: {
                // Read whatever arrives, then answer with a valid HTTP status line. The status is
                // an error, which is exactly the point: an error status still proves that the peer
                // speaks HTTP.
                auto buffer = std::make_shared<std::array<char, 4096>>();
                socket->async_read_some(boost::asio::buffer(*buffer),
                                        [socket, buffer](const boost::system::error_code&, std::size_t) {
                                            static const std::string response = "HTTP/1.1 503 Service Unavailable\r\n"
                                                                                "Content-Length: 0\r\n"
                                                                                "Connection: close\r\n"
                                                                                "\r\n";
                                            boost::system::error_code ignored;
                                            boost::asio::write(*socket, boost::asio::buffer(response), ignored);
                                            socket->close(ignored);
                                        });
                break;
            }
        }
    }

    Behaviour behaviour_;
    boost::asio::io_context io_;
    boost::asio::ip::tcp::acceptor acceptor_;
    std::string port_;
    std::thread worker_;
    std::vector<std::shared_ptr<boost::asio::ip::tcp::socket>> held_;
};

///
/// @brief Provides a port on the loopback interface with nothing listening on it.
///
/// The port is obtained by binding an acceptor and then closing it, which makes the port free
/// again while keeping the chance of a collision negligible.
///
std::string unused_port() {
    boost::asio::io_context io;
    boost::asio::ip::tcp::acceptor acceptor(
        io, boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), 0));
    auto port = ecf::convert_to<std::string>(acceptor.local_endpoint().port());
    acceptor.close();
    return port;
}

///
/// @brief A listener that never accepts, and whose queue of pending connections is full.
///
/// The operating system drops further connection attempts without answering them, which is how a
/// firewall that drops packets looks to a client.
///
class SaturatedListener {
public:
    ///
    /// @brief Starts listening on a kernel-assigned loopback port, and fills the queue of pending connections.
    ///
    /// Connections are attempted, without ever being accepted, until one attempt receives no answer within 200
    /// milliseconds, or until 64 attempts have been made.
    ///
    /// @throws boost::system::system_error if the listening socket cannot be opened, bound, or put in listening
    ///         state
    ///
    SaturatedListener()
        : acceptor_(io_) {
        acceptor_.open(boost::asio::ip::tcp::v4());
        acceptor_.bind(boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), 0));
        acceptor_.listen(1);
        port_ = ecf::convert_to<std::string>(acceptor_.local_endpoint().port());

        // Connect until an attempt is left unanswered, which shows that the queue is full
        for (int i = 0; i < 64 && !saturated_; ++i) {
            auto socket = std::make_shared<boost::asio::ip::tcp::socket>(io_);
            // The handler of the unanswered attempt runs only when the socket is closed, on destruction
            auto completed = std::make_shared<bool>(false);
            socket->async_connect(acceptor_.local_endpoint(),
                                  [completed](const boost::system::error_code&) { *completed = true; });
            io_.restart();
            io_.run_for(std::chrono::milliseconds{200});
            sockets_.push_back(socket);
            saturated_ = !*completed;
        }
    }

    SaturatedListener(const SaturatedListener&)            = delete;
    SaturatedListener& operator=(const SaturatedListener&) = delete;

    ///
    /// @brief Closes the pending connections and the listening socket.
    ///
    /// Runs the handlers left outstanding by the closed connections before the execution context is destroyed.
    ///
    ~SaturatedListener() {
        boost::system::error_code ignored;
        for (auto& socket : sockets_) {
            socket->close(ignored);
        }
        acceptor_.close(ignored);
        io_.restart();
        io_.poll();
    }

    ///
    /// @brief Reports whether the queue of pending connections was filled.
    ///
    /// @return true when a connection attempt was left unanswered, and further attempts are therefore dropped;
    ///         false when every attempt was answered
    ///
    [[nodiscard]] bool saturated() const { return saturated_; }

    ///
    /// @brief Returns the port on which the listener is bound.
    ///
    /// @return The port number, as text
    ///
    [[nodiscard]] const std::string& port() const { return port_; }

private:
    boost::asio::io_context io_;                                         ///< Drives the connection attempts
    boost::asio::ip::tcp::acceptor acceptor_;                            ///< Listens, and never accepts
    std::vector<std::shared_ptr<boost::asio::ip::tcp::socket>> sockets_; ///< The pending connections
    std::string port_;                                                   ///< The bound port, as text
    bool saturated_{false}; ///< Whether a connection attempt was left unanswered
};

/// Runs a plain TCP/IP request against the given endpoint, and returns the resulting diagnosis.
ConnectionDiagnosis run_plain_request(const std::string& host, const std::string& port) {
    ConnectionDiagnosis diagnosis;
    try {
        boost::asio::io_context io;
        Client client(io, std::make_shared<CtsCmd>(CtsCmd::PING), host, port, SHORT_TIMEOUT, &diagnosis);
        io.run();
    }
    catch (const std::exception&) {
        // The transport reports several failures by throwing. The diagnosis outlives the throw,
        // which is the reason the caller owns the storage.
    }
    return diagnosis;
}

/// Runs an HTTP request against the given endpoint, and returns the resulting diagnosis.
ConnectionDiagnosis run_http_request(const std::string& host, const std::string& port) {
    ConnectionDiagnosis diagnosis;
    try {
        HttpClient client(
            std::make_shared<CtsCmd>(CtsCmd::PING), "http", host, port, std::chrono::seconds{2}, &diagnosis);
        client.run();
        ServerReply reply;
        client.handle_server_response(reply, false);
    }
    catch (const std::exception&) {
        // handle_server_response() reports a non-success status by throwing
    }
    return diagnosis;
}

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_ConnectionDiagnosisAgainstPeers)

// The plain TCP/IP transport

///
/// @brief Verifies that a plain client reports a port where nothing listens as a refused connection, without suggesting
///        a protocol mismatch.
///
ECF_TEST_CASE(test_plain_client_reports_nothing_listening_as_a_refused_connection) {
    auto diagnosis = run_plain_request(FakePeer::host(), unused_port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(diagnosis.client_protocol, Protocol::Plain);
    // Nothing accepted the connection, so nothing suggests a protocol mismatch. Reporting one here
    // would send a user chasing a configuration problem instead of starting the server.
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that a plain client reports a peer that accepts and then closes as closed without reply at that
///        endpoint, and suggests a protocol mismatch.
///
ECF_TEST_CASE(test_plain_client_reports_a_peer_that_accepts_and_closes) {
    // This is what an SSL server, and what an HTTP server, both look like to a plain client: the
    // connection is accepted, and then dropped without a reply.
    FakePeer peer(FakePeer::Behaviour::CloseImmediately);

    auto diagnosis = run_plain_request(FakePeer::host(), peer.port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(diagnosis.client_protocol, Protocol::Plain);
    ECF_CHECK_EQUAL(diagnosis.host, FakePeer::host());
    ECF_CHECK_EQUAL(diagnosis.port, peer.port());
    ECF_CHECK(diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that a plain client reports bytes that are not an ecFlow frame as an undecodable reply, and suggests
///        a protocol mismatch.
///
ECF_TEST_CASE(test_plain_client_reports_an_undecodable_reply) {
    FakePeer peer(FakePeer::Behaviour::SendGarbage);

    auto diagnosis = run_plain_request(FakePeer::host(), peer.port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::UndecodableReply);
    ECF_CHECK(diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that a plain client reports a connection attempt that is never answered as unanswered, without
///        suggesting a protocol mismatch.
///
ECF_TEST_CASE(test_plain_client_reports_an_unanswered_connection_attempt) {
    SaturatedListener listener;
    ECF_REQUIREM(listener.saturated(), "unable to fill the queue of pending connections");

    auto diagnosis = run_plain_request(FakePeer::host(), listener.port());

    // The client deadline expires while connecting: nothing accepted the connection, so the
    // diagnosis must not claim that it was accepted, nor suggest a protocol mismatch
    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::ConnectionUnanswered);
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that a plain client reports a peer that accepts and never replies as a timeout, without suggesting a
///        protocol mismatch.
///
ECF_TEST_CASE(test_plain_client_reports_a_silent_peer_as_a_timeout) {
    FakePeer peer(FakePeer::Behaviour::StaySilent);

    auto diagnosis = run_plain_request(FakePeer::host(), peer.port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::Timeout);
    // A peer that holds the connection open may simply be slow, so a timeout is not, on its own,
    // evidence of a mismatch.
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
}

// The HTTP transport

///
/// @brief Verifies that an HTTP client reports a port where nothing listens as a refused connection, without suggesting
///        a protocol mismatch.
///
ECF_TEST_CASE(test_http_client_reports_nothing_listening_as_a_refused_connection) {
    auto diagnosis = run_http_request(FakePeer::host(), unused_port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(diagnosis.client_protocol, Protocol::Http);
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that the timeout of an HTTP client is the one of its command, unless the constructor receives
///        another.
///
ECF_TEST_CASE(test_http_client_uses_the_timeout_of_the_command_unless_given_one) {
    // Constructing the client does not connect, so no peer is needed
    const auto ping = std::make_shared<CtsCmd>(CtsCmd::PING);

    ECF_CHECK(HttpClient(ping, "http", FakePeer::host(), unused_port()).timeout() == ping->timeout());
    ECF_CHECK(HttpClient(ping, "http", FakePeer::host(), unused_port(), std::chrono::seconds{2}).timeout() ==
              std::chrono::seconds{2});
}

///
/// @brief Verifies that an HTTP client reports a peer that accepts and never replies as a timeout, without suggesting a
///        protocol mismatch.
///
ECF_TEST_CASE(test_http_client_reports_a_silent_peer_as_a_timeout) {
    FakePeer peer(FakePeer::Behaviour::StaySilent);

    auto diagnosis = run_http_request(FakePeer::host(), peer.port());

    // The read timed out on a connection that stayed open: the peer neither closed it, nor
    // answered with something other than HTTP, so nothing suggests a protocol mismatch
    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::Timeout);
    ECF_CHECK_EQUAL(diagnosis.client_protocol, Protocol::Http);
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that an HTTP client reports a peer that accepts and then closes as a suspected protocol mismatch,
///        with the protocol of the peer unknown.
///
ECF_TEST_CASE(test_http_client_reports_a_peer_that_does_not_answer_http) {
    // This is what a plain, or an SSL, ecFlow server looks like to an HTTP client. Before the
    // diagnosis existed, this was indistinguishable from nothing listening at all.
    FakePeer peer(FakePeer::Behaviour::CloseImmediately);

    auto diagnosis = run_http_request(FakePeer::host(), peer.port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(diagnosis.client_protocol, Protocol::Http);
    ECF_CHECK(diagnosis.is_protocol_mismatch());
    ECF_CHECK(!diagnosis.peer_protocol.has_value());
}

///
/// @brief Verifies that an HTTP client reports a 503 answer as a rejected request, and records that the peer speaks
///        HTTP.
///
ECF_TEST_CASE(test_http_client_reports_an_http_error_status_as_a_refused_request) {
    FakePeer peer(FakePeer::Behaviour::AnswerHttp);

    auto diagnosis = run_http_request(FakePeer::host(), peer.port());

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::RejectedRequest);
    // The peer answered with a well-formed HTTP response, which settles what it speaks
    ECF_REQUIRE(diagnosis.peer_protocol.has_value());
    ECF_CHECK_EQUAL(diagnosis.peer_protocol.value(), Protocol::Http);
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
}

// The protocol probe

///
/// @brief Verifies that a peer that answers with an HTTP error status is identified by the probe as HTTP, and not as
///        plain TCP/IP.
///
ECF_TEST_CASE(test_the_probe_identifies_a_peer_that_speaks_http) {
    FakePeer peer(FakePeer::Behaviour::AnswerHttp);

    ECF_CHECK(ecf::probes_as_http("http", FakePeer::host(), peer.port(), SHORT_TIMEOUT));
    ECF_CHECK(!ecf::probes_as_plain(FakePeer::host(), peer.port(), SHORT_TIMEOUT));

    auto found = ecf::probe_server_protocol(FakePeer::host(), peer.port(), SHORT_TIMEOUT);
    ECF_REQUIRE(found.has_value());
    ECF_CHECK_EQUAL(found.value(), Protocol::Http);
}

///
/// @brief Verifies that the probe identifies no protocol for a peer that accepts connections and closes them at once.
///
ECF_TEST_CASE(test_the_probe_reports_nothing_for_a_peer_it_cannot_identify) {
    // A peer that accepts and closes speaks none of the four protocols. Answering "unknown" is the
    // required behaviour: naming a protocol here would be a guess, and a wrong diagnosis is worse
    // than an incomplete one.
    FakePeer peer(FakePeer::Behaviour::CloseImmediately);

    ECF_CHECK(!ecf::probes_as_plain(FakePeer::host(), peer.port(), SHORT_TIMEOUT));
    ECF_CHECK(!ecf::probes_as_http("http", FakePeer::host(), peer.port(), SHORT_TIMEOUT));
    ECF_CHECK(!ecf::probes_as_tls(FakePeer::host(), peer.port(), SHORT_TIMEOUT));

    ECF_CHECK(!ecf::probe_server_protocol(FakePeer::host(), peer.port(), SHORT_TIMEOUT).has_value());
}

///
/// @brief Verifies that the probe identifies no protocol for a port where nothing is listening.
///
ECF_TEST_CASE(test_the_probe_reports_nothing_when_nothing_is_listening) {
    const auto port = unused_port();

    ECF_CHECK(!ecf::probes_as_plain(FakePeer::host(), port, SHORT_TIMEOUT));
    ECF_CHECK(!ecf::probes_as_http("http", FakePeer::host(), port, SHORT_TIMEOUT));
    ECF_CHECK(!ecf::probes_as_tls(FakePeer::host(), port, SHORT_TIMEOUT));

    ECF_CHECK(!ecf::probe_server_protocol(FakePeer::host(), port, SHORT_TIMEOUT).has_value());
}

// The explanation, built from what actually happened

///
/// @brief Verifies that the explanation of a connection closed by a peer mentions a protocol mismatch, TCP/IP and the
///        port of the peer.
///
ECF_TEST_CASE(test_the_explanation_of_a_real_failure_names_the_endpoint_and_the_protocol) {
    FakePeer peer(FakePeer::Behaviour::CloseImmediately);

    auto diagnosis         = run_plain_request(FakePeer::host(), peer.port());
    const auto explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Protocol mismatch") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("TCP/IP") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find(peer.port()) != std::string::npos, explanation);
}

// The connect probe

///
/// @brief Verifies that the connect probe reports a port where nothing listens as a refused connection.
///
ECF_TEST_CASE(test_connect_probe_reports_nothing_listening_as_a_refused_connection) {
    ECF_CHECK_EQUAL(ecf::probe_connect(FakePeer::host(), unused_port(), std::chrono::seconds{3}),
                    ConnectionFailure::ConnectionRefused);
}

///
/// @brief Verifies that the connect probe reports no failure for a peer that accepts the connection, even when it never
///        replies.
///
ECF_TEST_CASE(test_connect_probe_reports_an_accepted_connection_as_no_failure) {
    FakePeer peer(FakePeer::Behaviour::StaySilent);

    ECF_CHECK_EQUAL(ecf::probe_connect(FakePeer::host(), peer.port(), std::chrono::seconds{3}),
                    ConnectionFailure::None);
}

///
/// @brief Verifies that the connect probe reports a host name that cannot be resolved as a host resolution failure.
///
ECF_TEST_CASE(test_connect_probe_reports_an_unresolvable_host) {
    ECF_CHECK_EQUAL(ecf::probe_connect("host.invalid", "3141", std::chrono::seconds{3}),
                    ConnectionFailure::HostResolution);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
