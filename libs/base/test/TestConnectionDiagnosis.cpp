// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <boost/asio/error.hpp>

#include "ecflow/test/scaffold/UnitTest.hpp"

#ifdef ECF_OPENSSL
    #include <boost/asio/ssl/error.hpp>
    #include <openssl/err.h>
    #include <openssl/ssl.h>
#endif

#include "ecflow/base/ConnectionDiagnosis.hpp"
#include "ecflow/base/ConnectionFailureMapping.hpp"
#include "ecflow/base/HttpClient.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/base/stc/ErrorCmd.hpp"

///
/// \brief Tests the structured diagnosis of a failed client/server exchange
///
/// The tests below cover the pure parts of the mechanism: the value semantics of
/// ecf::ConnectionDiagnosis, the mapping of transport errors onto ecf::ConnectionFailure, and the
/// wording produced by ecf::explain(). The behaviour of the transports themselves is covered by
/// TestConnectionDiagnosisAgainstPeers.cpp.
///

using ecf::ConnectionDiagnosis;
using ecf::ConnectionFailure;
using ecf::Protocol;

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_ConnectionDiagnosis)

// Value semantics

///
/// @brief Verifies that a default diagnosis is successful, with no peer protocol, no suspected mismatch, and empty
///        host, port and detail.
///
ECF_TEST_CASE(test_default_diagnosis_records_no_failure) {
    ConnectionDiagnosis diagnosis;

    ECF_CHECK(diagnosis.ok());
    ECF_CHECK(!diagnosis.is_protocol_mismatch());
    ECF_CHECK(!diagnosis.peer_protocol.has_value());
    ECF_CHECK_EQUAL(diagnosis.failure, ConnectionFailure::None);
    ECF_CHECK(diagnosis.host.empty());
    ECF_CHECK(diagnosis.port.empty());
    ECF_CHECK(diagnosis.detail.empty());
}

///
/// @brief Verifies that clearing a diagnosis of a failure resets every field, including the client protocol, to its
///        default.
///
ECF_TEST_CASE(test_clear_restores_the_default_state) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol             = Protocol::Https;
    diagnosis.failure                     = ConnectionFailure::HandshakeFailed;
    diagnosis.peer_protocol               = Protocol::Plain;
    diagnosis.protocol_mismatch_suspected = true;
    diagnosis.host                        = "somewhere";
    diagnosis.port                        = "3141";
    diagnosis.detail                      = "something went wrong";

    diagnosis.clear();

    ECF_CHECK(diagnosis.ok());
    ECF_CHECK(!diagnosis.peer_protocol.has_value());
    ECF_CHECK(!diagnosis.protocol_mismatch_suspected);
    ECF_CHECK_EQUAL(diagnosis.client_protocol, Protocol::Plain);
    ECF_CHECK(diagnosis.host.empty());
    ECF_CHECK(diagnosis.port.empty());
    ECF_CHECK(diagnosis.detail.empty());
}

// The distinction between a suspected and an established mismatch

///
/// @brief Verifies that a suspected mismatch counts as a protocol mismatch while the protocol of the peer is unknown.
///
ECF_TEST_CASE(test_mismatch_is_suspected_when_the_peer_protocol_is_unknown) {
    ConnectionDiagnosis diagnosis;
    diagnosis.failure                     = ConnectionFailure::ClosedWithoutReply;
    diagnosis.protocol_mismatch_suspected = true;

    ECF_CHECK(diagnosis.is_protocol_mismatch());
}

