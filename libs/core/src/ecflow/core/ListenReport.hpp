// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <sys/types.h>

#include "ecflow/core/Filesystem.hpp"

namespace ecf {

///
/// @brief Reports, in a file, that the calling process listens on a port, for as long as the object exists.
///
/// The report is a single line, "<process id> <port>", followed by a newline. It is written to a temporary file with
/// a name drawn at random, created exclusively in the directory of the report, which is then renamed to the report: a
/// reader never sees a partial report, and an existing file or symbolic link at the place of the report is replaced,
/// never followed.
///
/// The report is removed on destruction, only if it still names the calling process and the port, so that a report
/// written since by another process is left in place. A process that ends without destroying the object (for
/// example, when killed) leaves the report behind: a reader checks that the process it names is still running.
///
class ListenReport {
public:
    ///
    /// @brief Writes the report of the calling process listening on the given port.
    ///
    /// @param[in] file The report to write, made absolute against the current working directory
    /// @param[in] port The port on which the calling process listens
    /// @throws std::runtime_error when @p file is empty, or when the report cannot be written; no temporary file is
    ///         then left behind.
    ///
    ListenReport(fs::path file, int port);

    ///
    /// @brief Removes the report, when it still names the calling process and the port.
    ///
    /// Never throws; a report that cannot be removed is left in place.
    ///
    ~ListenReport();

    ListenReport(const ListenReport&)            = delete;
    ListenReport& operator=(const ListenReport&) = delete;
    ListenReport(ListenReport&&)                 = delete;
    ListenReport& operator=(ListenReport&&)      = delete;

    ///
    /// @brief Returns whether the given file is a report naming the given process and port.
    ///
    /// @param[in] file The file to check
    /// @param[in] pid The process id expected in the report
    /// @param[in] port The port expected in the report
    /// @return True only when the file is a regular file, not a symbolic link, whose content is exactly the report
    ///         of @p pid listening on @p port; false otherwise, including when the file cannot be read. Reads at
    ///         most one byte more than such a report, and never blocks on a FIFO.
    ///
    [[nodiscard]] static bool reports(const fs::path& file, pid_t pid, int port);

private:
    fs::path file_;
    int port_;
};

} // namespace ecf
