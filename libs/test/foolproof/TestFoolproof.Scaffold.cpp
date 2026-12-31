// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <future>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include <boost/asio.hpp>
#include <sys/stat.h>
#include <sys/wait.h>

#include "ecflow/test/scaffold/UnitTest.hpp"

#if defined(__linux__)
    #include <sys/ptrace.h>
    #include <sys/syscall.h>
#endif

#include "ServerStartup.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/ScopeExit.hpp"

namespace {

///
/// @brief Polls a child until it is reported as exited, for at most ten seconds.
///
/// @param[in] process The child to poll
/// @return True when the exit was reported within the bound.
///
bool wait_until_exited(const ecf::test::scaffold::Process& process) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
        if (process.has_exited()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

///
/// @brief Writes a listen report, as a launched child would.
///
/// @param[in] file The report file
/// @param[in] content The content of the report, e.g. "4321 3141\n"
///
void write_report(const fs::path& file, const std::string& content) {
    std::ofstream output(file, std::ios::binary | std::ios::trunc);
    output << content;
    ECF_REQUIREM(output.good(), {"Unable to write the report ", file});
}

///
/// @brief The argument that tells a test case that it runs in a supervised process, given after the options of
///        the runner.
///
/// @see check_passes_in_supervised_process, end_with_supervisor
///
constexpr const char* supervised_argument = "supervised";

///
/// @brief Runs a disabled test case of this suite in a new process of this test program, and checks that it passes.
///
/// A defect of the launcher can block the test case, or make it leave threads and children behind. The process runs in
/// a process group of its own, together with every child it starts: the whole group is killed at the end, or when the
/// time is up. The test case calls end_with_supervisor() first, for the group to end also when this program is stopped.
/// Neither the launch nor the supervision uses the launcher under test.
///
/// @param[in] name Name of the test case, in the suite S_Foolproof/T_Scaffold
///
void check_passes_in_supervised_process(const std::string& name) {
    const std::string program = ECF_TEST_FOOLPROOF_PROGRAM;
    const std::string filter  = "--run_test=S_Foolproof/T_Scaffold/" + name;
    std::array<char*, 5> argv{const_cast<char*>(program.c_str()),
                              const_cast<char*>(filter.c_str()),
                              const_cast<char*>("--"),
                              const_cast<char*>(supervised_argument),
                              nullptr};

    // The process reads the pipe, which ends when this program does: only this program holds the write end
    std::array<int, 2> lifeline{-1, -1};
    ECF_REQUIRE_EQUAL(::pipe(lifeline.data()), 0);
    const auto close_lifeline = ecf::test::scaffold::ScopeExit([lifeline] {
        ::close(lifeline[0]);
        ::close(lifeline[1]);
    });
    ECF_REQUIRE_NE(::fcntl(lifeline[1], F_SETFD, FD_CLOEXEC), -1);

    std::cout.flush();
    const pid_t pid = ::fork();
    if (pid == 0) {
        // Only async-signal-safe calls: another thread can have held a lock at the time of the fork
        if (::setpgid(0, 0) == 0 && ::dup2(lifeline[0], STDIN_FILENO) == STDIN_FILENO) {
            ::execv(argv[0], argv.data());
        }
        ::_exit(127);
    }
    ECF_REQUIRE_NE(pid, -1);
    ::setpgid(pid, pid); // Set by both, so that the group exists whichever runs first

    // The process is left unreaped until its group is killed, so that the id of the group stays reserved
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    siginfo_t info{};
    int queried = 0;
    do {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        info    = siginfo_t{};
        queried = ::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG | WNOWAIT);
    } while ((queried == 0 ? info.si_pid == 0 : errno == EINTR) && std::chrono::steady_clock::now() < deadline);
    const bool ended = queried == 0 && info.si_pid == pid;

    ::kill(-pid, SIGKILL);
    int status = 0;
    pid_t ret  = 0;
    do {
        ret = ::waitpid(pid, &status, 0);
    } while (ret == -1 && errno == EINTR);

    ECF_REQUIRE_EQUAL(ret, pid);
    ECF_REQUIREM(ended, {name, " did not end in time, and was killed"});
    ECF_CHECKM(WIFEXITED(status) && WEXITSTATUS(status) == 0,
               {name, " failed, with the raw status ", status, "; its output is above"});
}

///
/// @brief Restores a standard stream of this program on destruction, as it was on construction: open or closed.
///
class PreservedStream {
public:
    ///
    /// @brief Saves the stream.
    ///
    /// @param[in] fd The descriptor of the stream; it can be closed
    /// @throws std::system_error if the stream is open, and cannot be saved.
    ///
    explicit PreservedStream(int fd)
        : fd_{fd},
          saved_{::fcntl(fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1)} {
        if (saved_ == -1 && errno != EBADF) {
            throw std::system_error(errno, std::generic_category(), "Unable to save a standard stream");
        }
    }

    PreservedStream(const PreservedStream&)            = delete;
    PreservedStream& operator=(const PreservedStream&) = delete;