///
/// @brief Verifies that a known peer protocol decides whether there is a mismatch, whatever was suspected at the time
///        of the failure.
///
ECF_TEST_CASE(test_a_determined_peer_protocol_settles_the_question) {
    // The peer was determined to speak what the client speaks: whatever the transport suspected,
    // the failure is not a protocol mismatch.
    ConnectionDiagnosis agreeing;
    agreeing.client_protocol             = Protocol::Plain;
    agreeing.peer_protocol               = Protocol::Plain;
    agreeing.protocol_mismatch_suspected = true;
    agreeing.failure                     = ConnectionFailure::ClosedWithoutReply;

    ECF_CHECK(!agreeing.is_protocol_mismatch());

    // The peer was determined to speak something else: it is a mismatch, even though nothing was
    // suspected at the time of the failure.
    ConnectionDiagnosis differing;
    differing.client_protocol             = Protocol::Plain;
    differing.peer_protocol               = Protocol::Ssl;
    differing.protocol_mismatch_suspected = false;
    differing.failure                     = ConnectionFailure::ClosedWithoutReply;

    ECF_CHECK(differing.is_protocol_mismatch());
}

// Error classification: connect

///
/// @brief Verifies that connect errors are classified as host resolution, refused, unanswered or other failures, and
///        success as no failure.
///
ECF_TEST_CASE(test_connect_errors_are_classified) {
    using namespace boost::asio;

    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::host_not_found), ConnectionFailure::HostResolution);
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::host_not_found_try_again), ConnectionFailure::HostResolution);
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::service_not_found), ConnectionFailure::HostResolution);

    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::connection_refused), ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::host_unreachable), ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::network_unreachable), ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::network_down), ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::address_family_not_supported),
                    ConnectionFailure::ConnectionRefused);
    // Reported by an IPv6 loopback endpoint on a host with no IPv6 configured, which is how a
    // stopped server presents itself on some machines
    ECF_CHECK_EQUAL(
        ecf::classify_connect_error(boost::system::errc::make_error_code(boost::system::errc::address_not_available)),
        ConnectionFailure::ConnectionRefused);

    // The operating system gave up waiting for an answer to the connection attempt
    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::timed_out), ConnectionFailure::ConnectionUnanswered);

    ECF_CHECK_EQUAL(ecf::classify_connect_error(error::access_denied), ConnectionFailure::Other);

    // A success code is never a failure
    ECF_CHECK_EQUAL(ecf::classify_connect_error(boost::system::error_code{}), ConnectionFailure::None);
}

// Error classification: read

