// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio.hpp>
#include <boost/test/unit_test.hpp>
#include <sys/wait.h>

#include "ServerStartup.hpp"
#include "ecflow/test/scaffold/ListenReportWait.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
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
    BOOST_REQUIRE_MESSAGE(output.good(), "Unable to write the report " << file);
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Foolproof)

BOOST_AUTO_TEST_SUITE(T_Scaffold)

///
/// @brief Verifies that ClearedServerEnvironment empties the password file variables, so that the clients read no
///        password file, clears the other variables, and restores all of them on destruction.
///
BOOST_AUTO_TEST_CASE(test_cleared_server_environment_leaves_clients_without_password_files) {
    ECF_NAME_THIS_TEST();

    using ecf::test::scaffold::WithTestEnvironmentVariable;
    WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/passwd");
    WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom_passwd");
    WithTestEnvironmentVariable port("ECF_PORT", "1234");
    {
        ecf::test::foolproof::ClearedServerEnvironment cleared;
        // An empty value tells a client to read no password file; the server is launched without the variables
        BOOST_REQUIRE(std::getenv("ECF_PASSWD") != nullptr);
        BOOST_CHECK_EQUAL(std::string(std::getenv("ECF_PASSWD")), "");
        BOOST_REQUIRE(std::getenv("ECF_CUSTOM_PASSWD") != nullptr);
        BOOST_CHECK_EQUAL(std::string(std::getenv("ECF_CUSTOM_PASSWD")), "");
        BOOST_CHECK(std::getenv("ECF_PORT") == nullptr);
    }
    BOOST_CHECK_EQUAL(std::string(std::getenv("ECF_PASSWD")), "/path/to/passwd");
    BOOST_CHECK_EQUAL(std::string(std::getenv("ECF_CUSTOM_PASSWD")), "/path/to/custom_passwd");
    BOOST_CHECK_EQUAL(std::string(std::getenv("ECF_PORT")), "1234");
}

///
/// @brief Verifies repeated waits and termination after natural exit without reaping twice.
///
BOOST_AUTO_TEST_CASE(test_process_wait_caches_exit_status) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exit 23"});
    const auto pid = process.pid();
    BOOST_CHECK(process.is_running());
    BOOST_CHECK_EQUAL(process.wait(), 23);
    BOOST_CHECK(!process.is_running());
    // The child is reaped, so no other child of this test can have reused its id
    int native_status = 0;
    BOOST_CHECK_EQUAL(::waitpid(pid, &native_status, WNOHANG), -1);
    BOOST_CHECK_EQUAL(errno, ECHILD);
    BOOST_CHECK_EQUAL(process.wait(), 23);
    BOOST_CHECK_EQUAL(process.terminate(), 0);
    BOOST_CHECK_EQUAL(process.wait(), 23);
}

///
/// @brief Verifies that the exit of a child is reported without blocking and without reaping it.
///
BOOST_AUTO_TEST_CASE(test_process_has_exited_without_reaping) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exit 23"});
    BOOST_REQUIRE(wait_until_exited(process));
    // Exited, but not yet reaped: the exit status is still available
    BOOST_CHECK(process.is_running());
    BOOST_CHECK_EQUAL(process.wait(), 23);
    BOOST_CHECK(process.has_exited());
    BOOST_CHECK(!process.is_running());
}

///
/// @brief Verifies that a running child is not reported as exited until it is terminated.
///
BOOST_AUTO_TEST_CASE(test_process_has_exited_while_running) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    BOOST_CHECK(!process.has_exited());
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    BOOST_CHECK(!process.has_exited());
    BOOST_CHECK_EQUAL(process.terminate(), 0);
    BOOST_CHECK(process.has_exited());
}

///
/// @brief Verifies that a child killed by a signal is reported as exited before it is reaped.
///
BOOST_AUTO_TEST_CASE(test_process_has_exited_after_signal) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    BOOST_REQUIRE_EQUAL(::kill(process.pid(), SIGKILL), 0);
    BOOST_REQUIRE(wait_until_exited(process));
    BOOST_CHECK(process.is_running());
    BOOST_CHECK_EQUAL(process.wait(), SIGKILL);
}

