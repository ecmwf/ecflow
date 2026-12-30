// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "LocalServerLauncher.hpp"

#include <atomic>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

namespace {

// Counts the servers launched by the test program, to name their files
std::atomic<int> launches{0};

// Reads the output of a server, and removes its files, whether the output can be read or not
std::string discard(const fs::path& output, const fs::path& report) noexcept {
    std::string contents = "(not available)";
    try {
        if (std::string read; ecf::File::open(output.string(), read)) {
            contents = std::move(read);
        }
    }
    catch (...) {
        // The files are removed all the same
    }
    std::error_code ignored;
    fs::remove(output, ignored);
    fs::remove(report, ignored);
    return contents;
}

} // namespace

LocalServer LocalServerLauncher::launch() {
    // (1) Clear previous execution artifacts, in the directory of the server, before launching it
    const auto directory = fs::absolute(directory_);
    ecf::Host h{host_};
    // Remove the log file, to ensure we start with a clean slate
    fs::remove(directory / h.ecf_log_file(port_));
    // Remove the check point files, otherwise server will load check point file
    fs::remove(directory / h.ecf_checkpt_file(port_));
    fs::remove(directory / h.ecf_backup_checkpt_file(port_));

    // (2) The files of this server only, so that another server on the same port neither removes nor overwrites them
    const auto name   = "ecflow_server." + port_ + "." + std::to_string(::getpid()) + "." + std::to_string(++launches);
    const auto output = directory / (name + ".out");
    const auto report = directory / (name + ".listen");
    std::error_code ignored;
    // A report left by an earlier run could name recycled process ids
    if (fs::is_regular_file(fs::symlink_status(report, ignored))) {
        fs::remove(report, ignored);
    }

    std::vector<std::string> args{"-d", "--port=" + port_};
    if (use_http_) {
        args.emplace_back("--http");
    }
    args.emplace_back("--ecfinterval=" + ecf::convert_to<std::string>(submission_interval_));
    args.emplace_back("--listen_report_file=" + report.string());

    // (3) Launch the server, without the password file variables emptied for the clients, nor those that would move its
    // log and checkpoints out of its directory, and accept it only on its own report
    auto removed = ecf::test::scaffold::empty_password_file_variables();
    for (const auto* variable : {"ECF_HOME", "ECF_LOG", "ECF_CHECK", "ECF_CHECKOLD"}) {
        if (ecf::environment::has(variable)) {
            removed.emplace_back(variable);
        }
    }
    const auto server  = ecf::File::find_ecf_server_path();
    const auto command = removed.empty() ? ecf::test::scaffold::Command{server, args}
                                         : ecf::test::scaffold::server_command_through_env(server, args, removed, {});
    auto process =
        std::make_unique<ecf::test::scaffold::Process>(command.executable, command.arguments, directory, output);
    std::cout << "   Local ecFlow server launched on port " << port_ << ", output in " << output.string() << std::endl;

    auto outcome = ecf::test::scaffold::ListenReportOutcome::timed_out;
    try {
        outcome = ecf::test::scaffold::wait_for_listen_report(*process, report, std::stoi(port_), startup_timeout);
    }
    catch (...) {
        // The server has to end before its output is removed
        process->terminate();
        discard(output, report);
        throw;
    }
    if (outcome == ecf::test::scaffold::ListenReportOutcome::listening) {
        return LocalServer{std::move(process), output, report};
    }

    // Reaped, or killed when it still runs
    process->terminate();
    const auto reason = outcome == ecf::test::scaffold::ListenReportOutcome::exited
                            ? "exited before reporting that it listens"
                            : "did not report that it listens within " + std::to_string(startup_timeout.count()) + " s";
    throw std::runtime_error("LocalServerLauncher: the server on port " + port_ + " " + reason + ", output:\n" +
                             discard(output, report));
}