    ///
    /// @brief Restores the stream: open on the same file as on construction, or closed.
    ///
    ~PreservedStream() {
        if (saved_ == -1) {
            ::close(fd_);
            return;
        }
        ::dup2(saved_, fd_);
        ::close(saved_);
    }

private:
    int fd_;    ///< The descriptor of the stream
    int saved_; ///< A duplicate of the stream as it was on construction, or -1 when it was closed
};

///
/// @brief Kills the process group of this program as soon as its supervisor ends, for whatever reason.
///
/// @return False when the test case runs without check_passes_in_supervised_process(), for example because the whole
///         suite is selected by name: it must then return at once, as nothing limits its time.
///
bool end_with_supervisor() {
    const auto& suite = ecf::test::program();
    if (suite.argc < 2 || std::string(suite.argv[suite.argc - 1]) != supervised_argument) {
        std::cout << "Skipped: this scenario runs only in the process started by its test_process_* case" << std::endl;
        return false;
    }

    // The same command, given by hand, can share its group with other programs, and have no supervisor
    struct stat input{};
    ECF_REQUIRE_EQUAL(::getpgrp(), ::getpid());
    ECF_REQUIRE_EQUAL(::fstat(STDIN_FILENO, &input), 0);
    ECF_REQUIREM(S_ISFIFO(input.st_mode), "The standard input is not the pipe of a supervisor");

    // The supervisor writes nothing: a read returns when the pipe is closed
    std::thread([] {
        char byte = 0;
        while (::read(STDIN_FILENO, &byte, 1) == -1 && errno == EINTR) {}
        ::kill(0, SIGKILL);
    }).detach();
    return true;
}

///
/// @brief Reports whether a process exists, running or not yet reaped.
///
/// @param[in] pid The process id
/// @return True when the process id is in use.
///
bool process_exists(int pid) {
    return ::kill(pid, 0) == 0 || errno != ESRCH;
}

///
/// @brief Checks that a launch fails with the given reason.
///
/// @param[in] executable The program to launch
/// @param[in] cwd The working directory of the child
/// @param[in] reason The expected reason
///
void check_launch_fails(const fs::path& executable, const fs::path& cwd, std::errc reason) {
    ECF_CHECK_EXCEPTION(ecf::test::scaffold::Process(executable, {"-c", "exit 0"}, cwd),
                        std::system_error,
                        [reason](const std::system_error& e) { return e.code() == reason; });
    // The test program has no other child at this point: neither a running nor an unreaped one is left
    siginfo_t info{};
    const int found = ::waitid(P_ALL, 0, &info, WEXITED | WNOHANG | WNOWAIT);
    const int cause = errno;
    ECF_REQUIRE_EQUAL(found, -1);
    ECF_CHECK_EQUAL(cause, ECHILD);
}

} // namespace

ECF_TEST_SUITE(S_Foolproof)

ECF_TEST_SUITE(T_Scaffold)

///
/// @brief Verifies that ClearedServerEnvironment empties the password file variables, so that the clients read no
///        password file, clears the other variables, and restores all of them on destruction.
///
ECF_TEST_CASE(test_cleared_server_environment_leaves_clients_without_password_files) {
    using ecf::test::scaffold::WithTestEnvironmentVariable;
    WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/passwd");
    WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom_passwd");
    WithTestEnvironmentVariable port("ECF_PORT", "1234");
    {
        ecf::test::foolproof::ClearedServerEnvironment cleared;
        // An empty value tells a client to read no password file; the server is launched without the variables
        ECF_REQUIRE(std::getenv("ECF_PASSWD") != nullptr);
        ECF_CHECK_EQUAL(std::string(std::getenv("ECF_PASSWD")), "");
        ECF_REQUIRE(std::getenv("ECF_CUSTOM_PASSWD") != nullptr);
        ECF_CHECK_EQUAL(std::string(std::getenv("ECF_CUSTOM_PASSWD")), "");
        ECF_CHECK(std::getenv("ECF_PORT") == nullptr);
    }
    ECF_CHECK_EQUAL(std::string(std::getenv("ECF_PASSWD")), "/path/to/passwd");
    ECF_CHECK_EQUAL(std::string(std::getenv("ECF_CUSTOM_PASSWD")), "/path/to/custom_passwd");
    ECF_CHECK_EQUAL(std::string(std::getenv("ECF_PORT")), "1234");
}

///
/// @brief Verifies repeated waits and termination after natural exit without reaping twice.
///
ECF_TEST_CASE(test_process_wait_caches_exit_status) {
    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exit 23"});
    const auto pid = process.pid();
    ECF_CHECK(process.is_running());
    ECF_CHECK_EQUAL(process.wait(), 23);
    ECF_CHECK(!process.is_running());
    // The child is reaped, so no other child of this test can have reused its id
    int native_status = 0;
    ECF_CHECK_EQUAL(::waitpid(pid, &native_status, WNOHANG), -1);
    ECF_CHECK_EQUAL(errno, ECHILD);
    ECF_CHECK_EQUAL(process.wait(), 23);
    ECF_CHECK_EQUAL(process.terminate(), 0);
    ECF_CHECK_EQUAL(process.wait(), 23);
}

///
/// @brief Verifies that the exit of a child is reported without blocking and without reaping it.
///
ECF_TEST_CASE(test_process_has_exited_without_reaping) {
    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exit 23"});
    ECF_REQUIRE(wait_until_exited(process));
    // Exited, but not yet reaped: the exit status is still available
    ECF_CHECK(process.is_running());
    ECF_CHECK_EQUAL(process.wait(), 23);
    ECF_CHECK(process.has_exited());
    ECF_CHECK(!process.is_running());
}

///
/// @brief Verifies that a running child is not reported as exited until it is terminated.
///
ECF_TEST_CASE(test_process_has_exited_while_running) {
    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    ECF_CHECK(!process.has_exited());
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    ECF_CHECK(!process.has_exited());
    ECF_CHECK_EQUAL(process.terminate(), 0);
    ECF_CHECK(process.has_exited());
}

///
/// @brief Verifies that a child killed by a signal is reported as exited before it is reaped.
///
ECF_TEST_CASE(test_process_has_exited_after_signal) {
    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    ECF_REQUIRE_EQUAL(::kill(process.pid(), SIGKILL), 0);
    ECF_REQUIRE(wait_until_exited(process));
    ECF_CHECK(process.is_running());
    ECF_CHECK_EQUAL(process.wait(), SIGKILL);
}