///
/// @brief Verifies that the query stays consistent while another thread reaps the child.
///
BOOST_AUTO_TEST_CASE(test_process_has_exited_with_concurrent_wait) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    for (int i = 0; i < 20; ++i) {
        Process process("/bin/sh", {"-c", "exit 7"});
        auto waiter = std::async(std::launch::async, [&process] { return process.wait(); });
        BOOST_REQUIRE_NO_THROW(BOOST_CHECK(wait_until_exited(process)));
        BOOST_CHECK_EQUAL(waiter.get(), 7);
        BOOST_CHECK(process.has_exited());
    }
}

///
/// @brief Verifies that an object without a child can be terminated, but not waited for or asked for its id.
///
BOOST_AUTO_TEST_CASE(test_process_without_child) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    Process empty;
    BOOST_CHECK(!empty.is_running());
    BOOST_CHECK(empty.has_exited());
    BOOST_CHECK_EQUAL(empty.terminate(), 0);
    BOOST_CHECK_THROW(empty.wait(), std::logic_error);
    BOOST_CHECK_THROW(empty.pid(), std::logic_error);

    Process owner("/bin/sh", {"-c", "exit 0"});
    Process moved(std::move(owner));
    BOOST_CHECK(!owner.is_running()); // NOLINT(bugprone-use-after-move): the moved-from state is under test
    BOOST_CHECK(owner.has_exited());  // NOLINT(bugprone-use-after-move): the moved-from state is under test
    BOOST_CHECK_THROW(owner.wait(), std::logic_error);
    BOOST_CHECK_EQUAL(moved.wait(), 0);
}

///
/// @brief Verifies termination followed by repeated waits and cleanup without a second native reap.
///
BOOST_AUTO_TEST_CASE(test_process_terminate_then_wait) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    static_assert(noexcept(process.terminate()));
    BOOST_REQUIRE_EQUAL(process.terminate(), 0);
    const int status = process.wait();
    BOOST_CHECK_EQUAL(status, SIGKILL);
    BOOST_CHECK_EQUAL(process.wait(), status);
    BOOST_CHECK_EQUAL(process.terminate(), 0);
    BOOST_CHECK_EQUAL(process.wait(), status);
}

///
/// @brief Verifies that termination cooperates with a concurrent waiter instead of racing to reap the child.
///
/// The waiter usually, but not always, blocks before termination starts; the iterations cover both orders. Both
/// requests run on detached threads with bounded waits, so that a deadlock fails the test instead of hanging it.
///
BOOST_AUTO_TEST_CASE(test_process_terminate_with_pending_wait) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    // Runs the request on a detached thread, which shares ownership of the process in case the test gives up
    const auto run_detached = [](const std::shared_ptr<Process>& process, std::function<int(Process&)> request) {
        std::packaged_task<int()> task([process, request = std::move(request)] { return request(*process); });
        auto result = task.get_future();
        std::thread(std::move(task)).detach();
        return result;
    };

    for (int iteration = 0; iteration < 8; ++iteration) {
        BOOST_TEST_CONTEXT("Wait/terminate interleaving " << iteration) {
            auto process     = std::make_shared<Process>("/bin/sh", std::vector<std::string>{"-c", "exec sleep 30"});
            auto completion  = run_detached(process, [](Process& p) { return p.wait(); });
            auto termination = run_detached(process, [](Process& p) { return p.terminate(); });

            BOOST_REQUIRE(termination.wait_for(server_startup_timeout) == std::future_status::ready);
            BOOST_REQUIRE_EQUAL(termination.get(), 0);
            BOOST_REQUIRE(completion.wait_for(server_startup_timeout) == std::future_status::ready);
            const int status = completion.get();
            BOOST_CHECK_EQUAL(status, SIGKILL);
            BOOST_CHECK_EQUAL(process->wait(), status);
        }
    }
}

