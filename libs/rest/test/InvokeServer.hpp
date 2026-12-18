// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <thread>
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
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

///
/// @brief Runs the ecFlow server of the REST tests, on the port given by ECF_PORT, for as long as the object exists.
///
/// The server is a child process of the test program, whose output goes to a file in ECF_HOME. It is stopped through
/// the client (--terminate), and killed only when that fails.
///
class InvokeServer {
public:
    ///
    /// @brief Starts the server, and restarts it once it answers.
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
        const auto output = fs::path(ecf::environment::get("ECF_HOME")) / ("ecflow_server." + port + ".out");
        // The server is started without the password file variables emptied for the clients
        const auto command =
            ecf::test::scaffold::server_command_without_empty_password_file_variables(theServerInvokePath, args);
        process_ = std::make_unique<ecf::test::scaffold::Process>(
            command.executable, command.arguments, fs::current_path(), output);

        // The destructor does not run when the constructor throws, and the process object leaves its child running
        try {
            ClientInvoker theClient("localhost", port);
            if (use_http_backend_) {
                theClient.enable_http();
            }
            if (theClient.wait_for_server_reply()) {
                theClient.restartServer();
                server_started = true;
            }
            else {
                server_started = false;
            }
        }
        catch (...) {
            process_->terminate();
            throw;
        }
    }

    ~InvokeServer() {
        std::string port;
        ecf::environment::get(ecf::environment::ECF_PORT, port);

        BOOST_TEST_MESSAGE("*****InvokeServer:: Closing server on port " << port);
        {
            ClientInvoker theClient("localhost", port);
            if (use_http_backend_) {
                theClient.enable_http();
            }
            bool terminated = false;
            try {
                theClient.terminateServer();
                terminated = theClient.wait_for_server_death();
                // The server stops answering before it exits: its exit is awaited before any kill
                if (terminated) {
                    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                    while (!process_->has_exited() && std::chrono::steady_clock::now() < deadline) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                    terminated = process_->has_exited();
                }
            }
            catch (const std::exception& e) {
                terminated = false;
                BOOST_TEST_MESSAGE("InvokeServer: failed to terminate the server on port " << port << ": " << e.what());
            }
            BOOST_CHECK_MESSAGE(terminated, "Failed to terminate the server on port " << port << ", killed instead");
        }
        // Reaps the server, which has exited, or kills it, when it still runs
        process_->terminate();

        ecf::Host h;
        fs::remove(h.ecf_log_file(port));
        BOOST_CHECK_MESSAGE(!fs::exists(h.ecf_log_file(port)), "log file " << h.ecf_log_file(port) << " not deleted\n");

        fs::remove(h.ecf_checkpt_file(port));
        fs::remove(h.ecf_backup_checkpt_file(port));
        BOOST_CHECK_MESSAGE(!fs::exists(h.ecf_checkpt_file(port)),
                            "file " << h.ecf_checkpt_file(port) << " not deleted\n");
        BOOST_CHECK_MESSAGE(!fs::exists(h.ecf_backup_checkpt_file(port)),
                            "file " << h.ecf_backup_checkpt_file(port) << " not deleted\n");
    }

    InvokeServer(const InvokeServer&)            = delete;
    InvokeServer& operator=(const InvokeServer&) = delete;

    bool server_started{false};
    bool use_http_backend_{false};

private:
    std::unique_ptr<ecf::test::scaffold::Process> process_;
};