///
/// @brief Verifies that the query stays consistent while another thread reaps the child.
///
ECF_TEST_CASE(test_process_has_exited_with_concurrent_wait) {
    using namespace ecf::test::scaffold;

    for (int i = 0; i < 20; ++i) {
        Process process("/bin/sh", {"-c", "exit 7"});
        auto waiter = std::async(std::launch::async, [&process] { return process.wait(); });
        ECF_REQUIRE_NO_THROW(ECF_CHECK(wait_until_exited(process)));
        ECF_CHECK_EQUAL(waiter.get(), 7);
        ECF_CHECK(process.has_exited());
    }
}

#if defined(__linux__)

///
/// @brief Returns how many times a thread of this program has given up the processor to wait.
///
/// @param[in] thread_id The id of the thread
/// @return The number of voluntary context switches, or -1 when the thread has ended, or /proc is not available.
///
long times_slept(pid_t thread_id) {
    const std::string field = "voluntary_ctxt_switches:";
    std::ifstream status("/proc/self/task/" + std::to_string(thread_id) + "/status");
    for (std::string line; std::getline(status, line);) {
        if (line.compare(0, field.size(), field) == 0) {
            return std::stol(line.substr(field.size()));
        }
    }
    return -1;
}

///
/// @brief The scenario of test_process_stop_of_traced_child_is_not_an_exit, run by it in a supervised process.
///
ECF_TEST_CASE(scenario_stop_of_traced_child, *ecf::test::disabled()) {
    if (!end_with_supervisor()) {
        return;
    }

    using namespace ecf::test::scaffold;

    if (times_slept(static_cast<pid_t>(::syscall(SYS_gettid))) == -1) {
        std::cout << "Skipped: the state of the threads is not available in /proc" << std::endl;
        return;
    }

    for (const bool terminated : {false, true}) {
        ECF_TEST_CONTEXT((terminated ? "Terminated while stopped" : "Exits after the stop")) {
            auto cwd        = MakeDirectory{}.create();
            const auto gate = cwd.path() / "gate";

            // The child cannot exit before the gate exists, thus it is always traced in time
            Process process("/bin/sh", {"-c", "until [ -e gate ]; do sleep 0.05; done; exit 7"}, cwd.path());
            const pid_t pid = process.pid();

            if (::ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) == -1) {
                ECF_REQUIRE_EQUAL(errno, EPERM);
                std::cout << "Skipped: this system does not allow a process to trace its children" << std::endl;
                return;
            }
            siginfo_t info{};
            int ret = 0;
            do {
                ret = ::waitid(P_PID, static_cast<id_t>(pid), &info, WSTOPPED | WEXITED | WNOWAIT);
            } while (ret == -1 && errno == EINTR);
            ECF_REQUIRE_EQUAL(ret, 0);
            ECF_REQUIREM(info.si_code == CLD_TRAPPED || info.si_code == CLD_STOPPED,
                         {"The child is not stopped: si_code ", info.si_code});

            std::promise<std::pair<pid_t, long>> waiting;
            auto completion = std::async(std::launch::async, [&process, &waiting] {
                const auto thread_id = static_cast<pid_t>(::syscall(SYS_gettid));
                waiting.set_value({thread_id, times_slept(thread_id)});
                return process.wait();
            });

            // The stop is reported at once to the waiting thread, which takes it for the exit, or sleeps before it asks
            // again: a thread that has slept repeatedly has seen the stop, however slowly this system runs
            const auto [thread_id, slept] = waiting.get_future().get();
            while (completion.wait_for(std::chrono::milliseconds(10)) == std::future_status::timeout &&
                   times_slept(thread_id) < slept + 5) {}
            if (completion.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                ECF_FAIL("The stop was taken for an exit, with the status " << completion.get());
            }

            ECF_CHECK(!process.has_exited());
            ECF_CHECK(process.is_running());

            if (terminated) {
                ECF_CHECK_EQUAL(process.terminate(), 0);
            }
            else {
                ECF_REQUIRE_EQUAL(::ptrace(PTRACE_DETACH, pid, nullptr, nullptr), 0);
                // Another signal can have caused the reported stop, with the one of the attachment still to come
                ECF_REQUIRE_EQUAL(::kill(pid, SIGCONT), 0);
                // Last, as the child can end, and be reaped, from here on
                std::ofstream{gate} << "open";
            }
            ECF_CHECK_EQUAL(completion.get(), terminated ? SIGKILL : 7);
            ECF_CHECK(process.has_exited());
        }
    }
}

///
/// @brief Verifies that the stop of a child traced by the test is not taken for its exit, by any of the requests.
///
/// Linux reports the stops of a traced child to every wait of the tracing process, also to those that ask only for an
/// exit.
///
ECF_TEST_CASE(test_process_stop_of_traced_child_is_not_an_exit) {
    check_passes_in_supervised_process("scenario_stop_of_traced_child");
}

#endif

///
/// @brief Verifies that an object without a child can be terminated, but not waited for or asked for its id.
///
ECF_TEST_CASE(test_process_without_child) {
    using namespace ecf::test::scaffold;

    Process empty;
    ECF_CHECK(!empty.is_running());
    ECF_CHECK(empty.has_exited());
    ECF_CHECK_EQUAL(empty.terminate(), 0);
    ECF_CHECK_THROW(empty.wait(), std::logic_error);
    ECF_CHECK_THROW(empty.pid(), std::logic_error);

    Process owner("/bin/sh", {"-c", "exit 0"});
    Process moved(std::move(owner));
    ECF_CHECK(!owner.is_running()); // NOLINT(bugprone-use-after-move): the moved-from state is under test
    ECF_CHECK(owner.has_exited());  // NOLINT(bugprone-use-after-move): the moved-from state is under test
    ECF_CHECK_THROW(owner.wait(), std::logic_error);
    ECF_CHECK_EQUAL(moved.wait(), 0);
}

