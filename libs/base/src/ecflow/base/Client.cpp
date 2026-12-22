// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/Client.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "ecflow/base/ConnectionFailureMapping.hpp"
#include "ecflow/base/SocketRegistration.hpp"
#include "ecflow/base/stc/StcCmd.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Message.hpp"

#ifdef DEBUG_PERF
    #include "ecflow/core/DebugPerf.hpp"
#endif

// #define DEBUG_CLIENT 1;

/// The timeout will typically happen when the server has died, but socket is still open
/// If we do not have a timeout, it will hang indefinitely

/// Constructor starts the asynchronous connect operation.
Client::Client(boost::asio::io_context& io,
               const Cmd_ptr& cmd_ptr,
               const std::string& host,
               const std::string& port,
               time_duration_t timeout,
               ecf::ConnectionDiagnosis* diagnosis)
    : stopped_(false),
      host_(host),
      port_(port),
      connection_(io),
      deadline_(io),
      timeout_(timeout),
      diagnosis_(diagnosis ? *diagnosis : owned_diagnosis_) {
    diagnosis_.clear();
    diagnosis_.client_protocol = ecf::Protocol::Plain;
    diagnosis_.host            = host_;
    diagnosis_.port            = port_;

    /// Avoid sending a NULL request to the server
    if (!cmd_ptr.get()) {
        throw std::runtime_error("Client::Client: No request specified !");
    }

    // The timeout can be set externally for testing.
    // When the timeout is not set it is obtained from the command.
    // The timeout is defined per command -- this allows, for example, loading the definition to have a longer timeout
    // than ping.
    if (time_duration_t{0} == timeout_) {
        timeout_ = cmd_ptr->timeout();
    }

#ifdef DEBUG_CLIENT
    std::cout << "   Client::Client() timeout(" << timeout_ << ") " << host_ << ":" << port_ << " ";
    cmd_ptr->print(std::cout);
    std::cout << std::endl;
#endif

    outbound_request_.set_cmd(cmd_ptr);

    // Host name resolution is performed using a resolver, where host and service
    // names(or ports) are looked up and converted into one or more end points
    auto resolver = resolver_t(io);
    boost::system::error_code resolve_error;
    auto results = resolver.resolve(host_, port_, resolve_error);
    if (resolve_error) {
        record_failure(ecf::classify_connect_error(resolve_error), resolve_error.message());
        throw std::runtime_error(MESSAGE("Client::Client: unable to resolve " << host_ << ":" << port_ << " ( "
                                                                              << resolve_error.message() << " )"));
    }
    auto endpoints_iterator = results.begin();

    // The list of end points obtained could contain both IPv4 and IPv6 end points,
    // so a program may try each of them until it finds one that works.
    // This keeps the Client program independent of a specific IP version.
    start(endpoints_iterator);
}

Client::~Client() {
#ifdef DEBUG_CLIENT
    std::cout << "   Client::~Client(): connection_.socket().is_open()=" << connection_.socket().is_open() << std::endl;
#endif
}

/// Private ==============================================================================

void Client::collect_connect_error(const boost::system::error_code& error) {
    // Depending on the configuration, a host name such as "localhost" may resolve to several endpoints,
    // and these endpoints do not all fail the  same way:
    //  - one may refuse the connection;
    //  - while another might be not assignable at all.
    //
    // Reporting whichever endpoint happened to be tried last would makes the diagnosis depend on the order
    // the resolver returned them in, which differs between machines.
    //
    // The first error that says something specific is kept instead, and never replaced by a later vague one.
    if (auto failure = ecf::classify_connect_error(error); ecf::supersedes(connect_failure_, failure)) {
        connect_failure_ = failure;
        connect_detail_  = error.message();
    }
}

void Client::record_failure(ecf::ConnectionFailure failure, const std::string& detail) {
    diagnosis_.client_protocol = ecf::Protocol::Plain;
    diagnosis_.failure         = failure;
    diagnosis_.host            = host_;
    diagnosis_.port            = port_;
    diagnosis_.detail          = detail;
    // A peer that accepted the connection is listening; a failure after that point is consistent
    // with the peer speaking another protocol.
    diagnosis_.protocol_mismatch_suspected = ecf::suggests_protocol_mismatch(failure);
}

// This function terminates all the actors to shut down the connection. It
// may be called by the user of the client class, or by the class itself in
// response to graceful termination or an unrecoverable error.
void Client::start(endpoints_iterator_t endpoints_iterator) {
    // Start the connect actor.
    start_connect(std::move(endpoints_iterator));

    // Start the deadline actor. You will note that we are not setting any
    // particular deadline here. Instead, the connect and input actors will
    // update the deadline prior to each asynchronous operation.
    deadline_.async_wait([this](const boost::system::error_code&) { check_deadline(); });
}

