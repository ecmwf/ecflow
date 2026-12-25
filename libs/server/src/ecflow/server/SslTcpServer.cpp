// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/server/SslTcpServer.hpp"

#include <functional>
#include <iostream>
#include <utility>

#include "ecflow/core/Log.hpp"
#include "ecflow/server/BaseServer.hpp"
#include "ecflow/server/ServerEnvironment.hpp"

using namespace ecf;

SslTcpServer::SslTcpServer(BaseServer* server, boost::asio::io_context& io, ServerEnvironment& serverEnv)
    : TcpBaseServer(server, io, serverEnv) {
    // The statistics are visible to every client, so they never include the certificate directory
    server_->stats().ECF_SSL_             = serverEnv.openssl().request_summary();
    server_->stats().ECF_SSL_CERTIFICATE_ = serverEnv.openssl().selection_summary();

    serverEnv.openssl().init_for_server();

    start_accept();
}

void SslTcpServer::start_accept() {
    if (serverEnv_.debug()) {
        std::cout << "   SslTcpServer::start_accept()" << std::endl;
    }

    ssl_connection_ptr new_conn =
        std::make_shared<ssl_connection>(std::ref(io_), std::ref(serverEnv_.openssl().context()));
    new_conn->set_max_inbound_size(serverEnv_.limits().request_size);

    acceptor_.async_accept(new_conn->socket_ll(),
                           [this, new_conn](const boost::system::error_code& e) { handle_accept(e, new_conn); });
}

void SslTcpServer::handle_accept(const boost::system::error_code& e, const ssl_connection_ptr& conn) {
    if (serverEnv_.debug()) {
        std::cout << "   SslTcpServer::handle_accept" << std::endl;
    }

    // Check whether the server was stopped by a signal before this completion
    // handler had a chance to run.
    if (!acceptor_.is_open()) {
        if (serverEnv_.debug()) {
            std::cout << "   SslTcpServer::handle_accept:  acceptor is closed, returning" << std::endl;
        }
        return;
    }

    if (!e) {
        // Read and interpret message from the client
        conn->socket().async_handshake(
            boost::asio::ssl::stream_base::server,
            [this, conn](const boost::system::error_code& error) { this->handle_handshake(error, conn); });
    }
    else {
        if (serverEnv_.debug()) {
            std::cout << "   SslTcpServer::handle_accept " << e.message() << std::endl;
        }
        if (e != boost::asio::error::operation_aborted) {
            // An error occurred. Log it
            LogToCout toCoutAsWell;
            LogFlusher logFlusher;
            LOG(Log::ERR, "   SslTcpServer::handle_accept error occurred  " << e.message());
        }
    }

    // Start an accept operation for a new connection.
    // *NOTE* previously we had *ONLY* called this if there was no errors
    //        However this would means that server would run out work.
    //        When there were errors.!
    // Moved here to follow the examples used in ASIO.
    // However can this get into an infinite loop ???
    start_accept();
}

void SslTcpServer::handle_handshake(const boost::system::error_code& e, const ssl_connection_ptr& new_conn) {
    if (serverEnv_.debug()) {
        std::cout << "   SslTcpServer::handle_handshake" << std::endl;
    }

    if (!e) {
        // Successfully accepted a new connection. Determine what the
        // client sent to us. The connection::async_read() function will
        // automatically. serialise the inbound_request_ data structure for us.
        new_conn->async_read(inbound_request_, [this, new_conn](const boost::system::error_code& error) {
            this->handle_read(error, new_conn);
        });
    }
    else {
        // An error occurred.
        LogToCout toCoutAsWell;
        LOG(Log::ERR, "SslTcpServer::handle_handshake: " << e.message());
    }
}

void SslTcpServer::handle_read(const boost::system::error_code& e, const ssl_connection_ptr& conn) {
    /// Handle completion of a write operation.
    // **********************************************************************************
    // This function *must* finish with write, otherwise it ends up being called recursively
    // ***********************************************************************************
    if (!e) {

        handle_request(); // populates outbound_response_

        // Always *Reply* back to the client, Otherwise client will get EOF
        conn->async_write(outbound_response_,
                          [this, conn](const boost::system::error_code& error) { this->handle_write(error, conn); });
    }
    else {
        handle_read_error(e); // populates outbound_response_
        conn->async_write(outbound_response_,
                          [this, conn](const boost::system::error_code& error) { this->handle_write(error, conn); });
    }
}

void SslTcpServer::handle_write(const boost::system::error_code& e, ssl_connection_ptr conn) {
    // Handle completion of a write operation.
    // Nothing to do. The socket will be closed automatically when the last
    // reference to the connection object goes away.
    if (serverEnv_.debug()) {
        std::cout << "   SslTcpServer::handle_write: client request " << inbound_request_ << " replying with  "
                  << outbound_response_ << std::endl;
    }

    if (e) {
        LogFlusher logFlusher;
        ecf::LogToCout logToCout;
        log(Log::ERR, MESSAGE("SslTcpServer::handle_write: " << e.message() << " : for request " << inbound_request_));
        return;
    }

    // Do any necessary clean up after outbound_response_  has run. i.e like re-claiming memory
    outbound_response_.cleanup();

    (void)shutdown_socket(std::move(conn), "SslTcpServer::handle_write:");

    // If asked to terminate we do it here rather than in handle_read.
    // So that we have responded to the client.
    // *HOWEVER* only do this if the request was successful.
    //           we do this by checking that the out bound response was ok
    //           i.e a read only user should not be allowed to terminate server.
    handle_terminate_request();
}