///
/// @brief Verifies that read errors are classified as closed without reply, undecodable reply, timeout or other
///        failures, and success as no failure.
///
ECF_TEST_CASE(test_read_errors_are_classified) {
    using namespace boost::asio;

    // The whole point of the exercise: a peer that accepts and then closes is reported as such,
    // whichever of the three shapes the close takes.
    ECF_CHECK_EQUAL(ecf::classify_read_error(error::eof), ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(ecf::classify_read_error(error::connection_reset), ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(ecf::classify_read_error(error::broken_pipe), ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(ecf::classify_read_error(error::connection_aborted), ConnectionFailure::ClosedWithoutReply);

    ECF_CHECK_EQUAL(ecf::classify_read_error(error::invalid_argument), ConnectionFailure::UndecodableReply);
    ECF_CHECK_EQUAL(ecf::classify_read_error(error::message_size), ConnectionFailure::UndecodableReply);

    ECF_CHECK_EQUAL(ecf::classify_read_error(error::timed_out), ConnectionFailure::Timeout);
    ECF_CHECK_EQUAL(ecf::classify_read_error(error::operation_aborted), ConnectionFailure::Timeout);

    ECF_CHECK_EQUAL(ecf::classify_read_error(error::no_buffer_space), ConnectionFailure::Other);

    ECF_CHECK_EQUAL(ecf::classify_read_error(boost::system::error_code{}), ConnectionFailure::None);
}

///
/// @brief Verifies that a connect failure replaces the recorded one only when none is recorded, or when a specific
///        failure follows an unspecific one.
///
ECF_TEST_CASE(test_the_reported_connect_failure_does_not_depend_on_the_endpoint_order) {
    using ecf::supersedes;

    // Nothing recorded yet: anything observed is an improvement
    ECF_CHECK(supersedes(ConnectionFailure::None, ConnectionFailure::Other));
    ECF_CHECK(supersedes(ConnectionFailure::None, ConnectionFailure::ConnectionRefused));

    // A failure that says nothing gives way to one that says something
    ECF_CHECK(supersedes(ConnectionFailure::Other, ConnectionFailure::ConnectionRefused));
    ECF_CHECK(supersedes(ConnectionFailure::Other, ConnectionFailure::Timeout));

    // ... but never the other way round. This is the case that made a stopped server report
    // "an unrecognised reason" on hosts where "localhost" resolves to an endpoint that answers
    // with something other than a refusal, and that endpoint happened to be tried last.
    ECF_CHECK(!supersedes(ConnectionFailure::ConnectionRefused, ConnectionFailure::Other));
    ECF_CHECK(!supersedes(ConnectionFailure::Timeout, ConnectionFailure::Other));

    // Two equally uninformative failures leave the first in place
    ECF_CHECK(!supersedes(ConnectionFailure::Other, ConnectionFailure::Other));

    // A specific failure is not displaced by another specific one: the first endpoint to give a
    // real answer is the one reported
    ECF_CHECK(!supersedes(ConnectionFailure::ConnectionRefused, ConnectionFailure::Timeout));
}

///
/// @brief Verifies that only a close without reply, an undecodable reply and a failed handshake suggest a protocol
///        mismatch.
///
ECF_TEST_CASE(test_only_failures_after_a_successful_connect_suggest_a_mismatch) {
    // A peer that is listening, and then fails to speak the expected protocol
    ECF_CHECK(ecf::suggests_protocol_mismatch(ConnectionFailure::ClosedWithoutReply));
    ECF_CHECK(ecf::suggests_protocol_mismatch(ConnectionFailure::UndecodableReply));
    ECF_CHECK(ecf::suggests_protocol_mismatch(ConnectionFailure::HandshakeFailed));

    // Nothing is listening, or the peer is listening and speaking correctly
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::None));
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::HostResolution));
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::ConnectionRefused));
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::ConnectionUnanswered));
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::Timeout));
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::RejectedRequest));
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::Other));

    // A rejected certificate proves the peer *does* speak TLS, so it is never a mismatch
    ECF_CHECK(!ecf::suggests_protocol_mismatch(ConnectionFailure::CertificateRejected));
}

// Error classification: HTTP

///
/// @brief Verifies the mapping of the httplib errors to connection failures, including a failed read or write as a
///        close without reply.
///
ECF_TEST_CASE(test_httplib_errors_are_classified) {
    using ecf::http::classify_httplib_error;

    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Success), ConnectionFailure::None);

    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Connection), ConnectionFailure::ConnectionRefused);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::BindIPAddress), ConnectionFailure::ConnectionRefused);

    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::ConnectionTimeout), ConnectionFailure::ConnectionUnanswered);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Canceled), ConnectionFailure::Timeout);

    // Connected, then failed while exchanging data: the signature of a peer that is listening but
    // does not speak HTTP.
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Read), ConnectionFailure::ClosedWithoutReply);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Write), ConnectionFailure::ClosedWithoutReply);

    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::SSLConnection), ConnectionFailure::HandshakeFailed);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::SSLLoadingCerts), ConnectionFailure::HandshakeFailed);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::SSLServerVerification),
                    ConnectionFailure::CertificateRejected);

    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Unknown), ConnectionFailure::Other);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::Compression), ConnectionFailure::Other);
    ECF_CHECK_EQUAL(classify_httplib_error(httplib::Error::ExceedRedirectCount), ConnectionFailure::Other);
}

// Error classification: TLS handshake

#ifdef ECF_OPENSSL

