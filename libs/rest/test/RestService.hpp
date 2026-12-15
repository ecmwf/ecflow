// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>

#include "PermissionsServer.hpp"
#include "ecflow/core/HttpLibrary.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

namespace ecf::test {

///
/// @brief Runs the REST service, without SSL, against a server run by PermissionsServer.
///
/// The service runs as a process of its own, in a directory of its own, and refreshes its copy of the tree as the user
/// running the test, without a password: it ignores the password files of clients, and the server must therefore be
/// open to the login user (see PermissionsServer). The port of the service is reserved in a given range, or by the
/// caller (see reserve()), and released when the service is stopped. The service is killed when the object is
/// destroyed.
///
class RestService {
public:
    ///
    /// @brief Starts the service on a port reserved in the given range, and waits for it to report that it listens.
    ///
    /// @param[in] server The server the service connects to; it must outlive the service
    /// @param[in] min The lowest port of the range reserved for the service
    /// @param[in] max The highest port of the range reserved for the service
    /// @param[in] http_backend When true, the service reaches the server over HTTP (the server must use HTTP)
    /// @throws std::runtime_error when no port of the range can be reserved, or the service does not start (see the
    ///         constructor taking a reserved port).
    ///
    RestService(const PermissionsServer& server, int min, int max, bool http_backend = false)
        : RestService(server, reserve(min, max), http_backend) {}

