// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

#include "AvailablePort.hpp"
#include "SCPort.hpp"
#include "TestHelper.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/EcfPortLock.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// @brief Runs a local ecFlow server for a client test, on the given port or on any available port, for as long as the
///        object exists.
///
/// The server:
///
/// - is a child process of the test program, started in the current directory;
/// - writes its output to the file ecflow_server.<port>.<pid>.<n>.out there, named after the port, the test program
///   and the object, and reports there, with --listen_report_file, that it listens on its port;
/// - is taken as started only on that report, so that another process answering on the port is never taken for it.
///
/// With an AvailablePort, the object reserves the port, and starts the server on another port when a process takes the
/// port before the server listens on it, after removing the log that the server wrote. Any other failure, and any
/// failure on a given port, is not retried.
///
/// The start removes the log and checkpoint files of the port, unless another server of the current directory reports
/// that it listens on the port, and the files are then its own.
///
/// The tear-down:
///
/// - stops a server taken as started through the client (--terminate), and kills it when it does not exit, or when
///   its state cannot be queried, in which case no request is sent;
/// - then removes its report, its output (unless it was killed), the lock and the files of its port;
/// - kills a server not started, sends no request to the port, prints its output and removes it, and leaves the files
///   of the port, and its lock unless the object owns it, to whatever holds the port.
///
/// With ECF_HOST, the server is an external one, neither started nor stopped.
///
class InvokeServer {
public:
    InvokeServer() = delete;

    InvokeServer(const InvokeServer&)            = delete;
    InvokeServer& operator=(const InvokeServer&) = delete;
    InvokeServer(InvokeServer&&)                 = delete;
    InvokeServer& operator=(InvokeServer&&)      = delete;

    ///
    /// @brief Starts a local server on the given port, or uses the external server named by ECF_HOST.
    ///
    /// @param[in] msg The message to print, and to write to the log of the server; none when empty
    /// @param[in] port The port of the server, which is not replaced by another one
    /// @param[in] disable_job_generation Whether the server is started without generating jobs
    /// @param[in] remove_checkpt_file_before_server_start Whether the checkpoint files of the port are removed first
    /// @param[in] remove_checkpt_file_after_server_exit Whether the checkpoint files are removed at the end
    /// @throws std::exception as doStart(), or if a request to the external server fails.
    ///
    explicit InvokeServer(const std::string& msg,
                          const std::string& port                      = ecf::string_constants::default_port_number,
                          bool disable_job_generation                  = false,
                          bool remove_checkpt_file_before_server_start = true,
                          bool remove_checkpt_file_after_server_exit   = true)
        : port_(port),
          host_(ClientEnvironment::hostSpecified()),
          remove_checkpt_file_after_server_exit_(remove_checkpt_file_after_server_exit) {
        if (host_.empty()) {
            announce(msg);
            doStart(msg, disable_job_generation, remove_checkpt_file_before_server_start);
        }
        else {
            use_external_server(msg);
        }
    }

    ///
    /// @brief Starts a local server on any available port, trying another port when the port is taken meanwhile.
    ///
    /// With ECF_HOST, the external server is used instead, and the preparation is not called.
    ///
    /// @param[in] msg The message to print, and to write to the log of the server; none when empty
    /// @param[in] available The request for a port, with the preparation of the test for each port tried
    /// @param[in] disable_job_generation Whether the server is started without generating jobs
    /// @param[in] remove_checkpt_file_before_server_start Whether the checkpoint files of the port are removed first
    /// @param[in] remove_checkpt_file_after_server_exit Whether the checkpoint files are removed at the end
    /// @throws std::exception, or any other exception, thrown by the preparation or by doStart(); the port is then
    ///         released.
    ///
    InvokeServer(const std::string& msg,
                 const ecf::AvailablePort& available,
                 bool disable_job_generation                  = false,
                 bool remove_checkpt_file_before_server_start = true,
                 bool remove_checkpt_file_after_server_exit   = true)
        : host_(ClientEnvironment::hostSpecified()),
          remove_checkpt_file_after_server_exit_(remove_checkpt_file_after_server_exit) {
        if (!host_.empty()) {
            port_ = ecf::SCPort::next();
            use_external_server(msg);
            return;
        }
        for (int attempt = 1;; ++attempt) {
            port_ = ecf::SCPort::next();
            // The reservation belongs to this object, which releases it also when the server does not start
            created_lock_ = true;
            try {
                available.prepare(port_);
            }
            catch (...) {
                ecf::test::scaffold::EcfPortLock::remove(port_);
                throw;
            }
            announce(msg);
            doStart(msg, disable_job_generation, remove_checkpt_file_before_server_start);
            if (server_started_ || !port_in_use_) {
                return;
            }
            if (attempt == ecf::AvailablePort::max_attempts) {
                return;
            }
            std::cout << "InvokeServer: port " << port_ << " was taken before the server started; trying another port"
                      << std::endl;
        }
    }