///
/// @brief Verifies that TLS verification and unknown authority errors are classified as a rejected certificate, and
///        other handshake errors as a failed handshake.
///
ECF_TEST_CASE(test_a_rejected_certificate_is_told_apart_from_a_peer_that_does_not_speak_tls) {
    // A peer that closes the connection, or answers in plaintext, during the handshake
    ECF_CHECK_EQUAL(ecf::classify_handshake_error(boost::asio::error::eof), ConnectionFailure::HandshakeFailed);
    ECF_CHECK_EQUAL(ecf::classify_handshake_error(boost::asio::error::connection_reset),
                    ConnectionFailure::HandshakeFailed);

    // A peer that does speak TLS, but presents a certificate this client does not trust. Misreading
    // this as a protocol mismatch is precisely the defect this separation exists to prevent.
    boost::system::error_code verification_failed(ERR_PACK(ERR_LIB_SSL, 0, SSL_R_CERTIFICATE_VERIFY_FAILED),
                                                  boost::asio::error::get_ssl_category());
    ECF_CHECK_EQUAL(ecf::classify_handshake_error(verification_failed), ConnectionFailure::CertificateRejected);

    boost::system::error_code unknown_ca(ERR_PACK(ERR_LIB_SSL, 0, SSL_R_TLSV1_ALERT_UNKNOWN_CA),
                                         boost::asio::error::get_ssl_category());
    ECF_CHECK_EQUAL(ecf::classify_handshake_error(unknown_ca), ConnectionFailure::CertificateRejected);

    // An SSL-category error that is not about the certificate, such as a plaintext peer
    boost::system::error_code wrong_version(ERR_PACK(ERR_LIB_SSL, 0, SSL_R_WRONG_VERSION_NUMBER),
                                            boost::asio::error::get_ssl_category());
    ECF_CHECK_EQUAL(ecf::classify_handshake_error(wrong_version), ConnectionFailure::HandshakeFailed);

    ECF_CHECK_EQUAL(ecf::classify_handshake_error(boost::system::error_code{}), ConnectionFailure::None);
}

#endif

// The explanation

///
/// @brief Verifies that the explanation of a diagnosis without failure is empty.
///
ECF_TEST_CASE(test_a_successful_exchange_has_nothing_to_explain) {
    ECF_CHECK(ecf::explain(ConnectionDiagnosis{}).empty());
}

///
/// @brief Verifies that the explanation of a mismatch with a known peer protocol names the SSL protocol of the peer,
///        the endpoint and the close without a reply.
///
ECF_TEST_CASE(test_the_explanation_names_both_protocols_and_the_endpoint) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Plain;
    diagnosis.peer_protocol   = Protocol::Ssl;
    diagnosis.failure         = ConnectionFailure::ClosedWithoutReply;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Protocol mismatch") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("TCP/IP") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("TCP/IP with SSL") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("hostname:3141") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("closed it without a reply") != std::string::npos ||
                   explanation.find("closed without a reply") != std::string::npos,
               explanation);
}

///
/// @brief Verifies that the explanation of a suspected mismatch advises using the same protocol, without stating which
///        protocol the peer uses.
///
ECF_TEST_CASE(test_the_explanation_does_not_claim_a_peer_protocol_it_does_not_know) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol             = Protocol::Http;
    diagnosis.failure                     = ConnectionFailure::ClosedWithoutReply;
    diagnosis.protocol_mismatch_suspected = true;
    diagnosis.host                        = "hostname";
    diagnosis.port                        = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Protocol mismatch") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("appears to be using") == std::string::npos, explanation);
    ECF_CHECKM(explanation.find("same protocol") != std::string::npos, explanation);
}

///
/// @brief Verifies that a refused connection is explained as nothing listening at the endpoint, without mentioning a
///        protocol mismatch.
///
ECF_TEST_CASE(test_a_failure_that_is_not_a_mismatch_is_not_reported_as_one) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Plain;
    diagnosis.failure         = ConnectionFailure::ConnectionRefused;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Protocol mismatch") == std::string::npos, explanation);
    ECF_CHECKM(explanation.find("Cannot communicate with the server") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("nothing is listening") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("server is running") != std::string::npos, explanation);
}