bool Client::start_connect(const endpoints_iterator_t& endpoints_iterator) {
    if (endpoints_iterator != endpoints_iterator_t()) {
#ifdef DEBUG_CLIENT
        std::cout << "   Client::start_connect: Trying " << endpoints_iterator->endpoint() << "..." << std::endl;
#endif

        // expires_from_now cancels any pending asynchronous waits, and returns the number of asynchronous waits that
        // were cancelled. If it returns 0 then you were too late and the wait handler has already been executed, or
        // will soon be executed. If it returns 1 then the wait handler was successfully cancelled.

        // Set a deadline for the connect operation.
        deadline_.expires_after(timeout_);

        auto endpoint = endpoints_iterator->endpoint();
        connection_.socket_ll().async_connect(endpoint,
                                              [this, endpoints_iterator](const boost::system::error_code& error) {
                                                  this->handle_connect(error, endpoints_iterator);
                                              });
    }
    else {
        // ran out of end points
        return false;
    }
    return true;
}

void Client::handle_connect(const boost::system::error_code& e, endpoints_iterator_t endpoints_iterator) {
#ifdef DEBUG_CLIENT
    std::cout << "   Client::handle_connect stopped_=" << stopped_ << std::endl;
#endif

    if (stopped_) {
        return;
    }

    // The async_connect() function automatically opens the socket at the start
    // of the asynchronous operation. If the socket is closed at this time then
    // the timeout handler must have run first.
    if (!connection_.socket_ll().is_open()) {
#ifdef DEBUG_CLIENT
        std::cout << "   Client::handle_connect: *Connect timeout*:  Trying next end point" << std::endl;
#endif
        // Try the next available end point.
        if (!start_connect(++endpoints_iterator)) {
            // Ran out of end points, An error occurred
            stop();
            if (e) {
                collect_connect_error(e);
                record_failure(connect_failure_, connect_detail_);
            }
            else {
                record_failure(ecf::ConnectionFailure::ConnectionUnanswered, "connect timed out");
            }
            throw std::runtime_error(MESSAGE("Client::handle_connect: Ran out of end points : connection error ( "
                                             << (e ? e.message() : "n/a") << " ) for request( " << outbound_request_
                                             << " ) on " << host_ << ":" << port_));
        }
    }
    else if (e) {

#ifdef DEBUG_CLIENT
        std::cout << "   Client::handle_connect Connect error: " << e.message() << " . Trying next end point"
                  << std::endl;
#endif

        collect_connect_error(e);

        // Some kind of error. We need to close the socket used in the previous connection attempt
        // before starting a new one.
        connection_.socket_ll().close();

        // Try the next end point.
        if (!start_connect(++endpoints_iterator)) {
            // Ran out of end points. An error occurred.
            stop();
            record_failure(connect_failure_, connect_detail_);
            throw std::runtime_error(MESSAGE("Client::handle_connect: Ran out of end points: connection error( "
                                             << e.message() << " ) for request( " << outbound_request_ << " ) on "
                                             << host_ << ":" << port_));
        }
    }
    else {
#ifdef DEBUG_CLIENT
        std::cout << "   Client::handle_connect **Successfully** established connection to the server: Sending Out "
                     "bound request = "
                  << outbound_request_ << std::endl;
#endif

        // The socket may have been replaced while connecting (e.g. by proxychains)
        if (const auto error =
                ecf::reregister_socket(connection_.socket_ll(), endpoints_iterator->endpoint().protocol())) {
            handle_connect(error, std::move(endpoints_iterator)); // The socket is closed: try the next end point
            return;
        }

        // **Successfully** established connection to the server
        connected_ = true;

        // Start operation to *SEND* a request to the server
        start_write();
    }
}

void Client::start_write() {
    // expires_from_now cancels any pending asynchronous waits, and returns the number of asynchronous waits that were
    // cancelled. If it returns 0 then you were too late and the wait handler has already been executed, or will soon be
    // executed. If it returns 1 then the wait handler was successfully cancelled.

    // Set a deadline for the write operation.
    deadline_.expires_after(timeout_);

    connection_.async_write(outbound_request_,
                            [this](const boost::system::error_code& error) { this->handle_write(error); });
}

void Client::handle_write(const boost::system::error_code& e) {
#ifdef DEBUG_CLIENT
    std::cout << "   Client::handle_write stopped_ = " << stopped_ << std::endl;
#endif
    if (stopped_) {
        return;
    }

    if (!e) {

#ifdef DEBUG_CLIENT
        std::cout << "   Client::handle_write OK: Check for server reply" << std::endl;
#endif
        // Check to see if the server was happy with our request.
        // If all is OK, the server may choose not to reply(cuts down on network traffic)
        // In which case handle_read will get an End of File error.
        start_read();
    }
    else {

        // An error occurred.
        stop();

        record_failure(ecf::classify_read_error(e), e.message());
        throw std::runtime_error(MESSAGE("Client::handle_write: error (" << e.message() << " ) for request( "
                                                                         << outbound_request_ << " ) on " << host_
                                                                         << ":" << port_));
    }

    // Nothing to do. The socket will be closed automatically when the last
    // reference to the connection object goes away.
}