///
/// @brief Verifies termination followed by repeated waits and cleanup without a second native reap.
///
ECF_TEST_CASE(test_process_terminate_then_wait) {
    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    static_assert(noexcept(process.terminate()));
    ECF_REQUIRE_EQUAL(process.terminate(), 0);
    const int status = process.wait();
    ECF_CHECK_EQUAL(status, SIGKILL);
    ECF_CHECK_EQUAL(process.wait(), status);
    ECF_CHECK_EQUAL(process.terminate(), 0);
    ECF_CHECK_EQUAL(process.wait(), status);
}

///
/// @brief Verifies that termination cooperates with a concurrent waiter instead of racing to reap the child.
///
/// The waiter usually, but not always, blocks before termination starts; the iterations cover both orders. Both
/// requests run on detached threads with bounded waits, so that a deadlock fails the test instead of hanging it.
///
ECF_TEST_CASE(test_process_terminate_with_pending_wait) {
    using namespace ecf::test::scaffold;

    // Runs the request on a detached thread, which shares ownership of the process in case the test gives up
    const auto run_detached = [](const std::shared_ptr<Process>& process, std::function<int(Process&)> request) {
        std::packaged_task<int()> task([process, request = std::move(request)] { return request(*process); });
        auto result = task.get_future();
        std::thread(std::move(task)).detach();
        return result;
    };

    for (int iteration = 0; iteration < 8; ++iteration) {
        ECF_TEST_CONTEXT("Wait/terminate interleaving " << iteration) {
            auto process     = std::make_shared<Process>("/bin/sh", std::vector<std::string>{"-c", "exec sleep 30"});
            auto completion  = run_detached(process, [](Process& p) { return p.wait(); });
            auto termination = run_detached(process, [](Process& p) { return p.terminate(); });

            ECF_REQUIRE(termination.wait_for(server_startup_timeout) == std::future_status::ready);
            ECF_REQUIRE_EQUAL(termination.get(), 0);
            ECF_REQUIRE(completion.wait_for(server_startup_timeout) == std::future_status::ready);
            const int status = completion.get();
            ECF_CHECK_EQUAL(status, SIGKILL);
            ECF_CHECK_EQUAL(process->wait(), status);
        }
    }
}

///
/// @brief Verifies that a scaffold host defaults to the resolved host name, accepts a custom name, and throws when the
///        name is empty.
///
ECF_TEST_CASE(test_creating_host) {
    using namespace ecf::test::scaffold;

    {
        auto host = MakeHost{}.create();
        ECF_CHECK(host.is_valid());
        ECF_CHECK(host.value() == Host::resolve_hostname());
    }

    {
        const std::string custom_name = "custom";
        auto host                     = MakeHost{}.with(custom_name).create();
        ECF_CHECK(host.is_valid());
        ECF_CHECK(host.value() == custom_name);
    }

    {
        ECF_CHECK_EXCEPTION(
            [[maybe_unused]] auto host = MakeHost{}.with(std::string{}).create(),
            std::runtime_error,
            [](const std::runtime_error& e) { return std::string(e.what()) == "host name cannot be empty\n"; });
    }
}

///
/// @brief Verifies that specific TCP ports can be reserved together, each with its own existing lock file.
///
ECF_TEST_CASE(test_locking_known_tcp_ports) {
    using namespace ecf;
    using namespace ecf::test::scaffold;

    // The ports are fixed: their locks are kept apart from those of the other test runs of the host
    const auto directory = MakeDirectory{}.create();
    WithTestEnvironmentVariable locks("ECF_PORT_LOCK_DIR", fs::absolute(directory.path()).string());

    auto port_a = MakePort{}.with(SpecificPortValue{24444}).create();
    auto port_b = MakePort{}.with(SpecificPortValue{24445}).create();
    auto port_c = MakePort{}.with(SpecificPortValue{24446}).create();

    ECF_TEST_MESSAGE("Acquired port: " << port_a.value() << " at " << port_a.lock_location());
    ECF_TEST_MESSAGE("Acquired port: " << port_b.value() << " at " << port_b.lock_location());
    ECF_TEST_MESSAGE("Acquired port: " << port_c.value() << " at " << port_c.lock_location());

    ECF_CHECK(port_a.value() == 24444);
    ECF_CHECK(port_b.value() == 24445);
    ECF_CHECK(port_c.value() == 24446);
    ECF_CHECK(fs::exists(port_a.lock_location()));
    ECF_CHECK(fs::exists(port_b.lock_location()));
    ECF_CHECK(fs::exists(port_c.lock_location()));
}

///
/// @brief Verifies that automatic port reservations return distinct ports with existing lock files, even when they
///        start from the same candidate.
///
ECF_TEST_CASE(test_locking_automatic_ports) {
    using namespace ecf;
    using namespace ecf::test::scaffold;

    auto port_a = MakePort{}.with(AutomaticPortValue{}).create();
    auto port_b = MakePort{}.with(AutomaticPortValue{24444}).create();
    auto port_c = MakePort{}.with(AutomaticPortValue{24444}).create();

    ECF_TEST_MESSAGE("Acquired port: " << port_a.value() << " at " << port_a.lock_location());
    ECF_TEST_MESSAGE("Acquired port: " << port_b.value() << " at " << port_b.lock_location());
    ECF_TEST_MESSAGE("Acquired port: " << port_c.value() << " at " << port_c.lock_location());

    ECF_CHECK(port_a.value() != port_b.value());
    ECF_CHECK(port_a.value() != port_c.value());
    ECF_CHECK(port_b.value() != port_c.value());
    ECF_CHECK(fs::exists(port_a.lock_location()));
    ECF_CHECK(fs::exists(port_b.lock_location()));
    ECF_CHECK(fs::exists(port_c.lock_location()));
}

