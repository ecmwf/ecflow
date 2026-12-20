// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestFixture.hpp"

#include <cassert>
#include <chrono>
#include <fstream> // for ofstream
#include <iostream>
#include <optional>
#include <system_error>
#include <thread>

#include "LocalServerLauncher.hpp"
#include "SCPort.hpp"
#include "TestHelper.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/client/ClientEnvironment.hpp" // needed for static ClientEnvironment::hostSpecified(); ONLY
#include "ecflow/client/Rtt.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/EcfPortLock.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"

#ifdef DEBUG
std::string rtt_filename = "rtt.dat";
#else
std::string rtt_filename = "rtt_d.dat";
#endif
std::unique_ptr<ScratchDir> TestFixture::scratch_dir_;
std::string TestFixture::host_;
std::string TestFixture::port_;
std::string TestFixture::test_dir_;
std::string TestFixture::project_test_dir_ = "libs/test/overall";
LocalServer TestFixture::local_server_;
bool TestFixture::local_port_reserved_ = false;

using namespace ecf;
using ecf::test::scaffold::EcfPortLock;

namespace /* anonymous */ {

bool is_external_server_running_remotelly(std::string_view host) {
    return !host.empty() && host != ecf::string_constants::localhost;
}

bool is_external_server_running_locally(std::string_view host) {
    return !host.empty() && host == ecf::string_constants::localhost;
}

bool is_local_server(std::string_view host) {
    return host.empty() || host == ecf::string_constants::localhost;
}

} // namespace

// ************************************************************************************************
// For test purpose the server can be started:
//
//  (1) Externally but on a different platform. by defining env variable: export ECF_HOST=itanium
//      In this case we NEED to copy the test data, so that it is
//      accessible by the client AND server
//  (2) Externally but on the same machine. by defining env variable: export ECF_HOST=localhost
//      WHY? To test for memory leak. (i.e. with valgrind)
//  (3) By this test fixture
//
//  When invoking the server Externally _MUST_ use   .
//     ./Server/bin/gcc.<version>/debug/server --ecfinterval=2
//        The --ecfinterval=2 is _important_ or test will take a long time
// ************************************************************************************************

// Uncomment to preserve the files for test
// #define DEBUG_HOST_SERVER 1
#define DEBUG_LOCAL_SERVER 1

TestFixture::TestFixture(const std::string& project_test_dir) {
    init_or_clean_up(project_test_dir);
}

TestFixture::TestFixture() {
    init_or_clean_up("libs/test/overall");
}

void TestFixture::init_or_clean_up(const std::string& project_test_dir) {
    try {
        init(project_test_dir);
    }
    catch (...) {
        // The destructor does not run when the constructor throws: the server launched, and the port reserved, by the
        // fixture are released here
        if (local_server_.process) {
            local_server_.process->terminate();
            std::error_code ignored;
            fs::remove(local_server_.report, ignored);
            local_server_ = LocalServer{};
        }
        if (local_port_reserved_) {
            // Without an exception, so that the one of the set-up propagates
            std::error_code ignored;
            fs::remove(ecf::test::scaffold::LockFile::port_lock_path(port_), ignored);
            local_port_reserved_ = false;
        }
        throw;
    }
}

ClientInvoker& TestFixture::client() {
    static ClientInvoker theClient_;
    return theClient_;
}