BOOST_AUTO_TEST_CASE(test_creating_host) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    {
        auto host = MakeHost{}.create();
        BOOST_CHECK(host.is_valid());
        BOOST_CHECK(host.value() == Host::resolve_hostname());
    }

    {
        const std::string custom_name = "custom";
        auto host                     = MakeHost{}.with(custom_name).create();
        BOOST_CHECK(host.is_valid());
        BOOST_CHECK(host.value() == custom_name);
    }

    {
        BOOST_CHECK_EXCEPTION(
            [[maybe_unused]] auto host = MakeHost{}.with(std::string{}).create(),
            std::runtime_error,
            [](const std::runtime_error& e) { return std::string(e.what()) == "host name cannot be empty\n"; });
    }
}

BOOST_AUTO_TEST_CASE(test_locking_known_tcp_ports) {
    ECF_NAME_THIS_TEST();

    using namespace ecf;
    using namespace ecf::test::scaffold;

    auto port_a = MakePort{}.with(SpecificPortValue{24444}).create();
    auto port_b = MakePort{}.with(SpecificPortValue{24445}).create();
    auto port_c = MakePort{}.with(SpecificPortValue{24446}).create();

    BOOST_TEST_MESSAGE("Acquired port: " << port_a.value() << " at " << port_a.lock_location());
    BOOST_TEST_MESSAGE("Acquired port: " << port_b.value() << " at " << port_b.lock_location());
    BOOST_TEST_MESSAGE("Acquired port: " << port_c.value() << " at " << port_c.lock_location());

    BOOST_CHECK(port_a.value() == 24444);
    BOOST_CHECK(port_b.value() == 24445);
    BOOST_CHECK(port_c.value() == 24446);
    BOOST_CHECK(fs::exists(port_a.lock_location()));
    BOOST_CHECK(fs::exists(port_b.lock_location()));
    BOOST_CHECK(fs::exists(port_c.lock_location()));
}

BOOST_AUTO_TEST_CASE(test_locking_automatic_ports) {
    ECF_NAME_THIS_TEST();

    using namespace ecf;
    using namespace ecf::test::scaffold;

    auto port_a = MakePort{}.with(AutomaticPortValue{}).create();
    auto port_b = MakePort{}.with(AutomaticPortValue{24444}).create();
    auto port_c = MakePort{}.with(AutomaticPortValue{24444}).create();

    BOOST_TEST_MESSAGE("Acquired port: " << port_a.value() << " at " << port_a.lock_location());
    BOOST_TEST_MESSAGE("Acquired port: " << port_b.value() << " at " << port_b.lock_location());
    BOOST_TEST_MESSAGE("Acquired port: " << port_c.value() << " at " << port_c.lock_location());

    BOOST_CHECK(port_a.value() != port_b.value());
    BOOST_CHECK(port_a.value() != port_c.value());
    BOOST_CHECK(port_b.value() != port_c.value());
    BOOST_CHECK(fs::exists(port_a.lock_location()));
    BOOST_CHECK(fs::exists(port_b.lock_location()));
    BOOST_CHECK(fs::exists(port_c.lock_location()));
}

///
/// @brief Verifies that a port reservation releases its own lock on destruction, and leaves other locks intact.
///
BOOST_AUTO_TEST_CASE(test_locking_releases_only_owned_port) {
    ECF_NAME_THIS_TEST();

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
    BOOST_CHECK_MESSAGE(!fs::exists(owned_lock) || ecf::test::foolproof::read_file_bytes(owned_lock) != owned_contents,
                        "Released port reservation remains: " << owned_lock);
    BOOST_CHECK_EQUAL(ecf::test::foolproof::read_file_bytes(foreign.lock_location()), foreign_contents);
}