///
/// @brief Verifies that a port reservation releases its own lock on destruction, and leaves other locks intact.
///
ECF_TEST_CASE(test_locking_releases_only_owned_port) {
    using namespace ecf::test::scaffold;

    auto foreign                = MakePort{}.with(AutomaticPortValue{}).create();
    const auto foreign_contents = ecf::test::foolproof::read_file_bytes(foreign.lock_location());
    fs::path owned_lock;
    std::string owned_contents;
    {
        auto owned     = MakePort{}.with(AutomaticPortValue{}).create();
        owned_lock     = owned.lock_location();
        owned_contents = ecf::test::foolproof::read_file_bytes(owned_lock);
    }

    // Another test may acquire the released port immediately, so only the owned reservation must be gone
    ECF_CHECKM(!fs::exists(owned_lock) || ecf::test::foolproof::read_file_bytes(owned_lock) != owned_contents,
               {"Released port reservation remains: ", owned_lock});
    ECF_CHECK_EQUAL(ecf::test::foolproof::read_file_bytes(foreign.lock_location()), foreign_contents);
}

///
/// @brief Verifies that a UDP reservation skips or refuses a UDP port in use, while the TCP port of the same number can
///        still be reserved.
///
ECF_TEST_CASE(test_locking_known_udp_ports) {
    using namespace ecf;
    using namespace ecf::test::scaffold;

    // The ports are fixed: their locks are kept apart from those of the other test runs of the host
    const auto directory = MakeDirectory{}.create();
    WithTestEnvironmentVariable locks("ECF_PORT_LOCK_DIR", fs::absolute(directory.path()).string());

    // Occupy UDP port 24447, as a running ecflow_udp would
    boost::asio::io_context io;
    boost::asio::ip::udp::socket occupied(io, {boost::asio::ip::udp::v4(), 24447});

    // A UDP reservation skips the occupied port, while a TCP reservation of the same number is unaffected
    auto port_a = MakePort{}.with(AutomaticPortValue{24447, Transport::UDP}).create();
    ECF_CHECK_THROW(static_cast<void>(MakePort{}.with(SpecificPortValue{24447, Transport::UDP}).create()),
                    MakePort::UnableToLockPort);
    auto port_b = MakePort{}.with(SpecificPortValue{24447, Transport::TCP}).create();

    ECF_TEST_MESSAGE("Acquired UDP port: " << port_a.value() << " at " << port_a.lock_location());
    ECF_TEST_MESSAGE("Acquired TCP port: " << port_b.value() << " at " << port_b.lock_location());

    ECF_CHECK(port_a.value() == 24448);
    ECF_CHECK(port_b.value() == 24447);
    ECF_CHECK(fs::exists(port_a.lock_location()));
    ECF_CHECK(fs::exists(port_b.lock_location()));
}

///
/// @brief Verifies that a variable set by a test has its previous value afterwards, whether undefined, empty or not.
///
/// CTest defines ECF_PASSWD and ECF_CUSTOM_PASSWD as empty, so that no client reads the password files of the account
/// running the tests. A test that sets one of them, and leaves it undefined, exposes the clients of the next tests.
///
ECF_TEST_CASE(test_setting_environment_variables_restores_previous_value) {
    using namespace ecf::test::scaffold;

    const std::string name = "FOOLPROOF_VARIABLE";
    auto value_of          = [&name] {
        const char* value = std::getenv(name.c_str());
        return value == nullptr ? std::string{"<undefined>"} : std::string{value};
    };

    WithoutTestEnvironmentVariable undefined(name);
    {
        WithTestEnvironmentVariable variable(name, "value");
        ECF_CHECK_EQUAL(value_of(), "value");
    }
    ECF_CHECK_EQUAL(value_of(), "<undefined>");

    for (const std::string previous : {"", "previous"}) {
        WithTestEnvironmentVariable defined(name, previous);
        {
            WithTestEnvironmentVariable variable(name, "value");
            ECF_CHECK_EQUAL(value_of(), "value");
        }
        ECF_CHECK_EQUAL(value_of(), previous);
    }
}

///
/// @brief Verifies that a child whose output is captured runs to completion, however much it writes.
///
/// The child writes far more than a pipe holds to each output in turn, and the output is read only once the child
/// has exited, as wait_for_exit() does. The wait is bounded, so that a blocked child fails the test.
///
ECF_TEST_CASE(test_process_captures_large_output) {
    using namespace ecf::test::scaffold;

    // 1 MiB on stdout, then 1 MiB on stderr
    const std::string command = "head -c 1048576 /dev/zero | tr '\\0' x; head -c 1048576 /dev/zero | tr '\\0' y >&2";
    Process process("/bin/sh", {"-c", command});
    auto completion = std::async(std::launch::async, [&process] { return process.wait(); });
    if (completion.wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
        process.terminate();
        ECF_FAIL("child writing to captured outputs did not finish");
    }
    ECF_CHECK_EQUAL(completion.get(), 0);
    ECF_CHECK(process.read_stdout() == std::string(1048576, 'x'));
    ECF_CHECK(process.read_stderr() == std::string(1048576, 'y'));
}

///
/// @brief Verifies that a child writing without end can be moved, terminated and destroyed while its output is read.
///
/// The steps run on a detached thread with a bounded wait, so that a hang fails the test instead of blocking it.
///
ECF_TEST_CASE(test_process_terminate_while_capturing_output) {
    using namespace ecf::test::scaffold;

    auto status = std::make_shared<std::promise<int>>();
    auto result = status->get_future();
    std::thread([status] {
        try {
            Process writer("/bin/sh", {"-c", "exec yes"});
            Process owner(std::move(writer));
            owner.terminate();
            owner.read_stdout();
            owner.read_stderr();
            status->set_value(owner.wait());
        }
        catch (...) {
            // An exception escaping the detached thread would terminate the test program
            status->set_exception(std::current_exception());
        }
    }).detach();
    ECF_REQUIREM(result.wait_for(std::chrono::seconds(30)) == std::future_status::ready,
                 "terminating a child while its output is read did not finish");
    ECF_CHECK_EQUAL(result.get(), SIGKILL);
}