void TestFixture::init(const std::string& project_test_dir) {
    TestFixture::project_test_dir_ = project_test_dir;
    auto test_dir                  = local_ecf_home();
    std::cout << "TestFixture::TestFixture() project_test_dir      :" << project_test_dir << "\n";
    std::cout << "TestFixture::TestFixture() local_ecf_home        :" << test_dir << "\n";
    std::cout << "TestFixture::TestFixture() cwd                   :" << fs::current_path() << "\n";

    if (!fs::exists(test_dir)) {
        fs::create_directories(test_dir);
    }

    // client side file for recording all ClientInvoker round trip times
    fs::remove(rtt_filename);
    Rtt::create(rtt_filename);

    // ********************************************************
    // Note: Global fixture Constructor cannot use BOOST macro
    // ********************************************************

    // Let first see if we need do anything. If ECF_HOST is specified (ie the name
    // of the machine, which has the ecflow server), only then do we need to do anything.
    // The server must have access to the file system specified by ECF_HOME.
    // This becomes an issue when the server is on a different machine
    host_ = ClientEnvironment::hostSpecified();
    port_ = ClientEnvironment::portSpecified(); // returns ECF_PORT, otherwise Str::DEFAULT_PORT_NUMBER
#ifdef ECF_OPENSSL
    if (ecf::environment::has("ECF_SSL")) {
        std::cout << "   Openssl enabled\n";
    }
#endif
    if (is_external_server_running_remotelly(host_)) {

        // Option (1)
        //
        // Going to perform the tests using an external server, running on a remote machine.
        // We require the external server file system to be mounted locally,
        // and use the $SCRATCH environment variable to locate the mount point of the server data.
        // This allows to deploy the necessary test data, reset ECF_HOME, and configure the server.

        client().set_host_port(host_, port_);

        std::cout << "   _EXTERNAL_ SERVER running on a _REMOTE_ platform";
        std::cout << " (" << host_ << ":" << port_ << ").\n";

        scratch_dir_ = std::make_unique<ScratchDir>();

        if (const auto& d = scratch_dir_->test_dir(); fs::exists(d)) {
            fs::remove_all(d);
        }

        {
            auto success = File::createDirectories(scratch_dir_->home_dir());
            BOOST_REQUIRE_MESSAGE(success, "Create the home directory inside the $SCRATCH");
        }
        {
            auto success = fs::exists(scratch_dir_->home_dir());
            BOOST_REQUIRE_MESSAGE(success, "The home directory inside the $SCRATCH exists");
        }
        { // Ensure that local includes data exists, before attempting to copy it into $SCRATCH
            auto success = fs::exists(includes());
            BOOST_REQUIRE_MESSAGE(success, "The includes directory exists");
        }

        std::cout << " Copying test data ...\n";
        // Copy over the includes directory to the SCRATCH area.
        std::string scratchIncludes = scratch_dir_->test_dir() + "/";
        std::string do_copy         = "cp -r " + includes() + " " + scratchIncludes;
        if (system(do_copy.c_str()) != 0) {
            assert(false);
        }

        // clear log file
        clearLog();
    }
    else if (is_external_server_running_locally(host_)) {

        // Option (2)
        //
        // Going to perform the tests using an external server, running on the local machine.

        client().set_host_port(host_, port_);

        std::cout << "   _EXTERNAL_ SERVER running on the _LOCAL_ platform";
        std::cout << " (" << client().host() << ":" << client().port() << ").\n";

        // Print the server stats before we start + checks if it is up and running::
        client().set_cli(true); // so server stats are written to standard out
        if (client().stats() != 0) {
            std::cout << "   ClientInvoker " << CtsApi::stats() << " failed: " << client().errorMsg()
                      << ". Is the server running?\n";
            assert(false);
        }
        client().set_cli(false);

        // log file may have been deleted, by previous tests. Create a new log file
        std::string the_log_file = TestFixture::pathToLogFile();
        if (!fs::exists(the_log_file)) {
            std::cout << "   Log file " << the_log_file << " does NOT exist, attempting to recreate\n";
            std::cout << "   Creating new log(via remote server) file " << the_log_file << "\n";
            if (0 == client().new_log(the_log_file)) {
                client().logMsg("Created new log file. msg sent to force new log file to be written to disk");
            }
            else {
                std::cout << "   Log file " << TestFixture::pathToLogFile() << " creation failed "
                          << client().errorMsg() << "\n";
            }
        }
        else {
            std::cout << "   Log file " << the_log_file << " already exists\n";
        }
    }
    else {

        // Option (3)
        //
        // Going to perform the tests using a server launched as part of the test setup.

        // Update ClientInvoker with local host and port
        host_                = ecf::string_constants::localhost;
        port_                = ecf::SCPort::find_available_port(port_);
        local_port_reserved_ = true;
        client().set_host_port(host_, port_);

        std::cout << "   _LOCAL_ SERVER running on the _LOCAL_ platform";
        std::cout << " (" << host_ << ":" << port_ << ").\n";

        bool use_http = false;
        if (auto found = ecf::environment::fetch("ECF_TEST_USING_HTTP"); found) {
            use_http = found.value() == "1";
            client().enable_http();
            client().debug(true);
        }

        // Throws, and fails the set-up of the tests, when the server does not report that it listens on its port
        // clang-format off
        local_server_ = LocalServerLauncher{}
            .with_host(host_)
            .with_port(port_)
            .using_http(use_http)
            .launch();
        // clang-format on
    }

    // Ping the server to see if it runs: a local server has already reported that it listens, and an external server
    // is given 60 seconds to answer
    if (!client().wait_for_server_reply()) {
        std::cout << "   Ping server on " << client().host() << ecf::string_constants::colon << client().port()
                  << " failed. Is the server running ? " << client().errorMsg() << "\n";
        assert(false);
    }
    std::cout << "   Ping OK: server running on:  " << client().host() << ecf::string_constants::colon
              << client().port() << "\n";

    // Log file must exist, otherwise test will not work. Log file required for comparison
    if (!fs::exists(TestFixture::pathToLogFile())) {
        std::cout << "   Log file " << TestFixture::pathToLogFile() << " does not exist *************************** \n";
        assert(false);
    }

    // Check host and port match
    assert(host_ == client().host());
    assert(port_ == client().port());
}

