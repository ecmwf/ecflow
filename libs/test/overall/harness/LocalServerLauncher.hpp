// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <memory>
#include <string>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// @brief A local ecFlow server, launched by LocalServerLauncher.
///
struct LocalServer
{
    std::unique_ptr<ecf::test::scaffold::Process> process; ///< The server, a child process of the test program
    fs::path output;                                       ///< The file receiving the output of the server
    fs::path report; ///< The file in which the server reports that it listens; removed by a clean exit
};

/**
 * This class is used to launch a local test server.
 */
class LocalServerLauncher {
public:
    ///
    /// @brief Sets the host of the server.
    ///
    /// @param[in] host The name of the host, not empty
    /// @return This launcher.
    /// @throws ecf::test::Abort if @p host is empty
    ///
    LocalServerLauncher& with_host(const std::string& host) {
        ECF_REQUIRE_MESSAGE(!host.empty(), "The host of the local server is empty");
        host_ = host;
        return *this;
    };

    ///
    /// @brief Sets the port of the server.
    ///
    /// @param[in] port The port, as text, not empty
    /// @return This launcher.
    /// @throws ecf::test::Abort if @p port is empty
    ///
    LocalServerLauncher& with_port(const std::string& port) {
        ECF_REQUIRE_MESSAGE(!port.empty(), "The port of the local server is empty");
        port_ = port;
        return *this;
    };

    ///
    /// @brief Sets the directory in which the server starts, and in which the files of its port are removed.
    ///
    /// @param[in] directory The directory; by default, the current directory
    /// @return This launcher.
    ///
    LocalServerLauncher& with_directory(const fs::path& directory) {
        directory_ = directory;
        return *this;
    }

    LocalServerLauncher& using_http(bool use_http = true) {
        use_http_ = use_http;
        return *this;
    };

    ///
    /// @brief Launches the server, and waits until it reports, with --listen_report_file, that it listens on its port.
    ///
    /// The server is a child process of the test program, started in its directory, whose output goes to the file
    /// ecflow_server.<port>.<pid>.<n>.out there; the files of the port there (log and checkpoints) are removed first.
    /// Another process answering on the port is never taken for the server. The server ignores ECF_HOME, ECF_LOG,
    /// ECF_CHECK and ECF_CHECKOLD, when they are defined, so that its log and checkpoints are in its directory.
    ///
    /// @return The launched server, listening on its port.
    /// @throws std::runtime_error if the server exits, or does not report within the deadline; the server is then
    ///         killed, its output is part of the message, and its files are removed.
    ///
    [[nodiscard]] LocalServer launch();

    ///
    /// @brief Bounds the wait for the server to report that it listens.
    ///
    static constexpr std::chrono::seconds startup_timeout{60};

    static int job_submission_interval() {

        // Configure the server with a short job submission interval.
        // For each 'n' seconds of job submission interval the calendar
        // is typically incremented by 1 minute. Hence speeding up the
        // time and thus the testing. See Calendar for further details.

#if defined(HPUX) || defined(_AIX)
        int jobSubmissionInterval = 6; // HPUX and AIX are slow
#else
        int jobSubmissionInterval = 3;
#endif
        return jobSubmissionInterval;
    }

private:
    std::string host_        = ecf::string_constants::localhost;
    std::string port_        = ecf::string_constants::default_port_number;
    fs::path directory_      = fs::current_path();
    bool use_http_           = false;
    int submission_interval_ = job_submission_interval();
};
