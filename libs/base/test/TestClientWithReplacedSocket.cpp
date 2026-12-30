// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <atomic>
#include <chrono>
#include <dlfcn.h>
#include <fcntl.h>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>

#include <boost/asio.hpp>
#include <sys/socket.h>

#include "ecflow/base/Client.hpp"
#include "ecflow/base/ConnectionDiagnosis.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"
#ifdef ECF_OPENSSL
    #include "ecflow/base/SslClient.hpp"
#endif
#include "ecflow/base/cts/user/CtsCmd.hpp"

///
/// \brief Tests that a client receives the reply of the peer when its socket is replaced while connecting
///
/// This is what proxychains does: it intercepts connect(), opens a connection of its own through the proxy, and
/// replaces the socket of the application by that connection, using dup2(). The tests do the same, without a proxy:
/// connect() is defined by this program, and connects the replacement directly to the peer.
///
/// The peer replies only after a delay, so that the client has to wait for the reply to arrive. When the client
/// waits on the original socket, as epoll does on Linux, the reply is never noticed, and the request times out.
///

using ecf::ConnectionDiagnosis;
using ecf::ConnectionFailure;

namespace {

std::atomic<bool> replace_sockets{false}; ///< Whether connect() replaces the socket
std::atomic<int> replaced_sockets{0};     ///< The number of sockets replaced so far

///
/// @brief Replaces the socket given to connect(), for as long as the object exists.
///
class ReplaceSockets {
public:
    ReplaceSockets() {
        replaced_sockets = 0;
        replace_sockets  = true;
    }
    ~ReplaceSockets() { replace_sockets = false; }

    ReplaceSockets(const ReplaceSockets&)            = delete;
    ReplaceSockets& operator=(const ReplaceSockets&) = delete;
};

///
/// @brief A TCP peer that waits for a request, and answers it, after a delay, with bytes that no client can decode.
///
/// A reply that cannot be decoded is enough to establish that the client received it. The peer binds to an
/// ephemeral port on the loopback interface, and serves a single connection.
///
class LatePeer {
public:
    LatePeer()
        : acceptor_(io_, boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), 0)),
          port_(std::to_string(acceptor_.local_endpoint().port())),
          socket_(io_),
          delay_(io_) {
        acceptor_.async_accept(socket_, [this](const boost::system::error_code& error) {
            if (!error) {
                reply_to_request();
            }
        });
        worker_ = std::thread([this]() { io_.run(); });
    }

    ~LatePeer() {
        io_.stop();
        worker_.join();
    }

    LatePeer(const LatePeer&)            = delete;
    LatePeer& operator=(const LatePeer&) = delete;

    static std::string host() { return "127.0.0.1"; }
    const std::string& port() const { return port_; }

private:
    void reply_to_request() {
        socket_.async_read_some(boost::asio::buffer(request_), [this](const boost::system::error_code&, std::size_t) {
            delay_.expires_after(std::chrono::milliseconds{200});
            delay_.async_wait([this](const boost::system::error_code&) {
                // The connection is kept open: only the reply can be noticed by the client
                boost::system::error_code ignored;
                boost::asio::write(socket_, boost::asio::buffer(std::string("ZZZZZZZZnot a frame")), ignored);
            });
        });
    }

    boost::asio::io_context io_;
    boost::asio::ip::tcp::acceptor acceptor_;
    std::string port_;
    boost::asio::ip::tcp::socket socket_;
    boost::asio::steady_timer delay_;
    std::array<char, 4096> request_{};
    std::thread worker_;
};

const auto TIMEOUT = std::chrono::seconds{3};

/// Runs a request against the given peer, over plain TCP/IP, and returns the resulting diagnosis.
ConnectionDiagnosis run_plain_request(const LatePeer& peer) {
    ConnectionDiagnosis diagnosis;
    try {
        boost::asio::io_context io;
        Client client(io, std::make_shared<CtsCmd>(CtsCmd::PING), LatePeer::host(), peer.port(), TIMEOUT, &diagnosis);
        io.run();
    }
    catch (const std::exception&) {
        // The failure is reported by the diagnosis, which outlives the throw
    }
    return diagnosis;
}

