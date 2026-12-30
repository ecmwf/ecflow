// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <condition_variable>
#include <future>
#include <iostream>
#include <mutex>
#include <streambuf>
#include <string>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// \brief Tests that the client retries a request whose connection to the server fails
///
/// The unit tests in TestClientRetry.cpp establish which requests are retried. These tests establish
/// that a retry actually takes place, waiting for the configured period between attempts.
///

using namespace ecf;

namespace {

using clock_type = std::chrono::steady_clock;

const auto RETRY_PERIOD = std::chrono::milliseconds{500};

// About 70 s of retries, beyond the minute for which the harness waits for its server to start, so that a delay
// between the first failed attempt and the start of the server leaves the request retrying
const unsigned int ATTEMPTS_DURING_SERVER_START = 141;

///
/// @brief The outcome of a request, and the time taken to obtain it.
///
struct Outcome
{
    int result;
    std::string error;
    clock_type::duration elapsed;
};

///
/// @brief Requests the definitions from the server, retrying a failed connection as configured.
///
/// @param[in] port The port of the server
/// @param[in] attempts The number of connection attempts
/// @return The outcome of the request.
///
Outcome request_definitions(const std::string& port, unsigned int attempts) {
    ClientInvoker theClient(ecf::string_constants::localhost, port);
    theClient.set_throw_on_error(false);
    theClient.set_connection_attempts(attempts);
    theClient.set_retry_connection_period(RETRY_PERIOD);

    const auto start  = clock_type::now();
    const auto result = theClient.getDefs();
    return Outcome{result, theClient.errorMsg(), clock_type::now() - start};
}

///
/// @brief Forwards the standard error to its original buffer, for as long as the object exists, and records whether
///        a connection error is reported there.
///
/// The client reports each failed connection attempt of a request, other than a ping, on the standard error.
///
class ConnectionErrorWitness : public std::streambuf {
public:
    ConnectionErrorWitness()
        : original_{std::cerr.rdbuf()} {
        std::cerr.rdbuf(this);
    }
    ~ConnectionErrorWitness() override { std::cerr.rdbuf(original_); }

    ConnectionErrorWitness(const ConnectionErrorWitness&)            = delete;
    ConnectionErrorWitness& operator=(const ConnectionErrorWitness&) = delete;
    ConnectionErrorWitness(ConnectionErrorWitness&&)                 = delete;
    ConnectionErrorWitness& operator=(ConnectionErrorWitness&&)      = delete;

    ///
    /// @brief Waits until a connection error is reported on the standard error.
    ///
    /// @param[in] timeout The longest wait
    /// @return True when a connection error was reported, false when the wait timed out.
    ///
    bool wait_for_connection_error(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock{mutex_};
        return reported_.wait_for(lock, timeout, [this] { return seen_; });
    }

protected:
    int_type overflow(int_type c) override {
        if (traits_type::eq_int_type(c, traits_type::eof())) {
            return traits_type::not_eof(c);
        }
        const char character = traits_type::to_char_type(c);
        record(&character, 1);
        return original_->sputc(character);
    }

    std::streamsize xsputn(const char* s, std::streamsize n) override {
        record(s, n);
        return original_->sputn(s, n);
    }

    int sync() override { return original_->pubsync(); }

private:
    void record(const char* s, std::streamsize n) {
        std::scoped_lock lock{mutex_};
        if (seen_) {
            return;
        }
        text_.append(s, static_cast<std::string::size_type>(n));
        if (text_.find("Connection error") != std::string::npos) {
            seen_ = true;
            reported_.notify_all();
        }
    }

    std::streambuf* original_;
    std::mutex mutex_;
    std::condition_variable reported_;
    std::string text_;
    bool seen_{false};
};

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientRetryAgainstServer)

///
/// @brief Verifies that a request sent before the server starts is retried after the retry period, and succeeds once
///        the server listens.
///
ECF_TEST_CASE(test_a_request_succeeds_when_the_server_starts_during_the_retries) {
    const auto port = SCPort::next();

    // The request is sent while no server is listening. The server is started only once the first attempt has
    // failed. The witness outlives the request, so that the standard error is restored only once the client is done.
    ConnectionErrorWitness witness;
    auto request =
        std::async(std::launch::async, [&port] { return request_definitions(port, ATTEMPTS_DURING_SERVER_START); });

    bool reported           = false;
    const auto report_limit = clock_type::now() + std::chrono::seconds{10};
    while (!reported && clock_type::now() < report_limit) {
        reported = witness.wait_for_connection_error(std::chrono::milliseconds{100});
        if (!reported && request.wait_for(std::chrono::seconds{0}) == std::future_status::ready) {
            // The request ended before the server started: something else answered it, or refused it for good
            const auto outcome = request.get();
            ECF_FAIL("expected the request to retry until the server starts, but it ended with result "
                     << outcome.result << " after "
                     << std::chrono::duration_cast<std::chrono::milliseconds>(outcome.elapsed).count() << "ms, on port "
                     << port << "\n"
                     << outcome.error);
        }
    }
    ECF_REQUIREM(reported, {"no connection error reported on the standard error within 10 s, for port ", port});

    InvokeServer invokeServer("Client:: ...test_a_request_succeeds_when_the_server_starts_during_the_retries:", port);
    ECF_REQUIREM(invokeServer.server_started(),
                 {"Server failed to start on ", invokeServer.host(), ":", invokeServer.port()});

    const auto outcome = request.get();
    // The first attempt failed, so a success is the outcome of a retry
    ECF_CHECKM(outcome.result == 0, {"expected the request to succeed\n", outcome.error});
    // The retry took place only after the retry period
    ECF_CHECKM(outcome.elapsed >= RETRY_PERIOD,
               {"expected the retry after ",
                RETRY_PERIOD.count(),
                "ms, but the request took ",
                std::chrono::duration_cast<std::chrono::milliseconds>(outcome.elapsed).count(),
                "ms"});
}

///
/// @brief Verifies that a request to a port without a server fails with a connection error, after waiting for the retry
///        period between the configured attempts.
///
ECF_TEST_CASE(test_a_request_fails_after_the_configured_attempts_when_no_server_listens) {
    // The port is reserved (and released) by MakePort, so that no other test starts a server on it meanwhile.
    const auto reserved = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{}).create();
    const auto port     = std::to_string(reserved.value());

    const unsigned int attempts = 3;
    const auto outcome          = request_definitions(port, attempts);

    ECF_CHECKM(outcome.result == 1, "expected the request to fail");
    ECF_CHECKM(outcome.error.find("Failed to connect to ") != std::string::npos, outcome.error);
    // Each attempt but the last is followed by a wait of the retry period
    ECF_CHECKM(outcome.elapsed >= (attempts - 1) * RETRY_PERIOD,
               {"expected ",
                attempts,
                " attempts, but the request took ",
                std::chrono::duration_cast<std::chrono::milliseconds>(outcome.elapsed).count(),
                "ms"});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
