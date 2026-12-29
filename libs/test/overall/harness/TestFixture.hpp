// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief This Fixture facilitates the test of client/server on different platforms
///
/// In order to carry out the test, we must have a common file system.
/// We will use $SCRATCH as this is accessible by both client and server.
/// This means copying over the test data
///

#include <optional>
#include <string>

#include "LocalServerLauncher.hpp"
#include "ScratchDir.hpp"
#include "ecflow/client/ClientInvoker.hpp"

class Defs;

//
// Static data is needed, since the test cases have no access to the instance of a global fixture
//
struct TestFixture
{

    ///
    /// @brief Launches a local server; with ECF_HOST defined, uses the server that already runs on that host.
    ///
    /// @param[in] project_test_dir Directory of the tests, relative to the root of the sources
    /// @throws ecf::test::Abort, or another exception, if the server cannot be used; what was started is then released
    ///
    explicit TestFixture(const std::string& project_test_dir);

    ///
    /// @brief Does the same for the tests of libs/test/overall.
    ///
    TestFixture();

    ///
    /// @brief Terminates the server, and removes the files of the tests.
    ///
    ~TestFixture();

    static int job_submission_interval();

    /// The location of ECF home will vary. If client/server on same machines we
    /// return test data location. Otherwise we need return a common file system location
    /// that was created in the constructor
    static std::string smshome();

    /// If running locally returns  location of client exe, if a server is on a remote
    /// machine, we need to determine its location.
    // Several options:
    //    a/ Search for hard code path
    //    b/ Ask server about test data, i.e. client exe path, log file location , etc
    //       More flexible
    static std::string theClientExePath();

    /// When multiple tests are run , we need to clear the log file
    static void clearLog();

    /// When local just returns ecf.log, when remote return path to log file
    static std::string pathToLogFile();

    /// Given a task name like "a" find the first task matching that name
    /// and returns is abs node path
    static std::string taskAbsNodePath(const Defs& theDefs, const std::string& taskName);

    /// Location of the includes used in the ecf file
    static std::string includes();

    /// Retrieve the server version
    ///
    /// This allows to ignore some tests, which is useful when testing old servers using new clients
    ///
    static const std::string& server_version();

    // Use for all comms with server
    static ClientInvoker& client();
    static const std::string& port() { return port_; }

private:
    static std::string local_ecf_home();

    ///
    /// @brief Prepares the directories, and launches the local server or finds the external one.
    ///
    /// @param[in] project_test_dir Directory of the tests, relative to the root of the sources
    ///
    void init(const std::string& project_test_dir);

    ///
    /// @brief Runs init(), and releases the local server and the reserved port when it throws.
    ///
    /// @param[in] project_test_dir The directory of the tests, as for init()
    /// @throws std::exception thrown by init(), once the local server and the port are released.
    ///
    void init_or_clean_up(const std::string& project_test_dir);

    ///
    /// @brief Returns whether the local server has exited.
    ///
    /// @return True when it has exited, or when there is none; false while it runs; none when its state cannot be
    ///         queried.
    ///
    static std::optional<bool> local_server_exited() noexcept;

    ///
    /// @brief Stops the local server through the client, and kills it when it does not exit within the deadline.
    ///
    /// A server that has already exited, or whose state cannot be queried, is sent no request.
    ///
    /// @return Whether the server had to be killed.
    ///
    static bool stop_local_server() noexcept;

private:
    static std::unique_ptr<ScratchDir> scratch_dir_;
    static std::string host_;
    static std::string port_;
    static std::string test_dir_;         // used when we have an external server, different platform
    static std::string project_test_dir_; // "Test" or "view"
    static LocalServer local_server_;     // the server launched by the fixture, without an external server
    static bool local_port_reserved_;     // whether the fixture reserved its port, for a local server
};