    InvokeServer(const std::string& port,
                 bool stop_ambiguaty,
                 bool disable_job_generation                  = false,
                 bool remove_checkpt_file_before_server_start = true,
                 bool remove_checkpt_file_after_server_exit   = true)
        : port_(port),
          remove_checkpt_file_after_server_exit_(remove_checkpt_file_after_server_exit) {
        // host_ is empty.
        doStart("", disable_job_generation, remove_checkpt_file_before_server_start);
    }

    ~InvokeServer() {
        // This will also remove the generated files.
        // Will only terminate local server, host_ is *EMPTY* for local server, using two constructors above
        if (host_.empty()) {
            try {
                doEnd();
            }
            catch (const std::exception& e) {
                std::cout << "InvokeServer: failed to stop the server on port " << port_ << ": " << e.what()
                          << std::endl;
            }
            catch (...) {
                std::cout << "InvokeServer: failed to stop the server on port " << port_ << std::endl;
            }
            if (process_) {
                // Reaps the server, which has exited, or kills it, when it still runs
                process_->terminate();
            }
        }
    }

    const std::string& port() const { return port_; }
    const std::string& host() const {
        if (host_.empty()) {
            return ecf::string_constants::localhost;
        }
        return host_;
    }

    std::string ecf_log_file() const { return host_name_.ecf_log_file(port_); }
    std::string ecf_checkpt_file() const { return host_name_.ecf_checkpt_file(port_); }
    std::string ecf_backup_checkpt_file() const { return host_name_.ecf_backup_checkpt_file(port_); }
    bool server_started() const { return server_started_; }
    void keep_log_file_after_server_exit() { remove_log_file_after_server_exit_ = false; }

private:
    ///
    /// @brief Prints the message of the test, with the port of the server.
    ///
    /// @param[in] msg The message; nothing is printed when empty
    ///
    void announce(const std::string& msg) const {
        if (msg.empty()) {
            return;
        }
        std::cout << msg << "   port(" << port_ << ")";
#ifdef ECF_OPENSSL
        if (ecf::environment::has(ecf::environment::ECF_SSL)) {
            std::cout << " (ssl)";
        }
#endif
        std::cout << std::endl;
    }

    ///
    /// @brief Takes the external server named by ECF_HOST, and deletes its definitions.
    ///
    /// @param[in] msg The message to print, and to write to the log of the server
    /// @throws std::exception if a request to the server fails.
    ///
    void use_external_server(const std::string& msg) {
        // Start of test, clear any existing defs on remote/localhost server
        // Assuming this has been started on input port
        std::string test_name = msg;
        test_name += " on ";
        test_name += host_;
        test_name += ecf::string_constants::colon;
        test_name += port_;

        std::cout << test_name << std::endl;

        ClientInvoker theClient(host_, port_);
        theClient.logMsg(test_name);
        ECF_REQUIREM(theClient.delete_all() == 0,
                     {CtsApi::to_string(CtsApi::delete_node()),
                      " failed should return 0. Should Delete ALL existing defs in the server\n",
                      theClient.errorMsg()});
        server_started_ = true;
    }

