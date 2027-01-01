// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>

#include <boost/asio/error.hpp>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/ListenReport.hpp"
#include "ecflow/test/scaffold/Process.hpp"

namespace ecf::test::scaffold {

///
/// @brief How the wait for the listen report of a launched child ends.
///
enum class ListenReportOutcome {
    listening, ///< The report names the child and the port: the child listens
    exited,    ///< The child exited before the report named it
    timed_out  ///< The deadline passed before the report named the child
};

///
/// @brief Waits, with a bound, for a launched child to report that it listens on the given port.
///
/// The start of a daemon (ecflow_server, ecflow_http) launched with --listen_report_file is accepted only on a report
/// that names the process id of the child and the expected port, since another process can answer on the port. The
/// deadline is checked after the report is read, so that a report written after the deadline is never accepted.
///
/// @param[in] process The launched child
/// @param[in] file The listen report given to the child
/// @param[in] port The port expected in the report
/// @param[in] timeout Upper bound of the wait
/// @param[in] interval Pause between two reads of the report, cut to the time left before the deadline; a pause shorter
///            than 1 ms is taken as 1 ms
/// @return How the wait ended (see ListenReportOutcome).
/// @throws std::system_error if the state of the child cannot be queried (see Process::has_exited()).
///
[[nodiscard]] inline ListenReportOutcome
wait_for_listen_report(const Process& process,
                       const fs::path& file,
                       int port,
                       std::chrono::milliseconds timeout,
                       std::chrono::milliseconds interval = std::chrono::milliseconds(50)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
        if (process.has_exited()) {
            return ListenReportOutcome::exited;
        }
        const bool reported = ecf::ListenReport::reports(file, process.pid(), port);
        if (std::chrono::steady_clock::now() > deadline) {
            return ListenReportOutcome::timed_out;
        }
        if (reported) {
            return ListenReportOutcome::listening;
        }
        const auto left =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        std::this_thread::sleep_for(std::max(std::min(interval, left), std::chrono::milliseconds(1)));
    }
}

///
/// @brief Determines whether the output of a server that exited states that its port was already in use.
///
/// Only this cause is worth another attempt on another port: any other one would be the same there. The server finds
/// it when it binds the port or, when two servers bind the port before either listens, when it listens.
///
/// @param[in] output The output of the server
/// @param[in] port The port given to the server
/// @return True when the server could not bind or listen on the port, because another socket holds it.
///
[[nodiscard]] inline bool reports_port_in_use(const std::string& output, const std::string& port) {
    // The text of the cause is that of the C library, which differs between systems
    const auto cause = boost::system::error_code(boost::asio::error::address_in_use).message();
    return output.find("Could not bind port " + port + ": " + cause) != std::string::npos ||
           output.find("Could not listen on port " + port + ": " + cause) != std::string::npos;
}

} // namespace ecf::test::scaffold
