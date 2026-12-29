// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <future>
#include <iterator>
#include <list>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <boost/asio.hpp>

#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

///
/// Helpers shared by the s_foolproof.server_startup suites, which launch ecflow_server directly to check its start-up.
///
namespace ecf::test::foolproof {

///
/// @brief Clears, for the lifetime of the object, every environment variable read by ecflow_server or its clients.
///
/// ECF_PASSWD and ECF_CUSTOM_PASSWD are set to an empty value instead, so that the clients of the test read no
/// password file, in particular none of the default files of the user running the test; launch_server() removes
/// both variables from the environment of the server, which then takes its own default password files.
///
/// Settings applied after construction (for example with WithTestEnvironmentVariable) are not affected.
///
class ClearedServerEnvironment {
public:
    ClearedServerEnvironment() {
        for (const auto* name : {"ECF_HOME",
                                 "ECF_PORT",
                                 "ECF_LOG",
                                 "ECF_CHECK",
                                 "ECF_CHECKOLD",
                                 "ECF_LISTS",
                                 "ECF_CHECKINTERVAL",
                                 "ECF_PRUNE_NODE_LOG",
                                 "ECF_TASK_THRESHOLD",
                                 "ECF_SSL",
                                 "ECF_DEBUG_SERVER",
                                 "ECF_USER",
                                 "ECF_HOST",
                                 "ECF_PASS",
                                 "ECF_PASSWORD"}) {
            cleared_.emplace_back(name);
        }
        for (const auto* name : {"ECF_PASSWD", "ECF_CUSTOM_PASSWD"}) {
            emptied_.emplace_back(name, "");
        }
    }

private:
    std::list<ecf::test::scaffold::WithoutTestEnvironmentVariable> cleared_;
    std::list<ecf::test::scaffold::WithTestEnvironmentVariable> emptied_;
};

///
/// @brief Returns the path of the ecflow_server executable of the build under test.
///
inline fs::path ecflow_server_executable() {
    return fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_server";
}

///
/// @brief Launches the ecflow_server executable of the build under test, without the empty password file variables.
///
/// @param[in] arguments The arguments of the server
/// @param[in] rest The remaining arguments of the Process constructor: the working directory, then optionally the
///                 output file
/// @return The launched server process.
///
template <typename... Rest>
ecf::test::scaffold::Process launch_server(const std::vector<std::string>& arguments, Rest&&... rest) {
    const auto command = ecf::test::scaffold::server_command_without_empty_password_file_variables(
        ecflow_server_executable(), arguments);
    return ecf::test::scaffold::Process(command.executable, command.arguments, std::forward<Rest>(rest)...);
}

///
/// @brief Reserves a free local port, scanning upwards from the base port assigned to the server start-up tests.
///
/// @return The reserved port, locked for the lifetime of the returned object.
/// @throws std::runtime_error if ECF_TEST_SERVER_STARTUP_PORT_BASE is not set (it is set by the CMake test
/// definition).
///
inline ecf::test::scaffold::Port reserve_port() {
    const char* base = std::getenv("ECF_TEST_SERVER_STARTUP_PORT_BASE");
    if (base == nullptr) {
        throw std::runtime_error(
            "ECF_TEST_SERVER_STARTUP_PORT_BASE is not defined (it is set by the CMake test definition)");
    }
    const auto base_port = static_cast<ecf::test::scaffold::Port::port_t>(std::stoul(base));
    return ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{base_port}).create();
}

///
/// @brief Attempts a single TCP connection to the given local port.
///
/// @param[in] port Local port to connect to
/// @return The connection error; empty when a listener accepted the connection.
///
inline boost::system::error_code connect_once(std::uint32_t port) {
    boost::asio::io_context io;
    boost::asio::ip::tcp::socket socket(io);
    boost::system::error_code error;
    socket.connect({boost::asio::ip::address_v4::loopback(), static_cast<unsigned short>(port)}, error);
    return error;
}

///
/// @brief Reports whether the given local port refuses connections, as it does when no server listens on it.
///
/// @param[in] port Local port to probe
/// @return The connection error, compared by the caller with boost::asio::error::connection_refused.
///
inline boost::system::error_code probe_no_listener(std::uint32_t port) {
    return connect_once(port);
}