TestFixture::~TestFixture() {
    // Note: Global fixture Destructor cannot use BOOST macro
    std::cout << "TestFixture::~TestFixture() " << client().host() << ":" << client().port() << "\n";

    // Whether the local server had to be killed; asserted once the port is released, so only without NDEBUG
    bool local_server_killed = false;

    // destructors should not allow exception propagation
    try {
#ifndef DEBUG_HOST_SERVER
        if (!host_.empty() && fs::exists(test_dir_)) {
            fs::remove_all(test_dir_);
        }
#endif
#ifndef DEBUG_LOCAL_SERVER
        if (fs::exists(local_ecf_home())) {
            fs::remove_all(local_ecf_home());
        }
#endif

        client().set_cli(true);             // so server stats are written to standard out
        client().set_throw_on_error(false); // destructors should not allow exception propagation
        // No request is sent to the port of a local server that has already exited
        if (!local_server_.process || local_server_exited() == std::optional<bool>{false}) {
            std::cout << "   Print the server suites\n";
            if (client().suites() != 0) {
                std::cout << "TestFixture::~TestFixture(): ClientInvoker " << CtsApi::suites()
                          << " failed: " << client().errorMsg() << "\n";
            }

            std::cout << "   Print the server stats\n";
            if (client().stats() != 0) {
                std::cout << "TestFixture::~TestFixture(): ClientInvoker " << CtsApi::stats()
                          << " failed: " << client().errorMsg() << "\n";
            }
        }

        if (local_server_.process) {
            local_server_killed = stop_local_server();
        }
        else {
            std::cout << "   Terminate the external server, as all suites are complete\n";
            if (client().terminateServer() != 0) {
                std::cout << "TestFixture::~TestFixture():  ClientInvoker " << CtsApi::terminateServer()
                          << " failed: " << client().errorMsg() << "\n";
                EcfPortLock::remove(port_);
                assert(false);
            }
            sleep(1); // allow time to update log file
        }

        std::cout << "   Remove the generated check point files, at end of test\n";
        Host host;
        fs::remove(host.ecf_log_file(port_));
        fs::remove(host.ecf_checkpt_file(port_));
        fs::remove(host.ecf_backup_checkpt_file(port_));

        std::cout << "   remove the lock file\n";
        EcfPortLock::remove(port_);
        local_port_reserved_ = false;

        std::cout << "   Rtt::destroy(), so that we flush the rtt_filename\n";
        Rtt::destroy();

        std::cout
            << "\nTiming: *NOTE*: The child commands *NOT* recorded. Since its a separate exe(ecflow_client), called "
               "via .ecf script\n";
        std::cout << Rtt::analysis(rtt_filename); // report round trip times
        fs::remove(rtt_filename);
    }
    catch (std::exception& ex) {
        std::cout << "TestFixture::~TestFixture() caught exception " << ex.what() << "\n";
    }
    catch (...) {
        std::cout << "TestFixture::~TestFixture() caught unknown exception\n";
    }
    if (local_server_.process) {
        // A step of the tear-down failed before the local server was stopped
        local_server_killed = stop_local_server() || local_server_killed;
    }
    if (local_port_reserved_) {
        // A step of the tear-down failed before the port was released
        std::error_code ignored;
        fs::remove(ecf::test::scaffold::LockFile::port_lock_path(port_), ignored);
        local_port_reserved_ = false;
    }

    std::cout << "TestFixture::~TestFixture() END\n";
    // Only without NDEBUG, as for the failed termination of an external server
    assert(!local_server_killed);
}