    ///
    /// @brief Starts a local server on the port of this object, and waits until it reports that it listens.
    ///
    /// The log file of the port is removed before, unless another server of this directory uses it. When the server
    /// exits, or does not report in time, the failure is printed, the server is killed, and server_started() stays
    /// false.
    ///
    /// @param[in] msg The message to write to the log of the server; none when empty
    /// @param[in] disable_job_generation Whether the server is started without generating jobs
    /// @param[in] remove_checkpt_file_before_server_start Whether the checkpoint files of the port are removed with its
    ///            log file, instead of being loaded by the server
    /// @throws std::exception if the lock of the port cannot be created, the server cannot be launched, or the message
    ///         cannot be sent; a server already started is killed, and its files are removed.
    ///
    void doStart(const std::string& msg,
                 bool disable_job_generation                  = false,
                 bool remove_checkpt_file_before_server_start = true) {
        try {
            // Remove check pt and backup check pt file, else server will load it & remove log file
            // The files of a port served by another server of this directory are left to that server
            ecf::Host h;
            if (!served_from_here()) {
                if (remove_checkpt_file_before_server_start) {
                    fs::remove(h.ecf_checkpt_file(port_));
                    fs::remove(h.ecf_backup_checkpt_file(port_));
                }
                fs::remove(h.ecf_log_file(port_));
            }

            const std::string theServerInvokePath = ecf::File::find_ecf_server_path();
            ECF_REQUIREM(!theServerInvokePath.empty(),
                         "InvokeServer::doStart: `ecflow_server` executable must be available");
            ECF_REQUIREM(fs::exists(theServerInvokePath),
                         {"InvokeServer::doStart: `ecflow_server` executable available at:", theServerInvokePath});

            // The files of this object only, so that another object on the same port neither removes nor overwrites
            // them
            const auto name =
                "ecflow_server." + port_ + "." + std::to_string(::getpid()) + "." + std::to_string(++instances);
            report_ = fs::absolute(fs::current_path()) / (name + ".listen");
            output_ = fs::absolute(fs::current_path()) / (name + ".out");

            std::vector<std::string> args{"-d", "--port=" + port_, "--listen_report_file=" + report_.string()};
            if (disable_job_generation) {
                args.emplace_back("--dis_job_gen");
            }

            // Create a port file. To avoid creating multiple servers on the same port number
            // A lock that exists already is the reservation of the caller, or that of whatever holds the port; the
            // creation is atomic, so that the object owns only a lock it actually created
            const auto lock_file = ecf::test::scaffold::LockFile::port_lock_path(port_);
            if (auto lock = ecf::test::scaffold::LockFile::make_lock(lock_file); lock.has_value()) {
                lock->release();
                created_lock_ = true;
            }
            else if (!fs::exists(lock_file)) {
                throw std::runtime_error("InvokeServer: could not create the lock file " + lock_file.string());
            }

            // A report left by an earlier run could name recycled process ids
            std::error_code ignored;
            if (fs::is_regular_file(fs::symlink_status(report_, ignored))) {
                fs::remove(report_, ignored);
            }

            // The server is started without the password file variables emptied for the clients
            const auto command =
                ecf::test::scaffold::server_command_without_empty_password_file_variables(theServerInvokePath, args);
            process_ = std::make_unique<ecf::test::scaffold::Process>(
                command.executable, command.arguments, fs::current_path(), output_);

            switch (ecf::test::scaffold::wait_for_listen_report(*process_, report_, std::stoi(port_), start_timeout)) {
                case ecf::test::scaffold::ListenReportOutcome::listening:
                    server_started_ = true;
                    break;
                case ecf::test::scaffold::ListenReportOutcome::exited:
                    std::cout << "InvokeServer: the server exited before reporting that it listens on port " << port_
                              << std::endl;
                    break;
                case ecf::test::scaffold::ListenReportOutcome::timed_out:
                    std::cout << "InvokeServer: the server did not report that it listens on port " << port_
                              << std::endl;
                    break;
            }
            if (server_started_ && !msg.empty()) {
                ClientInvoker theClient(ecf::string_constants::localhost, port_);
                theClient.logMsg(msg);
            }
        }
        catch (...) {
            // The destructor, which stops the server and removes its files, does not run when the constructor throws
            discard_failed_start();
            throw;
        }
        if (!server_started_) {
            discard_failed_start();
        }
    }

    ///
    /// @brief Cleans up after a failed start, and records whether the port was in use.
    ///
    /// The server is killed, its output printed, and its files removed, with the lock of the port when the server held
    /// the port or the object owns the lock. The log is removed too, when the port of an owned lock was in use. Never
    /// throws.
    ///
    void discard_failed_start() noexcept {
        port_in_use_ = false;
        try {
            if (process_) {
                // Reaped, or killed when it still runs
                process_->terminate();
            }
            // The output goes to the log of the test, so that a start that fails as expected leaves no file behind
            std::string output;
            if (ecf::File::open(output_.string(), output)) {
                std::cout << "InvokeServer: output of the server:\n" << output << std::endl;
                port_in_use_ = ecf::test::scaffold::reports_port_in_use(output, port_);
            }
            std::error_code ignored;
            fs::remove(output_, ignored);
            fs::remove(report_, ignored);
            if (port_in_use_ && created_lock_ && !served_from_here()) {
                // The server writes to its log before it opens the port. The log is removed before the lock, after
                // which another test can reserve the port and create a log of the same name.
                fs::remove(host_name_.ecf_log_file(port_), ignored);
            }
            if (server_started_ || created_lock_) {
                ecf::test::scaffold::EcfPortLock::remove(port_);
            }
        }
        catch (...) {
            std::cout << "InvokeServer: failed to clean up after the start on port " << port_ << std::endl;
        }
    }

