// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <functional>

namespace ecf::http {

class HttpServer {
public:
    ///
    /// @brief Notification issued once the server has acquired the port and is able to accept connections.
    ///
    /// The notification is issued from the thread that calls run(), before the accept loop is entered.
    ///
    using BoundCallback = std::function<void()>;

    HttpServer(int argc, char** argv);

    ///
    /// @brief Handles SIGTERM and SIGINT, on a thread of their own, for the life of the process.
    ///
    /// While run() serves requests, either signal stops the server, as the shutdown route does: run() returns once the
    /// requests in progress complete. Otherwise, the signal takes its default action, ending the process. A signal
    /// ignored when this function is called stays ignored.
    ///
    /// Call it from the main thread, before any other thread starts, since a new thread inherits the signal mask of
    /// the thread that starts it.
    ///
    /// @throws std::runtime_error when the signals cannot be blocked.
    /// @throws std::system_error when the thread cannot be started.
    ///
    static void handle_stop_signals();

    ///
    /// @brief Requests the stop of the server that run() runs, as the shutdown route does.
    ///
    /// The server stops accepting connections, and run() returns once the requests in progress complete. A request
    /// made while no server serves requests is ignored. At most one server serves requests at a time in a process.
    ///
    static void request_stop();

    ///
    /// @brief Runs the server, until it is shut down.
    ///
    /// @param[in] on_bound Notification issued once the port has been acquired; not called if the port
    /// cannot be acquired. May be empty, in which case no notification is issued.
    /// @throws std::runtime_error if the server cannot be brought into a usable state (e.g., when the certificate and
    /// private key cannot be loaded), if the port cannot be acquired, or if the server stops unexpectedly.
    ///
    void run(const BoundCallback& on_bound = {}) const;

    ~HttpServer() = default;

private:
    void parse_args(int argc, char** argv) const;
};

} // namespace ecf::http