///
/// @brief Verifies that a child whose output goes to a file runs to completion, however much it writes.
///
/// The child writes far more than a pipe holds to each output in turn, without anyone reading; the file is truncated
/// at launch, and receives both outputs in full. The wait is bounded, so that a blocked child fails the test.
///
ECF_TEST_CASE(test_process_output_to_file) {
    using namespace ecf::test::scaffold;

    auto cwd    = MakeDirectory{}.create();
    auto output = cwd.path() / "child.out";
    {
        std::ofstream previous(output);
        previous << "previous content, longer than nothing\n";
    }

    // 1 MiB on stdout, then 1 MiB on stderr
    const std::string command = "head -c 1048576 /dev/zero | tr '\\0' x; head -c 1048576 /dev/zero | tr '\\0' y >&2";
    Process process("/bin/sh", {"-c", command}, cwd.path(), output);
    auto completion = std::async(std::launch::async, [&process] { return process.wait(); });
    if (completion.wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
        process.terminate();
        ECF_FAIL("child writing to a file did not finish");
    }
    ECF_CHECK_EQUAL(completion.get(), 0);

    std::ifstream file(output);
    const std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    ECF_CHECK(content == std::string(1048576, 'x') + std::string(1048576, 'y'));
    ECF_CHECK_EQUAL(process.read_stdout(), "");
    ECF_CHECK_EQUAL(process.read_stderr(), "");
}

///
/// @brief Verifies that a launch whose output file cannot be opened fails with an exception.
///
/// The file is opened before the child is started, so the failed launch starts no child.
///
ECF_TEST_CASE(test_process_output_to_unwritable_file) {
    using namespace ecf::test::scaffold;

    auto cwd    = MakeDirectory{}.create();
    auto output = cwd.path() / "missing" / "child.out";
    ECF_CHECK_THROW(Process("/bin/sh", {"-c", "exit 0"}, cwd.path(), output), std::exception);
    ECF_CHECK(!fs::exists(output));
}

///
/// @brief Verifies that a child that cannot be started is reported by an exception with the reason, and is reaped.
///
ECF_TEST_CASE(test_process_launch_failure) {
    using namespace ecf::test::scaffold;

    auto cwd             = MakeDirectory{}.create();
    const auto forbidden = cwd.path() / "not_executable";
    write_report(forbidden, "exit 0\n");

    check_launch_fails(cwd.path() / "missing", cwd.path(), std::errc::no_such_file_or_directory);
    check_launch_fails("/bin/sh", cwd.path() / "missing", std::errc::no_such_file_or_directory);
    check_launch_fails(forbidden, cwd.path(), std::errc::permission_denied);

    // The status by which a shell reports a missing command is an ordinary exit
    Process process("/bin/sh", {"-c", "exit 127"});
    ECF_CHECK_EQUAL(process.wait(), 127);
}

///
/// @brief Verifies that a child inherits neither the standard input nor another open descriptor of the test.
///
ECF_TEST_CASE(test_process_child_inherits_no_descriptor) {
    using namespace ecf::test::scaffold;

    auto cwd         = MakeDirectory{}.create();
    const auto input = cwd.path() / "input";
    write_report(input, "inherited\n");

    // The file becomes the standard input of the test, without close-on-exec
    const PreservedStream preserved{STDIN_FILENO};
    const int file = ::open(input.c_str(), O_RDONLY);
    ECF_REQUIRE_NE(file, -1);
    const auto close_file = ScopeExit([file] { ::close(file); });
    ECF_REQUIRE_EQUAL(::dup2(file, STDIN_FILENO), STDIN_FILENO);

    Process process("/bin/sh", {"-c", "if read -r line; then echo \"input: $line\"; else echo 'no input'; fi"});
    ECF_CHECK_EQUAL(process.wait(), 0);
    ECF_CHECK_EQUAL(process.read_stdout(), "no input\n");
    // A closed standard input, instead of an empty one, makes the shell report an error
    ECF_CHECK_EQUAL(process.read_stderr(), "");

    // The write end of a pipe is open at the launch, without close-on-exec. Once the test has closed it, the pipe ends
    // while the child is running, unless the child has inherited it.
    std::array<int, 2> ends{-1, -1};
    ECF_REQUIRE_EQUAL(::pipe(ends.data()), 0);
    const auto close_read_end = ScopeExit([fd = ends[0]] { ::close(fd); });
    // Above the descriptors that the launcher replaces in the child
    const int write_end = ::fcntl(ends[1], F_DUPFD, 10);
    ::close(ends[1]);
    ECF_REQUIRE_NE(write_end, -1);
    std::optional<Process> running;
    {
        const auto close_write_end = ScopeExit([write_end] { ::close(write_end); });
        running.emplace("/bin/sh", std::vector<std::string>{"-c", "exec sleep 300"});
    }
    pollfd pipe_end{ends[0], POLLIN, 0};
    ECF_CHECKM(::poll(&pipe_end, 1, 5000) == 1, "The child has inherited the write end of the pipe");
    ECF_CHECK(!running->has_exited());
}

///
/// @brief Verifies that a relative path of the program is resolved in the working directory of the child.
///
ECF_TEST_CASE(test_process_relative_executable) {
    using namespace ecf::test::scaffold;

    auto cwd          = MakeDirectory{}.create();
    const auto script = cwd.path() / "relative_script";
    write_report(script, "#!/bin/sh\necho found\n");
    fs::permissions(script, fs::perms::owner_all);
    ECF_REQUIRE(!fs::exists("relative_script"));

    Process process("./relative_script", {}, cwd.path());
    ECF_CHECK_EQUAL(process.wait(), 0);
    ECF_CHECK_EQUAL(process.read_stdout(), "found\n");
}