///
/// @brief Verifies that an unanswered connection is explained by the lack of an answer and a possible firewall, not as
///        a refusal.
///
ECF_TEST_CASE(test_an_unanswered_connection_is_not_reported_as_refused) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Https;
    diagnosis.failure         = ConnectionFailure::ConnectionUnanswered;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Cannot communicate with the server") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("received no answer") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("firewall") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("refused") == std::string::npos, explanation);
    ECF_CHECKM(explanation.find("nothing is listening") == std::string::npos, explanation);
}

///
/// @brief Verifies that the explanation of a rejected certificate mentions the certificate, and no protocol mismatch.
///
ECF_TEST_CASE(test_a_rejected_certificate_advises_about_certificates_not_about_protocols) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Ssl;
    diagnosis.peer_protocol   = Protocol::Ssl;
    diagnosis.failure         = ConnectionFailure::CertificateRejected;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Protocol mismatch") == std::string::npos, explanation);
    ECF_CHECKM(explanation.find("certificate") != std::string::npos, explanation);
}

///
/// @brief Verifies that a request rejected by the server is explained as refused, not as a mismatch or a failure to
///        communicate.
///
ECF_TEST_CASE(test_a_refused_request_is_not_reported_as_a_failure_to_communicate) {
    // The server answered; it simply declined the request. Saying that communication failed would
    // send a user looking at the network instead of at the request.
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Http;
    diagnosis.peer_protocol   = Protocol::Http;
    diagnosis.failure         = ConnectionFailure::RejectedRequest;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.find("Request refused") != std::string::npos, explanation);
    ECF_CHECKM(explanation.find("Protocol mismatch") == std::string::npos, explanation);
    ECF_CHECKM(explanation.find("Cannot communicate") == std::string::npos, explanation);
}

///
/// @brief Verifies that the explanation of a denied request opens with "Permission denied: ", and does not mention a
///        failure to communicate.
///
ECF_TEST_CASE(test_a_denied_request_is_not_reported_as_a_failure_to_communicate) {
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Plain;
    diagnosis.failure         = ConnectionFailure::PermissionDenied;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";

    const std::string explanation = ecf::explain(diagnosis);

    ECF_CHECKM(explanation.rfind("Permission denied: ", 0) == 0, explanation);
    ECF_CHECKM(explanation.find("Cannot communicate") == std::string::npos, explanation);
    ECF_CHECKM(explanation.find("denying the request") != std::string::npos, explanation);
}

///
/// @brief Verifies that the detail recorded by the transport appears in the explanation of the failure.
///
ECF_TEST_CASE(test_the_low_level_detail_is_carried_into_the_explanation) {
    ConnectionDiagnosis diagnosis;
    diagnosis.failure = ConnectionFailure::Other;
    diagnosis.detail  = "a very specific transport message";

    ECF_CHECK(ecf::explain(diagnosis).find("a very specific transport message") != std::string::npos);
}

///
/// @brief Verifies that every connection failure has an explanation, except the value that stands for no failure.
///
ECF_TEST_CASE(test_every_failure_class_produces_an_explanation) {
    for (auto failure : ecf::Enumerate<ConnectionFailure>::enums()) {
        ConnectionDiagnosis diagnosis;
        diagnosis.failure = failure;
        diagnosis.host    = "hostname";
        diagnosis.port    = "3141";

        const std::string explanation = ecf::explain(diagnosis);
        if (failure == ConnectionFailure::None) {
            ECF_CHECK(explanation.empty());
        }
        else {
            ECF_CHECKM(!explanation.empty(),
                       {"no explanation for ", ecf::Enumerate<ConnectionFailure>::as_string(failure)});
        }
    }
}

// The shape of a reported failure

///
/// @brief Verifies that the prefix of a failure report names the failed request, here --stats.
///
ECF_TEST_CASE(test_every_failure_report_opens_with_the_same_prefix) {
    CtsCmd request(CtsCmd::STATS);

    ECF_CHECK_EQUAL(failed_request_prefix(request), "Error: request( --stats ) failed! ");
}