    void doEnd() {
        if (!server_started_) {
            // The port, and its files, belong to whatever holds the port
            return;
        }

        // A server that has already exited is only reaped: a request would reach whatever now holds the port. A server
        // whose state cannot be queried is killed without a request, for the same reason
        const auto state = exited();
        bool killed      = !state.has_value();
        if (killed) {
            std::cout << "InvokeServer: the state of the server on port " << port_
                      << " cannot be queried; killed without a request" << std::endl;
        }
        else if (!*state) {
            try {
                ClientInvoker theClient(ecf::string_constants::localhost, port_);
                theClient.terminateServer();
            }
            catch (const std::exception& e) {
                // The server may have stopped on its own; its exit decides
                std::cout << "InvokeServer: failed to request the termination of the server on port " << port_ << ": "
                          << e.what() << std::endl;
            }
            // The exit of the server itself is awaited, rather than the silence of the port, which another process can
            // take as soon as the server releases it
            const auto deadline = std::chrono::steady_clock::now() + stop_timeout;
            while (exited() == std::optional<bool>{false} && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            killed = exited() != std::optional<bool>{true};
        }
        ECF_CHECKM(!killed, {"Failed to terminate the server on port ", port_, ", killed instead"});
        // Reaps the server, which has exited, or kills it, when it still runs
        process_->terminate();
        // The server removes its report only on a clean exit
        std::error_code ignored;
        fs::remove(report_, ignored);

        // remove port file. This prevented multiple different process from opening servers with same port number
        ecf::test::scaffold::EcfPortLock::remove(port_);

        // Remove generated file comment for debug
        ecf::Host h;
        if (remove_log_file_after_server_exit_) {
            fs::remove(h.ecf_log_file(port_));
            ECF_CHECKM(!fs::exists(h.ecf_log_file(port_)), {"log file ", h.ecf_log_file(port_), " not deleted\n"});
        }
        if (!killed) {
            // The output is kept for diagnosis when the server had to be killed
            fs::remove(output_, ignored);
        }
        if (remove_checkpt_file_after_server_exit_) {
            fs::remove(h.ecf_checkpt_file(port_));
            fs::remove(h.ecf_backup_checkpt_file(port_));
            ECF_CHECKM(!fs::exists(h.ecf_checkpt_file(port_)), {"file ", h.ecf_checkpt_file(port_), " not deleted\n"});
            ECF_CHECKM(!fs::exists(h.ecf_backup_checkpt_file(port_)),
                       {"file ", h.ecf_backup_checkpt_file(port_), " not deleted\n"});
        }
    }

    // Whether the server process has exited; none when its state cannot be queried
    [[nodiscard]] std::optional<bool> exited() const noexcept {
        try {
            return !process_ || process_->has_exited();
        }
        catch (...) {
            return std::nullopt;
        }
    }

    // Whether a running server, started in the current directory by another object, reports that it listens on the
    // port; the report holds the process id of the server and the port
    [[nodiscard]] bool served_from_here() const {
        const std::string prefix = "ecflow_server." + port_ + ".";
        std::error_code error;
        for (auto entry = fs::directory_iterator(fs::current_path(), error);
             !error && entry != fs::directory_iterator();
             entry.increment(error)) {
            const auto name = entry->path().filename().string();
            if (name.rfind(prefix, 0) != 0 || entry->path().extension() != ".listen") {
                continue;
            }
            std::ifstream in(entry->path());
            pid_t pid = 0;
            int port  = 0;
            if (in >> pid >> port && pid > 0 && port == std::stoi(port_) && (::kill(pid, 0) == 0 || errno == EPERM)) {
                return true;
            }
        }
        return false;
    }

    // Bounds the wait for the server to report that it listens
    static constexpr std::chrono::seconds start_timeout{60};
    // Bounds the wait for the server to exit once its termination is requested
    static constexpr std::chrono::seconds stop_timeout{60};
    // Counts the objects of the test program, to name their files
    inline static std::atomic<int> instances{0};

private:
    std::string port_;
    std::string host_;
    ecf::Host host_name_;
    bool remove_checkpt_file_after_server_exit_{true};
    bool remove_log_file_after_server_exit_{true};
    bool server_started_{false};
    std::unique_ptr<ecf::test::scaffold::Process> process_;
    fs::path report_;          // The file in which the server reports that it listens
    fs::path output_;          // The file receiving the output of the server
    bool created_lock_{false}; ///< Whether the lock of the port belongs to the object
    bool port_in_use_{false};  ///< Whether the last start failed because another process held the port
};