///
/// @brief Verifies that a child is started correctly when the standard streams of the test program are closed, so that
///        the files opened for the launch would take their numbers.
///
ECF_TEST_CASE(test_process_launch_with_closed_standard_streams) {
    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();
    std::optional<Process> process;
    std::error_code failure;
    std::string unexpected;

    // Nothing is checked, and thus reported, while the streams are closed
    std::cout.flush();
    {
        const PreservedStream input{STDIN_FILENO};
        const PreservedStream output{STDOUT_FILENO};
        const PreservedStream error{STDERR_FILENO};
        for (int fd = 0; fd < 3; ++fd) {
            ::close(fd);
        }
        try {
            process.emplace(
                "/bin/sh", std::vector<std::string>{"-c", "cat; echo output; echo error >&2; exit 4"}, cwd.path());
            Process missing(cwd.path() / "missing", {}, cwd.path());
        }
        catch (const std::system_error& e) {
            failure = e.code();
        }
        catch (const std::exception& e) {
            unexpected = e.what();
        }
    }

    ECF_CHECK_EQUAL(unexpected, "");
    ECF_CHECK(failure == std::errc::no_such_file_or_directory);
    ECF_REQUIRE(process);
    ECF_CHECK_EQUAL(process->wait(), 4);
    ECF_CHECK_EQUAL(process->read_stdout(), "output\n");
    ECF_CHECK_EQUAL(process->read_stderr(), "error\n");
}

///
/// @brief Verifies that a running child does not outlive the object that owns it.
///
ECF_TEST_CASE(test_process_destruction_kills_running_child) {
    using namespace ecf::test::scaffold;

    int pid = 0;
    {
        Process process("/bin/sh", {"-c", "exec sleep 30"});
        pid = process.pid();
        ECF_CHECK(process_exists(pid));
    }
    ECF_CHECK(!process_exists(pid));

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    pid     = process.pid();
    process = Process("/bin/sh", {"-c", "exit 5"});
    ECF_CHECK(!process_exists(pid));
    ECF_CHECK_EQUAL(process.wait(), 5);
}

///
/// @brief The scenario of test_process_concurrent_launches_share_no_output, run by it in a supervised process.
///
ECF_TEST_CASE(scenario_concurrent_launches, *ecf::test::disabled()) {
    if (!end_with_supervisor()) {
        return;
    }

    using namespace ecf::test::scaffold;

    const auto launch = [](int id) {
        for (int i = 0; i < 10; ++i) {
            Process lasting("/bin/sh", {"-c", "exec sleep 300"});
            Process brief("/bin/sh", {"-c", "echo $1", "sh", std::to_string(id)});
            brief.wait();
            if (brief.read_stdout() != std::to_string(id) + "\n" || lasting.has_exited()) {
                return false;
            }
        }
        return true;
    };
    std::vector<std::future<bool>> launches;
    for (int id = 0; id < 8; ++id) {
        launches.push_back(std::async(std::launch::async, launch, id));
    }
    for (auto& result : launches) {
        ECF_CHECK(result.get());
    }
}

///
/// @brief Verifies that the output of a child ends with that child, while children started at the same time by other
///        threads still run.
///
ECF_TEST_CASE(test_process_concurrent_launches_share_no_output) {
    check_passes_in_supervised_process("scenario_concurrent_launches");
}

///
/// @brief Verifies that the scaffold creates a working directory that exists and has an absolute path.
///
ECF_TEST_CASE(test_creating_working_directory) {
    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    ECF_CHECK(!cwd.path().string().empty());
    ECF_CHECK(fs::exists(cwd.path()));
    ECF_CHECK(fs::is_directory(cwd.path()));
    ECF_CHECK(cwd.path().is_absolute());
}

///
/// @brief Verifies that the wait for a listen report ends as soon as the child exits.
///
ECF_TEST_CASE(test_listen_report_wait_ends_when_the_child_exits) {
    using namespace ecf::test::scaffold;
    auto directory = MakeDirectory{}.create();

    Process process("/bin/sh", {"-c", "exit 3"});
    const auto started = std::chrono::steady_clock::now();
    const auto outcome = wait_for_listen_report(process, directory.path() / "listen", 3141, std::chrono::seconds(30));
    ECF_CHECK(outcome == ListenReportOutcome::exited);
    ECF_CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(10));
    // The wait leaves the child to be reaped, with its exit status
    ECF_CHECK_EQUAL(process.wait(), 3);
}

///
/// @brief Verifies that the wait for a listen report accepts a report that names the child and the port.
///
ECF_TEST_CASE(test_listen_report_wait_accepts_the_report_of_the_child) {
    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    write_report(report, std::to_string(process.pid()) + " 3141\n");
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::seconds(30));
    ECF_CHECK(outcome == ListenReportOutcome::listening);
    ECF_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report accepts a report that the child writes while the wait polls.
///
ECF_TEST_CASE(test_listen_report_wait_accepts_a_report_written_during_the_wait) {
    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    const auto go = directory.path() / "go";

    // The shell writes its own process id, kept by the exec that follows, only once the file go exists
    Process process("/bin/sh",
                    {"-c",
                     "while [ ! -e \"$2\" ]; do sleep 0.05; done; printf '%s 3141\\n' \"$$\" > \"$1\"; exec sleep 30",
                     "sh",
                     report.string(),
                     go.string()});
    const ScopeExit process_guard([&] { process.terminate(); });
    ECF_REQUIRE(!fs::exists(report));

    // Created after the wait has started, unless the test is held up for longer than the pause
    auto releaser      = std::async(std::launch::async, [&go] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        std::ofstream{go};
    });
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::seconds(30));
    releaser.get();
    ECF_CHECK(outcome == ListenReportOutcome::listening);
    ECF_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report ignores a report that names another process.
///
ECF_TEST_CASE(test_listen_report_wait_ignores_another_process) {
    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    write_report(report, std::to_string(process.pid() + 1) + " 3141\n");
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::milliseconds(500));
    ECF_CHECK(outcome == ListenReportOutcome::timed_out);
    ECF_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report ignores a report that names another port.