///
/// @brief Accepts the start of a server launched by a test only once the server reports that it listens on its port.
///
/// The server reports, with --listen_report_file, in a file of a directory of its own, removed with this object, so
/// that the directories prepared by the test stay unchanged. Another process answering on the port is not accepted.
///
class StartupReport {
public:
    StartupReport() = default;

    ///
    /// @brief Returns the arguments of the server, followed by the option that selects the report file.
    ///
    /// @param[in] args The other arguments of the server
    /// @return The arguments to launch the server with.
    ///
    [[nodiscard]] std::vector<std::string> with(std::vector<std::string> args) const {
        args.push_back("--listen_report_file=" + file().string());
        return args;
    }

    ///
    /// @brief Returns the absolute path of the report file.
    ///
    [[nodiscard]] const fs::path& file() const { return file_; }

    ///
    /// @brief Waits for the given server to report that it listens on the given port.
    ///
    /// The server is left running, or unreaped, for the test to stop.
    ///
    /// @param[in] server The launched server, whose arguments came from with()
    /// @param[in] port The port of the server
    /// @param[in] timeout The upper bound of the wait
    /// @return An empty text when the server listens; otherwise, the reason, followed by the output of the server
    ///         when it exited.
    ///
    [[nodiscard]] std::string
    wait_for(const ecf::test::scaffold::Process& server,
             std::uint32_t port,
             std::chrono::seconds timeout = ecf::test::scaffold::server_startup_timeout) const {
        using ecf::test::scaffold::ListenReportOutcome;
        try {
            switch (ecf::test::scaffold::wait_for_listen_report(server, file(), static_cast<int>(port), timeout)) {
                case ListenReportOutcome::listening:
                    return {};
                case ListenReportOutcome::exited:
                    return "the server exited before reporting that it listens, output:\n" + server.read_stdout() +
                           server.read_stderr();
                case ListenReportOutcome::timed_out:
                    return "the server did not report that it listens within " + std::to_string(timeout.count()) + " s";
            }
        }
        catch (const std::exception& e) {
            return std::string{"the report of the server could not be queried: "} + e.what();
        }
        return "the report of the server could not be queried";
    }

private:
    ecf::test::scaffold::Directory directory_{ecf::test::scaffold::MakeDirectory{}.create()};
    /// Resolved once, for the server and the wait
    fs::path file_{fs::absolute(directory_.path()) / "ecflow_server.listen"};
};

///
/// @brief Outcome of waiting for a launched server to exit.
///
struct ServerExit
{
    bool exited{false}; ///< True when the server exited by itself within the timeout
    int status{0};      ///< Exit status, or the terminating signal when the wait timed out
    std::string output; ///< Standard output followed by standard error
};

///
/// @brief Waits, with a bound, for a launched server to exit, terminating it when the timeout expires.
///
/// @param[in,out] process Launched server; reaped on return
/// @param[in] timeout Upper bound of the wait
/// @return Whether the server exited by itself, its exit status and its output.
///
inline ServerExit wait_for_exit(ecf::test::scaffold::Process& process,
                                std::chrono::seconds timeout = ecf::test::scaffold::server_startup_timeout) {
    auto completion = std::async(std::launch::async, [&process] { return process.wait(); });
    ServerExit result;
    result.exited = completion.wait_for(timeout) == std::future_status::ready;
    if (!result.exited) {
        process.terminate();
    }
    result.status = completion.get();
    result.output = process.read_stdout() + process.read_stderr();
    return result;
}

///
/// @brief Configures a client for a single, bounded connection attempt to a local test server.
///
/// @param[in,out] client Client to configure; errors are reported through return values, not exceptions
/// @param[in] host Server host name
/// @param[in] port Server port
///
inline void configure_client(ClientInvoker& client, const std::string& host, std::uint32_t port) {
    client.set_throw_on_error(false);
    client.set_host_port(host, std::to_string(port));
    client.set_connection_attempts(1);
    client.set_connect_timeout(std::chrono::seconds(5));
}

///
/// @brief Reads the exact bytes of a file owned by the test.
///
/// @param[in] path Readable file path
/// @return The complete file contents, including whitespace and final newlines.
///
inline std::string read_file_bytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    ECF_REQUIRE_MESSAGE(input.is_open(), "Unable to read test file: " << path);
    std::string result{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    ECF_REQUIRE_MESSAGE(!input.bad(), "Unable to finish reading test file: " << path);
    return result;
}

} // namespace ecf::test::foolproof