    ///
    /// @brief Starts the service on an already reserved port, and waits for it to report that it listens.
    ///
    /// The start is accepted only when the listen report names the process id of the service and its port; an
    /// answer on the port alone does not count, since another process can hold the port.
    ///
    /// @param[in] server The server the service connects to; it must outlive the service
    /// @param[in] reserved The reserved port of the service, not null; it is released when the service stops
    /// @param[in] http_backend When true, the service reaches the server over HTTP (the server must use HTTP)
    /// @param[in] report_file The file of the listen report, made absolute; by default, a file in the directory of
    ///            the service. A regular file already there is removed before the service starts, so that a report
    ///            left by an earlier run is never accepted; a symbolic link is left for the service to replace.
    /// @throws std::invalid_argument when @p reserved is null, or @p report_file is empty.
    /// @throws std::runtime_error when the service exits before reporting that it listens, or does not report it
    ///         within 30 s; the service is then killed, its port released, and the message names the port, the
    ///         process id, how the start ended, and the output of the service.
    ///
    RestService(const PermissionsServer& server,
                std::unique_ptr<scaffold::Port> reserved,
                bool http_backend                          = false,
                const std::optional<fs::path>& report_file = std::nullopt)
        : directory_{scaffold::MakeDirectory{}.create()},
          listen_report_file_{report_path(report_file, directory_.path())},
          port_{std::move(reserved)} {
        if (!port_) {
            throw std::invalid_argument("RestService: no port given");
        }
        std::error_code ignored;
        if (fs::is_regular_file(fs::symlink_status(listen_report_file_, ignored))) {
            // A report that cannot be removed fails the start, since it does not name the new service
            fs::remove(listen_report_file_, ignored);
        }
        const auto tokens = directory_.path() / "tokens.json";
        std::ofstream(tokens) << "[]\n";

        // The service takes its identity, and the server, from the environment when it starts
        scaffold::WithoutTestEnvironmentVariable user("ECF_USER");
        scaffold::WithoutTestEnvironmentVariable protocol("ECF_HOST_PROTOCOL");
        scaffold::WithTestEnvironmentVariable host("ECF_HOST", "localhost");
        scaffold::WithTestEnvironmentVariable server_port("ECF_PORT", server.port());

        std::vector<std::string> args{"--no_ssl",
                                      "--port",
                                      port(),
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
        args.emplace_back("--listen_report_file");
        args.emplace_back(listen_report_file().string());
        process_ = std::make_unique<scaffold::Process>(executable(), args, directory_.path());

        // Started only once the child reports that it bound the port: another process can answer on the port
        try {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
            for (;;) {
                if (exited()) {
                    fail("exited before reporting that it listens");
                }
                // The deadline is checked after the report is read, so that a late report is never accepted
                const bool reported = reports_listening(listen_report_file(), process_->pid(), port_->value());
                if (std::chrono::steady_clock::now() > deadline) {
                    fail("did not report that it listens within 30 s");
                }
                if (reported) {
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
        catch (...) {
            stop();
            throw;
        }
    }

    RestService(const RestService&)            = delete;
    RestService& operator=(const RestService&) = delete;

    ~RestService() { stop(); }

    ///
    /// @brief Sends a GET request to the service.
    ///
    /// @param[in] path The path of the request, e.g. `/v1/suites`
    /// @return The response, or an empty result when the service does not answer.
    ///
    [[nodiscard]] httplib::Result get(const std::string& path) const {
        httplib::Client client("localhost", std::stoi(port()));
        client.set_connection_timeout(std::chrono::seconds(5));
        client.set_read_timeout(std::chrono::seconds(10));
        return client.Get(path);
    }

    ///
    /// @brief Sends a request with a JSON body to the service.
    ///
    /// @param[in] method The method: POST, PUT or DELETE
    /// @param[in] path The path of the request, e.g. `/v1/suites`
    /// @param[in] body The JSON body, possibly empty
    /// @return The response, or an empty result when the service does not answer.
    /// @throws std::invalid_argument for another method.
    ///
    [[nodiscard]] httplib::Result
    send(const std::string& method, const std::string& path, const std::string& body) const {
        httplib::Client client("localhost", std::stoi(port()));
        client.set_connection_timeout(std::chrono::seconds(5));
        client.set_read_timeout(std::chrono::seconds(10));
        if (method == "POST") {
            return client.Post(path, body, "application/json");
        }
        if (method == "PUT") {
            return client.Put(path, body, "application/json");
        }
        if (method == "DELETE") {
            return client.Delete(path, body, "application/json");
        }
        throw std::invalid_argument("RestService: unsupported method " + method);
    }

    ///
    /// @brief Returns whether the process of the service runs.
    ///
    /// @return True until the process of the service terminates, whether stopped by the helper or not.
    /// @throws std::system_error if the state of the process cannot be queried.
    ///
    [[nodiscard]] bool is_running() const { return process_ && !process_->has_exited(); }

    ///
    /// @brief Kills the service, if it runs, and releases its port.
    ///
    void stop() {
        if (process_) {
            process_->terminate();
        }
        port_.reset();
    }

    ///
    /// @brief Returns the file in which the service reports its process id and port while it listens.
    ///
    /// @return The path of the file, in the directory of the service unless given at construction; the file exists only
    ///         once the port is bound.
    ///
    [[nodiscard]] const fs::path& listen_report_file() const { return listen_report_file_; }

    ///
    /// @brief Returns the process id of the service.
    ///
    /// @return The process id.
    /// @throws std::logic_error when the service was never launched.
    ///
    [[nodiscard]] int pid() const {
        if (!process_) {
            throw std::logic_error("RestService: the service was never launched");
        }
        return process_->pid();
    }

    ///
    /// @brief Returns the executable of the service, next to that of the server.
    ///
    /// @return The path of ecflow_http.
    ///
    [[nodiscard]] static fs::path executable() {
        return fs::path(File::find_ecf_server_path()).parent_path() / "ecflow_http";
    }

    ///
    /// @brief Returns the port of the service.
    ///
    /// @return The port, reserved until the service is stopped; empty once stopped.
    ///
    [[nodiscard]] std::string port() const { return port_ ? std::to_string(port_->value()) : std::string{}; }

    ///
    /// @brief Returns whether a listen report names the given process listening on the given port.
    ///
    /// @param[in] file The listen report, possibly missing, or not a regular file
    /// @param[in] pid The process id of the service
    /// @param[in] port The port of the service
    /// @return True when the file is a regular file that holds exactly "<pid> <port>" followed by a newline; false
    ///         otherwise, including when the file cannot be read (see ecf::ListenReport::reports()).
    ///
    [[nodiscard]] static bool reports_listening(const fs::path& file, int pid, int port) {
        return ecf::ListenReport::reports(file, pid, port);
    }

    ///
    /// @brief Reserves the first port of the given range that is free.
    ///
    /// The probe of the reservation binds with SO_REUSEADDR, as the service does, so that a port the reservation
    /// accepts is one the service can bind.
    ///
    /// @param[in] min The lowest port of the range
    /// @param[in] max The highest port of the range
    /// @return The reserved port.
    /// @throws std::runtime_error when no port of the range can be reserved.
    ///
    [[nodiscard]] static std::unique_ptr<scaffold::Port> reserve(int min, int max) {
        for (int port = min; port <= max; ++port) {
            try {
                return scaffold::MakePort{}
                    .with(scaffold::SpecificPortValue{static_cast<scaffold::Port::port_t>(port)})
                    .create_owned();
            }
            catch (const scaffold::MakePort::UnableToLockPort&) {
                // locked by another test, or bound: try the next port
            }
        }
        throw std::runtime_error("RestService: no free port in [" + std::to_string(min) + ", " + std::to_string(max) +
                                 "]");
    }

private:
    // The listen report, made absolute: the given one, which must not be empty, or one in the given directory
    static fs::path report_path(const std::optional<fs::path>& given, const fs::path& directory) {
        if (given && given->empty()) {
            throw std::invalid_argument("RestService: an empty listen report file given");
        }
        return fs::absolute(given.value_or(directory / "listen"));
    }

    // Whether the service has terminated; a failed query is reported as the end of the start, like any other
    [[nodiscard]] bool exited() {
        try {
            return process_->has_exited();
        }
        catch (const std::exception& e) {
            fail(std::string("could not be queried: ") + e.what());
        }
    }

    // Kills the service, releases its port, and reports how the start ended, with the output of the service
    [[noreturn]] void fail(const std::string& outcome) {
        const auto message = "RestService: the service (process " + std::to_string(process_->pid()) + ", port " +
                             port() + ") " + outcome;
        stop();
        throw std::runtime_error(message + ", output:\n" + process_->read_stdout() + process_->read_stderr());
    }

    scaffold::Directory directory_;
    fs::path listen_report_file_;
    std::unique_ptr<scaffold::Port> port_;
    std::unique_ptr<scaffold::Process> process_;
};

} // namespace ecf::test