BOOST_AUTO_TEST_CASE(test_locking_known_udp_ports) {
    ECF_NAME_THIS_TEST();

    using namespace ecf;
    using namespace ecf::test::scaffold;

    // Occupy UDP port 24447, as a running ecflow_udp would
    boost::asio::io_context io;
    boost::asio::ip::udp::socket occupied(io, {boost::asio::ip::udp::v4(), 24447});

    // A UDP reservation skips the occupied port, while a TCP reservation of the same number is unaffected
    auto port_a = MakePort{}.with(AutomaticPortValue{24447, Transport::UDP}).create();
    BOOST_CHECK_THROW(static_cast<void>(MakePort{}.with(SpecificPortValue{24447, Transport::UDP}).create()),
                      MakePort::UnableToLockPort);
    auto port_b = MakePort{}.with(SpecificPortValue{24447, Transport::TCP}).create();

    BOOST_TEST_MESSAGE("Acquired UDP port: " << port_a.value() << " at " << port_a.lock_location());
    BOOST_TEST_MESSAGE("Acquired TCP port: " << port_b.value() << " at " << port_b.lock_location());

    BOOST_CHECK(port_a.value() == 24448);
    BOOST_CHECK(port_b.value() == 24447);
    BOOST_CHECK(fs::exists(port_a.lock_location()));
    BOOST_CHECK(fs::exists(port_b.lock_location()));
}

BOOST_AUTO_TEST_CASE(test_setting_environment_variables) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    {
        std::string name     = "";
        std::string expected = "value";
        BOOST_CHECK_EXCEPTION([[maybe_unused]] auto variable = MakeEnvironmentVariable{}.with(name, expected).create(),
                              MakeEnvironmentVariable::InvalidVariableName,
                              [](const MakeEnvironmentVariable::InvalidVariableName& e) {
                                  return std::string(e.what()) == "Environment variable name cannot be empty";
                              });
    }

    std::string name = "FOOLPROOF_VARIABLE";
    {
        std::string expected = "";
        auto variable        = MakeEnvironmentVariable{}.with(name, expected).create();
        auto actual          = EnvironmentVariable::get_environment_variable(name);

        BOOST_CHECK(variable.value() == expected);
        BOOST_CHECK(actual.has_value() && (actual.value() == expected));
    }
    auto retrieved = EnvironmentVariable::get_environment_variable(name);
    BOOST_CHECK(!retrieved.has_value());

    {
        std::string expected = "value";
        auto variable        = MakeEnvironmentVariable{}.with(name, expected).create();
        auto actual          = EnvironmentVariable::get_environment_variable(name);

        BOOST_CHECK(variable.value() == expected);
        BOOST_CHECK(actual.has_value() && (actual.value() == expected));
    }
    retrieved = EnvironmentVariable::get_environment_variable(name);
    BOOST_CHECK(!retrieved.has_value());
}

///
/// @brief Verifies that a child whose output is captured runs to completion, however much it writes.
///
/// The child writes far more than a pipe holds to each output in turn, and the output is read only once the child
/// has exited, as wait_for_exit() does. The wait is bounded, so that a blocked child fails the test.
///
BOOST_AUTO_TEST_CASE(test_process_captures_large_output) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    // 1 MiB on stdout, then 1 MiB on stderr
    const std::string command = "head -c 1048576 /dev/zero | tr '\\0' x; head -c 1048576 /dev/zero | tr '\\0' y >&2";
    Process process("/bin/sh", {"-c", command});
    auto completion = std::async(std::launch::async, [&process] { return process.wait(); });
    if (completion.wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
        process.terminate();
        BOOST_FAIL("child writing to captured outputs did not finish");
    }
    BOOST_CHECK_EQUAL(completion.get(), 0);
    BOOST_CHECK(process.read_stdout() == std::string(1048576, 'x'));
    BOOST_CHECK(process.read_stderr() == std::string(1048576, 'y'));
}

///
/// @brief Verifies that a child writing without end can be moved, terminated and destroyed while its output is read.
///
/// The steps run on a detached thread with a bounded wait, so that a hang fails the test instead of blocking it.
///
BOOST_AUTO_TEST_CASE(test_process_terminate_while_capturing_output) {
    ECF_NAME_THIS_TEST();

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
    BOOST_REQUIRE_MESSAGE(result.wait_for(std::chrono::seconds(30)) == std::future_status::ready,
                          "terminating a child while its output is read did not finish");
    BOOST_CHECK_EQUAL(result.get(), SIGKILL);
}

