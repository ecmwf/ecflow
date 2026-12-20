// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "TestHelper.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/server/Server.hpp"
#include "ecflow/server/ServerEnvironment.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

///
/// @brief Runs the ecFlow server of the REST tests, on the port given by ECF_PORT, for as long as the object exists.
///
/// The server:
///
/// - is a child process of the test program, whose output goes to the file ecflow_server.<port>.<pid>.<n>.out of
///   ECF_HOME, named after the port, the test program and the object;
/// - is taken as started only once it reports, with --listen_report_file, that it listens on its port, so that
///   another process answering on the port is never taken for it.
///
/// The tear-down:
///
/// - stops a server taken as started through the client (--terminate), and kills it when it does not exit, or when
///   its state cannot be queried, in which case no request is sent;
/// - removes its report, its output (unless it was killed), and the log and checkpoint files of its port.
///
/// A server not started is killed, no request is sent to the port, and its output is printed and removed.
///
class InvokeServer {
public:
    ///
    /// @brief Starts the server, and restarts it once it reports that it listens.
    ///
    /// @param[in] use_http_backend When true, the server and its clients communicate over HTTP
    ///
    explicit InvokeServer(bool use_http_backend = false)
        : use_http_backend_(use_http_backend) {
        std::string port;
        ecf::environment::get(ecf::environment::ECF_PORT, port);
        /// Remove check pt and backup check pt file, else server will load it & remove log file
        ecf::Host h;
        fs::remove(h.ecf_checkpt_file(port));
        fs::remove(h.ecf_backup_checkpt_file(port));
        fs::remove(h.ecf_log_file(port));

        std::string theServerInvokePath = ecf::File::find_ecf_server_path();

        BOOST_REQUIRE_MESSAGE(!theServerInvokePath.empty(), "The server executable could not found");
        BOOST_REQUIRE_MESSAGE(fs::exists(theServerInvokePath),
                              "The server executable does not exist at: " << theServerInvokePath);

        BOOST_TEST_MESSAGE("Using eclow_server from " << theServerInvokePath);

        std::vector<std::string> args;
        if (use_http_backend_) {
            args.emplace_back("--http");
        }
        // The files of this object only, so that another object on the same port neither removes nor overwrites them
        const auto home = fs::absolute(fs::path(ecf::environment::get("ECF_HOME")));
        const auto name =
            "ecflow_server." + port + "." + std::to_string(::getpid()) + "." + std::to_string(++instances);
        output_ = home / (name + ".out");
        // A report left by an earlier run could name a recycled process id
        report_ = home / (name + ".listen");
        std::error_code ignored;
        if (fs::is_regular_file(fs::symlink_status(report_, ignored))) {
            fs::remove(report_, ignored);
        }
        args.emplace_back("--listen_report_file=" + report_.string());
        // The server is started without the password file variables emptied for the clients
        const auto command =
            ecf::test::scaffold::server_command_without_empty_password_file_variables(theServerInvokePath, args);
        process_ = std::make_unique<ecf::test::scaffold::Process>(
            command.executable, command.arguments, fs::current_path(), output_);

        // The destructor does not run when the constructor throws, and the process object leaves its child running
        try {
            ClientInvoker theClient("localhost", port);
            if (use_http_backend_) {
                theClient.enable_http();
            }
            const auto outcome =
                ecf::test::scaffold::wait_for_listen_report(*process_, report_, std::stoi(port), start_timeout);
            if (outcome == ecf::test::scaffold::ListenReportOutcome::listening) {
                theClient.restartServer();
                server_started = true;
            }
            else {
                BOOST_TEST_MESSAGE("InvokeServer: the server did not report that it listens on port " << port);
                server_started = false;
                discard_failed_start();
            }
        }
        catch (...) {
            discard_failed_start();
            throw;
        }
    }