std::optional<bool> TestFixture::local_server_exited() noexcept {
    try {
        return !local_server_.process || local_server_.process->has_exited();
    }
    catch (...) {
        return std::nullopt;
    }
}

bool TestFixture::stop_local_server() noexcept {
    try {
        // destructors should not allow exception propagation
        client().set_throw_on_error(false);
        // A server that has already exited is only reaped: a request would reach whatever now holds the port. A server
        // whose state cannot be queried is killed without a request, for the same reason
        const auto state        = local_server_exited();
        const bool exited_early = state == std::optional<bool>{true};
        if (exited_early) {
            std::cout << "TestFixture::~TestFixture(): the server exited before the end of the tests, see "
                      << local_server_.output.string() << "\n";
        }
        else if (!state.has_value()) {
            std::cout << "TestFixture::~TestFixture(): the state of the server on port " << port_
                      << " cannot be queried; killed without a request\n";
        }
        else {
            std::cout << "   Terminate the server, as all suites are complete\n";
            if (client().terminateServer() != 0) {
                // The server may have stopped on its own; its exit decides
                std::cout << "TestFixture::~TestFixture():  ClientInvoker " << CtsApi::terminateServer()
                          << " failed: " << client().errorMsg() << "\n";
            }
            // The exit of the server itself is awaited, rather than the silence of the port, which another process can
            // take as soon as the server releases it
            const auto deadline = std::chrono::steady_clock::now() + LocalServerLauncher::startup_timeout;
            while (local_server_exited() == std::optional<bool>{false} && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }

        const bool killed = local_server_exited() != std::optional<bool>{true};
        if (killed) {
            std::cout << "TestFixture::~TestFixture(): failed to terminate the server on port " << port_
                      << ", killed instead; see " << local_server_.output.string() << "\n";
        }
        // Reaps the server, which has exited, or kills it, when it still runs
        local_server_.process->terminate();
        std::error_code ignored;
        // The server removes its report only on a clean exit
        fs::remove(local_server_.report, ignored);
        if (!killed && !exited_early) {
            // The output is kept for diagnosis when the server exited early, or had to be killed
            fs::remove(local_server_.output, ignored);
        }
        local_server_ = LocalServer{};
        return killed;
    }
    catch (...) {
        std::cout << "TestFixture::~TestFixture(): failed to stop the server on port " << port_ << ", killed instead\n";
        if (local_server_.process) {
            local_server_.process->terminate();
        }
        std::error_code ignored;
        fs::remove(local_server_.report, ignored);
        local_server_ = LocalServer{};
        return true;
    }
}

int TestFixture::job_submission_interval() {
    return LocalServerLauncher::job_submission_interval();
}

std::string TestFixture::smshome() {
    if (is_local_server(TestFixture::host_)) {
        return local_ecf_home();
    }
    return scratch_dir_->home_dir();
}

std::string TestFixture::theClientExePath() {
    std::string extra_options = "";
    if (auto var = ecf::environment::fetch("ECF_TEST_USING_HTTP"); var) {
        extra_options = " --http";
    }

    if (is_local_server(TestFixture::host_)) {
        return File::find_ecf_client_path() + extra_options;
    }
    else if (auto client_path_p = ecf::environment::fetch("ECF_CLIENT_EXE_PATH"); client_path_p) {
        return client_path_p.value() + extra_options;
    }
    else {
        // Try this before complaining
        std::string path = "/usr/local/apps/ecflow/current/bin/ecflow_client";
        if (fs::exists(path)) {
            return path + extra_options;
        }

        std::cout << "Please set ECF_CLIENT_EXE_PATH. This needs to be set to path to the client executable\n";
        std::cout << "The client must be the one that was built on the same platform as the server\n";
        assert(false);
        return std::string(); // This is needed to silence compiler warnings about no return
    }
}

void TestFixture::clearLog() {

    // Cannot remove log on remote server, just clear the log file
    client().clearLog();
}

std::string TestFixture::pathToLogFile() {
    if (is_local_server(TestFixture::host_)) {
        Host host;
        return host.ecf_log_file(port_);
    }

    if (auto var = ecf::environment::fetch("ECF_LOG"); var) {
        return var.value();
    }
    else {
        std::cout << "TestFixture::pathToLogFile(): assert failed\n";
        std::cout << "Please set ECF_LOG. This needs to be set to path to the log file\n";
        std::cout << "that can be seen by the client and server\n";
        assert(false);
        return std::string(); // This is needed to silence compiler warnings about no return
    }
}

std::string TestFixture::local_ecf_home() {
    std::string compiler = "unknown";
#if defined(_AIX)
    compiler = "aix";
#elif defined(HPUX)
    compiler = "hpux";
#else
    #if defined(__clang__)
    compiler = "clang";
    #elif defined(__INTEL_COMPILER)
    compiler = "intel";
    #elif defined(_CRAYC)
    compiler = "cray";
    #else
    compiler = "gnu";
    #endif
#endif

    std::string build_type = "unknown";
#ifdef DEBUG
    build_type = "debug";
#else
    build_type = "release";
#endif

    auto pid = getpid();
    std::string rel_path =
        "data/ECF_HOME__" + build_type + "__" + compiler + "__pid" + ecf::convert_to<std::string>(pid) + "__";

    // Allow post-fix to be added, to allow test to run in parallel
    if (auto custom_postfix = ecf::environment::fetch("TEST_ECF_HOME_POSTFIX"); custom_postfix) {
        rel_path += custom_postfix.value();
    }

    std::string absolute_path = File::test_data_in_current_dir(rel_path);
    return absolute_path;
}

std::string TestFixture::includes() {
    // Get to the root source directory
    std::string includes_path = File::root_source_dir();
    includes_path += "/";
    includes_path += project_test_dir_;
    includes_path += "/data/includes";
    // std::cout << "includes_path = " << includes_path << " ==============================================\n";
    return includes_path;
}

/// Given a task name like "a" find the first task matching that name and return the absolute node path
std::string TestFixture::taskAbsNodePath(const Defs& theDefs, const std::string& taskName) {
    auto tasks = ecf::get_all_tasks(theDefs);
    for (auto task : tasks) {
        if (task->name() == taskName) {
            return task->absNodePath();
        }
    }

    std::cout << "TestFixture::taskAbsNodePath: assert failed: Could not find task " << taskName << "\n";
    assert(false); // could not find the task ??
    return std::string();
}

const std::string& TestFixture::server_version() {
    client().server_version();
    return TestFixture::client().get_string();
}