///
/// @brief Verifies that a child whose output goes to a file runs to completion, however much it writes.
///
/// The child writes far more than a pipe holds to each output in turn, without anyone reading; the file is truncated
/// at launch, and receives both outputs in full. The wait is bounded, so that a blocked child fails the test.
///
BOOST_AUTO_TEST_CASE(test_process_output_to_file) {
    ECF_NAME_THIS_TEST();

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
        BOOST_FAIL("child writing to a file did not finish");
    }
    BOOST_CHECK_EQUAL(completion.get(), 0);

    std::ifstream file(output);
    const std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    BOOST_CHECK(content == std::string(1048576, 'x') + std::string(1048576, 'y'));
    BOOST_CHECK_EQUAL(process.read_stdout(), "");
    BOOST_CHECK_EQUAL(process.read_stderr(), "");
}

///
/// @brief Verifies that a launch whose output file cannot be opened fails with an exception.
///
/// Both backends open the file before starting the child, so the failed launch starts no child.
///
BOOST_AUTO_TEST_CASE(test_process_output_to_unwritable_file) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    auto cwd    = MakeDirectory{}.create();
    auto output = cwd.path() / "missing" / "child.out";
    BOOST_CHECK_THROW(Process("/bin/sh", {"-c", "exit 0"}, cwd.path(), output), std::exception);
    BOOST_CHECK(!fs::exists(output));
}

BOOST_AUTO_TEST_CASE(test_creating_working_directory) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    BOOST_CHECK(!cwd.path().string().empty());
    BOOST_CHECK(fs::exists(cwd.path()));
    BOOST_CHECK(fs::is_directory(cwd.path()));
    BOOST_CHECK(cwd.path().is_absolute());
}

///
/// @brief Verifies that the wait for a listen report ends as soon as the child exits.
///
BOOST_AUTO_TEST_CASE(test_listen_report_wait_ends_when_the_child_exits) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto directory = MakeDirectory{}.create();

    Process process("/bin/sh", {"-c", "exit 3"});
    const auto started = std::chrono::steady_clock::now();
    const auto outcome = wait_for_listen_report(process, directory.path() / "listen", 3141, std::chrono::seconds(30));
    BOOST_CHECK(outcome == ListenReportOutcome::exited);
    BOOST_CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(10));
    // The wait leaves the child to be reaped, with its exit status
    BOOST_CHECK_EQUAL(process.wait(), 3);
}

///
/// @brief Verifies that the wait for a listen report accepts a report that names the child and the port.
///
BOOST_AUTO_TEST_CASE(test_listen_report_wait_accepts_the_report_of_the_child) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    write_report(report, std::to_string(process.pid()) + " 3141\n");
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::seconds(30));
    BOOST_CHECK(outcome == ListenReportOutcome::listening);
    BOOST_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report accepts a report that the child writes while the wait polls.
///
BOOST_AUTO_TEST_CASE(test_listen_report_wait_accepts_a_report_written_during_the_wait) {
    ECF_NAME_THIS_TEST();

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
    BOOST_REQUIRE(!fs::exists(report));

    // Created after the wait has started, unless the test is held up for longer than the pause
    auto releaser      = std::async(std::launch::async, [&go] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        std::ofstream{go};
    });
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::seconds(30));
    releaser.get();
    BOOST_CHECK(outcome == ListenReportOutcome::listening);
    BOOST_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report ignores a report that names another process.
///
BOOST_AUTO_TEST_CASE(test_listen_report_wait_ignores_another_process) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    write_report(report, std::to_string(process.pid() + 1) + " 3141\n");
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::milliseconds(500));
    BOOST_CHECK(outcome == ListenReportOutcome::timed_out);
    BOOST_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report ignores a report that names another port.
///
BOOST_AUTO_TEST_CASE(test_listen_report_wait_ignores_another_port) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto directory    = MakeDirectory{}.create();
    const auto report = directory.path() / "listen";

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    write_report(report, std::to_string(process.pid()) + " 3142\n");
    const auto outcome = wait_for_listen_report(process, report, 3141, std::chrono::milliseconds(500));
    BOOST_CHECK(outcome == ListenReportOutcome::timed_out);
    BOOST_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that the wait for a listen report ends at the deadline when no report appears.