#ifdef ECF_OPENSSL
/// Runs a request against the given peer, over SSL, and returns the resulting diagnosis.
ConnectionDiagnosis run_ssl_request(const LatePeer& peer) {
    ConnectionDiagnosis diagnosis;
    try {
        boost::asio::io_context io;
        boost::asio::ssl::context context(boost::asio::ssl::context::tls_client);
        SslClient client(
            io, context, std::make_shared<CtsCmd>(CtsCmd::PING), LatePeer::host(), peer.port(), TIMEOUT, &diagnosis);
        io.run();
    }
    catch (const std::exception&) {
        // The failure is reported by the diagnosis, which outlives the throw
    }
    return diagnosis;
}
#endif

} // namespace

///
/// @brief Replaces connect() for the whole test program; forwards to the system unless a test asks otherwise.
///
/// @param[in] descriptor The socket to connect
/// @param[in] address    The address of the peer
/// @param[in] length     The size of the address, in bytes
/// @return 0 on success; -1 on error, with errno set.
///
extern "C" int connect(int descriptor, const struct sockaddr* address, socklen_t length) {
    using connect_t                  = int (*)(int, const struct sockaddr*, socklen_t);
    static const auto system_connect = reinterpret_cast<connect_t>(::dlsym(RTLD_NEXT, "connect"));

    if (!replace_sockets) {
        return system_connect(descriptor, address, length);
    }

    const int flags       = ::fcntl(descriptor, F_GETFL, 0);
    const int replacement = ::socket(address->sa_family, SOCK_STREAM, 0);
    if (replacement == -1) {
        return -1;
    }
    if (system_connect(replacement, address, length) == -1 || ::dup2(replacement, descriptor) == -1) {
        ::close(replacement);
        return -1;
    }
    ::close(replacement);
    ::fcntl(descriptor, F_SETFL, flags);
    ++replaced_sockets;
    return 0;
}

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_ClientWithReplacedSocket)

///
/// @brief Verifies that a plain client notices a delayed reply on its own socket, and reports it as undecodable instead
///        of timing out.
///
ECF_TEST_CASE(test_plain_client_receives_the_reply_on_the_original_socket) {
    LatePeer peer;
    const auto diagnosis = run_plain_request(peer);

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::UndecodableReply);
}

///
/// @brief Verifies that a plain client still notices a delayed reply, reported as undecodable, when its socket is
///        replaced during connect.
///
ECF_TEST_CASE(test_plain_client_receives_the_reply_on_a_replaced_socket) {
    LatePeer peer;
    ReplaceSockets replace;
    const auto diagnosis = run_plain_request(peer);

    ECF_REQUIRE_EQUAL(replaced_sockets.load(), 1);
    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::UndecodableReply);
}

#ifdef ECF_OPENSSL

///
/// @brief Verifies that an SSL client notices a delayed reply that is not TLS on its own socket, and reports a failed
///        handshake.
///
ECF_TEST_CASE(test_ssl_client_receives_the_reply_on_the_original_socket) {
    LatePeer peer;
    const auto diagnosis = run_ssl_request(peer);

    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::HandshakeFailed);
}

///
/// @brief Verifies that an SSL client still notices a delayed reply that is not TLS, reported as a failed handshake,
///        when its socket is replaced during connect.
///
ECF_TEST_CASE(test_ssl_client_receives_the_reply_on_a_replaced_socket) {
    LatePeer peer;
    ReplaceSockets replace;
    const auto diagnosis = run_ssl_request(peer);

    ECF_REQUIRE_EQUAL(replaced_sockets.load(), 1);
    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::HandshakeFailed);
}
#endif

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