void Client::start_read() {
    // expires_from_now cancels any pending asynchronous waits, and returns the number of asynchronous waits that were
    // cancelled. If it returns 0 then you were too late and the wait handler has already been executed, or will soon be
    // executed. If it returns 1 then the wait handler was successfully cancelled.

    // Set a deadline for the read operation.
    deadline_.expires_after(timeout_);

    connection_.async_read(inbound_response_,
                           [this](const boost::system::error_code& error) { this->handle_read(error); });
}

void Client::handle_read(const boost::system::error_code& e) {
#ifdef DEBUG_CLIENT
    std::cout << "   Client::handle_read stopped_ = " << stopped_ << std::endl;
#endif
    if (stopped_) {
        return;
    }

    // close socket, & cancel timer.
    stop();

    if (!e) {
#ifdef DEBUG_CLIENT
        std::cout << "   Client::handle_read OK \n";
        std::cout << "      outbound_request_ = " << outbound_request_ << "\n";
        std::cout << "      inbound_response_ = " << inbound_response_ << "\n";
#endif
        /// ***********************************************************
        /// ClientInvoker will call back, to handle_server_response.
        /// ***********************************************************
        // Successfully handled request
    }
    else {
        //
        // A connection error occurred. EOF
        //   - In cases where ( to cut down network traffic),
        //     the server does a shutdown/closes the socket without replying we will get End of File error.
        //   - if we have a NONSSL client talking to SSL server, the SSL server will not reply, we will get End of File
        //   error.
        //
        // i.e. client requests a response from the server, and it does not reply(or replies with shutdown/close)
        // In both cases we will treat as an error

        if (e.value() == boost::asio::error::eof) {
#ifdef DEBUG_CLIENT
            std::cout << "   Client::handle_read: End of File (server did not reply or mixing ssl and non-ssl)"
                      << std::endl;
#endif
            record_failure(ecf::ConnectionFailure::ClosedWithoutReply, e.message());
            inbound_response_.set_cmd(std::make_shared<StcCmd>(StcCmd::END_OF_FILE));
            return;
        }

        // If we get back Invalid argument it means server could *NOT* decode client message, and, the client
        // could not decode server reply
        //   - Could be boost version of client/server are incompatible
        //   - 4 series ecflow cannot talk to 5 series ecflow or vice versa
        // We treat this specially
        if (e.value() == boost::asio::error::invalid_argument) {
#ifdef DEBUG_CLIENT
            std::cout
                << "   Client::handle_read: Server replied with invalid argument (i.e could not decode client message) "
                << std::endl;
#endif
            record_failure(ecf::ConnectionFailure::UndecodableReply, e.message());
            inbound_response_.set_cmd(std::make_shared<StcCmd>(StcCmd::INVALID_ARGUMENT));
            return;
        }

        record_failure(ecf::classify_read_error(e), e.message());
        throw std::runtime_error(MESSAGE("Client::handle_read: connection error( "
                                         << e.message() << " ) for request( " << outbound_request_ << " ) on " << host_
                                         << ":" << port_));
    }

    // Since we are not starting a new operation the io_context will run out of
    // work to do and the Client will exit.
}

void Client::stop() {
    stopped_ = true;
    connection_.socket_ll().close();
    deadline_.cancel();
}

/// Handle completion of a write operation.
/// Handle completion of a read operation.
bool Client::handle_server_response(ServerReply& server_reply, bool debug) const {
#ifdef DEBUG_PERF
    ecf::ScopedDurationTimer timer("  Client::handle_server_response");
#endif
    if (debug) {
        std::cout << "  Client::handle_server_response" << std::endl;
    }
    server_reply.set_host_port(host_, port_); // client context, needed by some commands, i.e. SServerLoadCmd
    server_reply.set_diagnosis(diagnosis_);
    return inbound_response_.handle_server_response(server_reply, outbound_request_.get_cmd(), debug);
}

void Client::check_deadline() {
#ifdef DEBUG_CLIENT
    std::cout << "   Client::check_deadline stopped_=" << stopped_ << " expires("
              << to_simple_string(deadline_.expires_at()) << ") time now("
              << to_simple_string(boost::asio::deadline_timer::traits_type::now()) << ")" << std::endl;
#endif
    if (stopped_) {
        return;
    }

    // Check whether the deadline has passed. We compare the deadline against
    // the current time since a new asynchronous operation may have moved the
    // deadline before this actor had a chance to run.
    if (deadline_.expiry() <= boost::asio::chrono::system_clock::now()) {
#ifdef DEBUG_CLIENT
        std::cout << "   Client::check_deadline timed out" << std::endl;
#endif

        // The deadline has passed. The socket is closed so that any outstanding
        // asynchronous operations are cancelled.
        stop();

        record_failure(connected_ ? ecf::ConnectionFailure::Timeout : ecf::ConnectionFailure::ConnectionUnanswered,
                       MESSAGE("timed out after " << timeout_.count() << "ms"));
        throw std::runtime_error(MESSAGE("Client::check_deadline: timed out after "
                                         << timeout_.count() << "ms for request( " << outbound_request_ << " ) on "
                                         << host_ << ":" << port_));
    }

    // Put the actor back to sleep.
    deadline_.async_wait([this](const boost::system::error_code&) { check_deadline(); });
}