///
BOOST_AUTO_TEST_CASE(test_listen_report_wait_ends_at_the_deadline) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    auto directory = MakeDirectory{}.create();

    Process process("/bin/sh", {"-c", "exec sleep 30"});
    const ScopeExit process_guard([&] { process.terminate(); });
    const auto started = std::chrono::steady_clock::now();
    const auto outcome =
        wait_for_listen_report(process, directory.path() / "listen", 3141, std::chrono::milliseconds(500));
    const auto elapsed = std::chrono::steady_clock::now() - started;
    BOOST_CHECK(outcome == ListenReportOutcome::timed_out);
    BOOST_CHECK(elapsed >= std::chrono::milliseconds(500));
    BOOST_CHECK(elapsed < std::chrono::seconds(10));
    BOOST_CHECK_EQUAL(process.terminate(), 0);
}

///
/// @brief Verifies that a server that cannot bind its port, held by a foreign listener, is reported as failed, with
///        its output, as soon as it exits, not at the deadline of the launch.
///
BOOST_AUTO_TEST_CASE(test_make_server_reports_a_server_that_exits_at_start) {
    ECF_NAME_THIS_TEST();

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
    BOOST_REQUIRE(!launched.ok());
    BOOST_CHECK_MESSAGE(launched.reason().find("exited") != std::string::npos, launched.reason());
    // The output of the server tells why it exited
    BOOST_CHECK_MESSAGE(launched.reason().find("Could not bind port " + std::to_string(port.value())) !=
                            std::string::npos,
                        launched.reason());
    BOOST_CHECK_MESSAGE(elapsed < std::chrono::seconds(10),
                        "reported after " << std::chrono::duration_cast<std::chrono::seconds>(elapsed).count() << " s");
}

///
/// @brief Verifies that a server whose port is held by another ecFlow server, which answers on the port, is reported as
///        failed, and that the other server is left running.
///
BOOST_AUTO_TEST_CASE(test_make_server_rejects_a_port_served_by_another_server) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    ecf::test::foolproof::ClearedServerEnvironment cleared;
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{3141}).create();

    auto first_cwd   = MakeDirectory{}.create();
    const auto first = MakeServer{}.with(host).with(port).with(first_cwd).launch();
    BOOST_REQUIRE_MESSAGE(first.ok(), (first.ok() ? std::string{} : first.reason()));

    auto second_cwd    = MakeDirectory{}.create();
    const auto started = std::chrono::steady_clock::now();
    const auto second  = MakeServer{}.with(host).with(port).with(second_cwd).launch();
    const auto elapsed = std::chrono::steady_clock::now() - started;
    BOOST_REQUIRE_MESSAGE(!second.ok(), "a second server started on the port of the first");
    BOOST_CHECK_MESSAGE(second.reason().find("exited") != std::string::npos, second.reason());
    BOOST_CHECK_MESSAGE(elapsed < std::chrono::seconds(10),
                        "reported after " << std::chrono::duration_cast<std::chrono::seconds>(elapsed).count() << " s");

    // The first server still answers
    ClientInvoker client;
    ecf::test::foolproof::configure_client(client, host.value(), port.value());
    BOOST_CHECK_MESSAGE(client.pingServer() == 0, client.errorMsg());
}

///
/// @brief Verifies that the HOME of a server, as inherited by its jobs, is the directory of the server.
///
BOOST_AUTO_TEST_CASE(test_make_server_uses_its_directory_as_home) {
    ECF_NAME_THIS_TEST();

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
    BOOST_REQUIRE_MESSAGE(server.ok(), (server.ok() ? std::string{} : server.reason()));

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
    BOOST_REQUIRE_MESSAGE(client.loadDefs(defs.path().string()) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("s") == 0, client.errorMsg());

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!fs::exists(report) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    BOOST_REQUIRE_MESSAGE(fs::exists(report), "The job did not report its HOME");
    BOOST_CHECK_EQUAL(ecf::test::foolproof::read_file_bytes(report), directory.string() + "\n");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