///
/// @brief Verifies that an error reply made by the client after a failed SSL handshake is reported as a protocol
///        mismatch, not as a reply of the server.
///
ECF_TEST_CASE(test_a_client_side_error_reply_is_explained_not_quoted_as_a_server_reply) {
    // The SSL transport reports a failed handshake by manufacturing an error reply, rather than by
    // throwing. Without consulting the diagnosis, that reply quoted the raw handshake message, so
    // the same protocol mismatch read differently over SSL than over every other transport.
    Cmd_ptr request = std::make_shared<CtsCmd>(CtsCmd::STATS);

    ServerReply reply;
    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol             = Protocol::Ssl;
    diagnosis.failure                     = ConnectionFailure::HandshakeFailed;
    diagnosis.protocol_mismatch_suspected = true;
    diagnosis.host                        = "hostname";
    diagnosis.port                        = "3141";
    diagnosis.detail                      = "wrong version number (SSL routines)";
    reply.set_diagnosis(diagnosis);

    ErrorCmd error("SslClient::handle_handshake: error(wrong version number (SSL routines)) on "
                   "hostname:3141 possibly non-ssl server");
    ECF_CHECK(!error.handle_server_response(reply, request, false));

    const std::string& message = reply.error_msg();

    ECF_CHECKM(message.rfind("Error: request( --stats ) failed! ", 0) == 0, message);
    ECF_CHECKM(message.find("Protocol mismatch") != std::string::npos, message);
    ECF_CHECKM(message.find("TCP/IP with SSL") != std::string::npos, message);
    // Nothing was received from the server, so the report must not claim otherwise
    ECF_CHECKM(message.find("Server reply:") == std::string::npos, message);
    ECF_CHECKM(message.find("possibly non-ssl server") == std::string::npos, message);
}

///
/// @brief Verifies that an error sent by the server is reported as a server reply when the diagnosis records no
///        failure.
///
ECF_TEST_CASE(test_a_genuine_server_error_is_still_reported_as_a_server_reply) {
    // The exchange succeeded; the server itself refused the request. Its message is what the user
    // needs to see, and the diagnosis records no failure.
    Cmd_ptr request = std::make_shared<CtsCmd>(CtsCmd::STATS);

    ServerReply reply;
    ECF_REQUIRE(reply.diagnosis().ok());

    ErrorCmd error("Authorisation failure: the user is not allowed to run this command");
    ECF_CHECK(!error.handle_server_response(reply, request, false));

    const std::string& message = reply.error_msg();

    ECF_CHECKM(message.rfind("Error: request( --stats ) failed! ", 0) == 0, message);
    ECF_CHECKM(message.find("Server reply: Authorisation failure") != std::string::npos, message);
    ECF_CHECKM(message.find("Protocol mismatch") == std::string::npos, message);
}

// Integration with ServerReply

///
/// @brief Verifies that a server reply keeps the diagnosis set on it, and that preparing for the next invocation clears
///        it.
///
ECF_TEST_CASE(test_the_server_reply_carries_and_clears_the_diagnosis) {
    ServerReply reply;
    ECF_CHECK(reply.diagnosis().ok());

    ConnectionDiagnosis diagnosis;
    diagnosis.client_protocol = Protocol::Https;
    diagnosis.failure         = ConnectionFailure::HandshakeFailed;
    diagnosis.host            = "hostname";
    diagnosis.port            = "3141";
    reply.set_diagnosis(diagnosis);

    ECF_CHECK(!reply.diagnosis().ok());
    ECF_CHECK_EQUAL(reply.diagnosis().failure, ConnectionFailure::HandshakeFailed);
    ECF_CHECK_EQUAL(reply.diagnosis().client_protocol, Protocol::Https);

    // Every invocation starts from a clean diagnosis, so that a failure is never attributed to a
    // later, unrelated request.
    reply.clear_for_invoke(false);
    ECF_CHECK(reply.diagnosis().ok());
    ECF_CHECK(reply.diagnosis().host.empty());
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