    ~InvokeServer() {
        std::string port;
        ecf::environment::get(ecf::environment::ECF_PORT, port);

        BOOST_TEST_MESSAGE("*****InvokeServer:: Closing server on port " << port);
        // A server not started, or already exited, is only reaped: a request would reach whatever holds the port. A
        // server whose state cannot be queried is killed without a request, for the same reason
        const auto state = exited();
        bool killed      = server_started && !state.has_value();
        if (killed) {
            BOOST_TEST_MESSAGE("InvokeServer: the state of the server on port "
                               << port << " cannot be queried; killed without a request");
        }
        else if (server_started && !*state) {
            try {
                ClientInvoker theClient("localhost", port);
                if (use_http_backend_) {
                    theClient.enable_http();
                }
                theClient.terminateServer();
            }
            catch (const std::exception& e) {
                // The server may have stopped on its own; its exit decides
                BOOST_TEST_MESSAGE("InvokeServer: failed to request the termination of the server on port "
                                   << port << ": " << e.what());
            }
            // The exit of the server itself is awaited, rather than the silence of the port, which another process can
            // take as soon as the server releases it
            const auto deadline = std::chrono::steady_clock::now() + stop_timeout;
            while (exited() == std::optional<bool>{false} && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            killed = exited() != std::optional<bool>{true};
        }
        BOOST_CHECK_MESSAGE(!killed, "Failed to terminate the server on port " << port << ", killed instead");
        // Reaps the server, which has exited, or kills it, when it still runs
        process_->terminate();

        if (!server_started) {
            // The files of the port belong to whatever holds the port
            return;
        }
        std::error_code ignored;
        // The server removes its report only on a clean exit
        fs::remove(report_, ignored);
        if (!killed) {
            // The output is kept for diagnosis when the server had to be killed
            fs::remove(output_, ignored);
        }
        ecf::Host h;
        fs::remove(h.ecf_log_file(port), ignored);
        BOOST_CHECK_MESSAGE(!fs::exists(h.ecf_log_file(port), ignored),
                            "log file " << h.ecf_log_file(port) << " not deleted\n");

        fs::remove(h.ecf_checkpt_file(port), ignored);
        fs::remove(h.ecf_backup_checkpt_file(port), ignored);
        BOOST_CHECK_MESSAGE(!fs::exists(h.ecf_checkpt_file(port), ignored),
                            "file " << h.ecf_checkpt_file(port) << " not deleted\n");
        BOOST_CHECK_MESSAGE(!fs::exists(h.ecf_backup_checkpt_file(port), ignored),
                            "file " << h.ecf_backup_checkpt_file(port) << " not deleted\n");
    }

    InvokeServer(const InvokeServer&)            = delete;
    InvokeServer& operator=(const InvokeServer&) = delete;

    bool server_started{false};
    bool use_http_backend_{false};

private:
    // Bounds the wait for the server to report that it listens
    static constexpr std::chrono::seconds start_timeout{60};
    // Bounds the wait for the server to exit once its termination is requested
    static constexpr std::chrono::seconds stop_timeout{60};

    // Whether the server process has exited; none when its state cannot be queried
    [[nodiscard]] std::optional<bool> exited() const noexcept {
        try {
            return !process_ || process_->has_exited();
        }
        catch (...) {
            return std::nullopt;
        }
    }

    // Kills the server of a failed start, prints its output, and removes its output and its report
    void discard_failed_start() noexcept {
        try {
            // Reaped, or killed when it still runs
            process_->terminate();
            // The output goes to the log of the test, so that a failed start leaves no file behind
            std::string output;
            if (ecf::File::open(output_.string(), output)) {
                std::cout << "InvokeServer: output of the server:\n" << output << std::endl;
            }
            std::error_code ignored;
            fs::remove(output_, ignored);
            fs::remove(report_, ignored);
        }
        catch (...) {
            std::cout << "InvokeServer: failed to clean up after the start of the server" << std::endl;
        }
    }

    // Counts the objects of the test program, to name their files
    inline static std::atomic<int> instances{0};

    std::unique_ptr<ecf::test::scaffold::Process> process_;
    fs::path report_; // The file in which the server reports that it listens
    fs::path output_; // The file receiving the output of the server
};