///
ECF_TEST_CASE(test_listen_report_wait_ignores_another_port) {
    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    write_report(report, std::to_string(process.pid()) + " 3142\n");
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::milliseconds(500));
    ECF_CHECK(outcome == ListenReportOutcome::timed_out);
    ECF_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report ends at the deadline when no report appears.
///
ECF_TEST_CASE(test_listen_report_wait_ends_at_the_deadline) {
    using namespace ecf::test::scaffold;
    auto directory = MakeDirectory{}.create();

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    const auto started = std::chrono::steady_clock::now();
    const auto outcome =
        wait_for_listen_report(process, directory.path() / "listen", 3141, std::chrono::milliseconds(500));
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_CHECK(outcome == ListenReportOutcome::timed_out);
    ECF_CHECK(elapsed >= std::chrono::milliseconds(500));
    ECF_CHECK(elapsed < std::chrono::seconds(10));
    ECF_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that a server that cannot bind its port, held by a foreign listener, is reported as failed, with
///        its output, as soon as it exits, not at the deadline of the launch.
///
ECF_TEST_CASE(test_make_server_reports_a_server_that_exits_at_start) {
    using namespace ecf::test::scaffold;
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{3141}).create();
    auto cwd  = MakeDirectory{}.create();

    // A listener that is not an ecFlow server: the server cannot bind the port, and pings to the port fail. The
    // listener binds with SO_REUSEADDR, so that connections of earlier tests still in TIME_WAIT on the port do not
    // prevent it
    boost::asio::io_context io;
    boost::asio::ip::tcp::acceptor foreign(
        io, {boost::asio::ip::tcp::v4(), static_cast<unsigned short>(port.value())}, /*reuse_addr=*/true);

    const auto started  = std::chrono::steady_clock::now();
    const auto launched = MakeServer{}.with(host).with(port).with(cwd).launch();
    const auto elapsed  = std::chrono::steady_clock::now() - started;
    ECF_REQUIRE(!launched.ok());
    ECF_CHECKM(launched.reason().find("exited") != std::string::npos, launched.reason());
    // The output of the server tells why it exited
    ECF_CHECKM(launched.reason().find("Could not bind port " + std::to_string(port.value())) != std::string::npos,
               launched.reason());
    ECF_CHECKM(elapsed < std::chrono::seconds(10),
               {"reported after ", std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), " s"});
}

///
/// @brief Verifies that a server whose port is held by another ecFlow server, which answers on the port, is reported as
///        failed, and that the other server is left running.
///
ECF_TEST_CASE(test_make_server_rejects_a_port_served_by_another_server) {
    using namespace ecf::test::scaffold;
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{3141}).create();

    auto first_cwd   = MakeDirectory{}.create();
    const auto first = MakeServer{}.with(host).with(port).with(first_cwd).launch();
    ECF_REQUIREM(first.ok(), (first.ok() ? std::string{} : first.reason()));

    auto second_cwd    = MakeDirectory{}.create();
    const auto started = std::chrono::steady_clock::now();
    const auto second  = MakeServer{}.with(host).with(port).with(second_cwd).launch();
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ECF_REQUIREM(!second.ok(), "a second server started on the port of the first");
    ECF_CHECKM(second.reason().find("exited") != std::string::npos, second.reason());
    ECF_CHECKM(elapsed < std::chrono::seconds(10),
               {"reported after ", std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), " s"});

    // The first server still answers
    ClientInvoker client;
    ecf::test::foolproof::configure_client(client, host.value(), port.value());
    ECF_CHECKM(client.pingServer() == 0, client.errorMsg());
}

///
/// @brief Verifies that the HOME of a server, as inherited by its jobs, is the directory of the server.
///
ECF_TEST_CASE(test_make_server_uses_its_directory_as_home) {
    using namespace ecf::test::scaffold;
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    WithoutTestEnvironmentVariable no_ecf("NO_ECF");                   // would make every request a no-op
    WithoutTestEnvironmentVariable host_protocol("ECF_HOST_PROTOCOL"); // would select another transport
    WithoutTestEnvironmentVariable policy("ECF_HOSTFILE_POLICY");      // would retry a request on other hosts
    WithoutTestEnvironmentVariable debug_level("ECF_DEBUG_LEVEL");     // would stop a client when invalid

    auto host         = MakeHost{}.create();
    auto port         = MakePort{}.with(AutomaticPortValue{}).create();
    auto cwd          = MakeDirectory{}.create();
    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIREM(server.ok(), (server.ok() ? std::string{} : server.reason()));

    ClientInvoker client;
    ecf::test::foolproof::configure_client(client, host.value(), port.value());

    // The command of the job runs in the directory of the server; it writes HOME, and then renames the file, so that
    // the test never reads a partial value
    const auto directory = fs::absolute(cwd.path());
    const auto report    = directory / "home.txt";
    fs::remove(report); // left by an interrupted run whose process id is used again
    fs::create_directories(directory / "s");
    auto script = MakeTestFile{}.with(SpecificFileLocation{"t.ecf", directory / "s"}).with("exit 0\n").create();
    auto defs   = MakeTestFile{}
                    .with(SpecificFileLocation{"home.def", cwd})
                    .with("suite s\n"
                          "  edit ECF_JOB_CMD 'printenv HOME > home.txt.part && mv home.txt.part home.txt'\n"
                          "  task t\n"
                          "endsuite\n")
                    .create();
    ECF_REQUIREM(client.loadDefs(defs.path().string()) == 0, client.errorMsg());
    ECF_REQUIREM(client.restartServer() == 0, client.errorMsg());
    ECF_REQUIREM(client.begin("s") == 0, client.errorMsg());

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!fs::exists(report) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    ECF_REQUIREM(fs::exists(report), "The job did not report its HOME");
    ECF_CHECK_EQUAL(ecf::test::foolproof::read_file_bytes(report), directory.string() + "\n");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
