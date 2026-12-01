// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <sys/wait.h>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/Spawn.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf::os;
namespace scaffold = ecf::test::scaffold;

namespace {

std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

/// Waits for a child, and returns its wait status; -1 when it cannot be collected (e.g. already collected)
int collect(pid_t pid) {
    int status = 0;
    pid_t result;
    while ((result = ::waitpid(pid, &status, 0)) < 0 && errno == EINTR) {}
    return result == pid ? status : -1;
}

/// Returns the failure of the set-up reported by spawn(), or an empty string
std::string describe(const Spawned& spawned) {
    return spawned.error ? spawned.error->message() : std::string();
}

/// Returns the step and the error of a failure of the set-up, or (0, 0) when none is reported
std::pair<int, int> step_and_error(const std::optional<SetupError>& error) {
    return error ? std::pair{static_cast<int>(error->step), error->error} : std::pair{0, 0};
}

/// The step and the error of a failure of the set-up
std::pair<int, int> failure(SetupStep step, int error) {
    return {static_cast<int>(step), error};
}

/// Returns the exit status of a wait status, or -1 when the child did not exit
int exit_status(int status) {
    return status >= 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/// A plan running a command as the server account, with an environment holding a single variable
ChildPlan plan_for(const std::string& command) {
    ChildPlan plan;
    plan.command     = command;
    plan.environment = {"ECF_TEST_SPAWN=spawned"};
    return plan;
}

/// An identity of another account than that of the test, which it cannot take without privileges
OsIdentity another_account() {
    OsIdentity identity;
    identity.user   = "another";
    identity.uid    = ::getuid() + 1;
    identity.gid    = ::getgid() + 1;
    identity.groups = {identity.gid};
    identity.home   = "/";
    identity.shell  = "/bin/sh";
    return identity;
}

/// Closes a descriptor of the test process for the lifetime of the object, and restores it, even when a check fails
struct Closed
{
    explicit Closed(int descriptor)
        : fd(descriptor),
          saved(::fcntl(descriptor, F_DUPFD_CLOEXEC, 10)) {
        if (saved >= 0) {
            ::close(fd);
        }
    }
    Closed(const Closed&)            = delete;
    Closed& operator=(const Closed&) = delete;
    ~Closed() {
        if (saved >= 0) {
            ::dup2(saved, fd);
            ::close(saved);
        }
    }
    int fd;
    int saved; ///< A copy of the descriptor; -1 when the process lacked it already
};

/// The lines of an output read through popen() and fgets(), as the server reads ECF_FETCH without Personas
std::vector<std::string> read_by_popen(const std::string& command) {
    std::vector<std::string> lines;
    // The reader of the server while Personas are disabled, which the lines are compared with
    FILE* fp = ::popen(command.c_str(), "r"); // NOLINT(bugprone-command-processor)
    BOOST_REQUIRE(fp != nullptr);
    std::array<char, LINE_MAX> line{};
    while (::fgets(line.data(), static_cast<int>(line.size()), fp)) {
        std::string text(line.data());
        if (!text.empty() && text.back() == '\n') {
            text.pop_back();
        }
        lines.push_back(text);
    }
    ::pclose(fp);
    return lines;
}

/// The steps taken without a Persona, in order
const std::vector<SetupStep> steps_without_persona{SetupStep::Descriptors,
                                                   SetupStep::GroupId,
                                                   SetupStep::UserId,
                                                   SetupStep::Capabilities,
                                                   SetupStep::NoNewPrivileges,
                                                   SetupStep::Verification,
                                                   SetupStep::Execution};

} // namespace

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_Spawn)

///
/// @brief The environment of a Persona is that of the server, with HOME, USER, LOGNAME and SHELL of the account
///        replaced in place, every other variable unchanged and in its order (R-EXE-0650, R-EXE-0660).
///
BOOST_AUTO_TEST_CASE(test_persona_environment_replaces_the_account_variables) {
    ECF_NAME_THIS_TEST();

    OsIdentity persona;
    persona.user  = "alice";
    persona.home  = "/home/alice";
    persona.shell = "/bin/bash";

    const std::array<const char*, 10> server{"PATH=/opt/ecflow/bin:/usr/bin",
                                             "HOME=/home/ecflow",
                                             "LANG=en_GB.UTF-8",
                                             "USER=ecflow",
                                             "ECF_PASSWD=/srv/ecflow/ecf.passwd",
                                             "LOGNAME=ecflow",
                                             "SHELL=/bin/zsh",
                                             "EMPTY=",
                                             "TZ=UTC",
                                             nullptr};

    const std::vector<std::string> expected{"PATH=/opt/ecflow/bin:/usr/bin",
                                            "HOME=/home/alice",
                                            "LANG=en_GB.UTF-8",
                                            "USER=alice",
                                            "ECF_PASSWD=/srv/ecflow/ecf.passwd",
                                            "LOGNAME=alice",
                                            "SHELL=/bin/bash",
                                            "EMPTY=",
                                            "TZ=UTC"};
    BOOST_CHECK(persona_environment(persona, server.data()) == expected);
}

///
/// @brief The variables of the account missing from the environment of the server are added at its end, SHELL being
///        /bin/sh for an account without a shell; a repeated name is kept as it is, each entry of a variable of the
///        account replaced (R-EXE-0660).
///
BOOST_AUTO_TEST_CASE(test_persona_environment_adds_missing_variables) {
    ECF_NAME_THIS_TEST();

    OsIdentity persona;
    persona.user = "bob";
    persona.home = "/home/bob";

    const std::array<const char*, 5> server{"TZ=UTC", "USER=ecflow", "TZ=CET", "USER=again", nullptr};
    const std::vector<std::string> expected{
        "TZ=UTC", "USER=bob", "TZ=CET", "USER=bob", "HOME=/home/bob", "LOGNAME=bob", "SHELL=/bin/sh"};
    BOOST_CHECK(persona_environment(persona, server.data()) == expected);

    const std::array<const char*, 1> none{nullptr};
    const std::vector<std::string> only{"HOME=/home/bob", "USER=bob", "LOGNAME=bob", "SHELL=/bin/sh"};
    BOOST_CHECK(persona_environment(persona, none.data()) == only);
}

///
/// @brief A failure of the set-up is described with its step and its system error.
///
BOOST_AUTO_TEST_CASE(test_setup_error_messages) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK_EQUAL((SetupError{SetupStep::UserId, EPERM}.message()),
                      std::string("could not set the user id: ") + std::strerror(EPERM));
    BOOST_CHECK_EQUAL((SetupError{SetupStep::Verification, 0}.message()), "could not verify the change of identity");
    for (int step = 1; step <= 8; ++step) {
        BOOST_CHECK_MESSAGE(to_string(static_cast<SetupStep>(step)) != "set up the process", "step " << step);
    }
}

///
/// @brief A command spawned without a Persona runs with the environment of the plan, as the account of the test, and
///        spawn() returns its process id without collecting it.
///
BOOST_AUTO_TEST_CASE(test_command_runs_with_the_environment_of_the_plan) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto output    = directory.path() / "output";
    const auto plan =
        plan_for("printf '%s %s %s' \"$ECF_TEST_SPAWN\" \"${HOME-unset}\" \"$(id -u)\" > '" + output.string() + "'");
    const auto spawned = spawn(plan);
    BOOST_REQUIRE_MESSAGE(!spawned.error, describe(spawned));
    BOOST_REQUIRE_GT(spawned.pid, 0);
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 0);
    BOOST_CHECK_EQUAL(read_file(output), "spawned unset " + std::to_string(::getuid()));
}

///
/// @brief A command that exits with an error is not a failure of the set-up: its outcome is its exit status.
///
BOOST_AUTO_TEST_CASE(test_failing_command_is_not_a_setup_failure) {
    ECF_NAME_THIS_TEST();

    const auto spawned = spawn(plan_for("exit 3"));
    BOOST_REQUIRE_MESSAGE(!spawned.error, describe(spawned));
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 3);
}

///
/// @brief The command receives the standard streams on /dev/null, and no other descriptor of the caller, even one
///        without close-on-exec (R-EXE-0670).
///
BOOST_AUTO_TEST_CASE(test_descriptors_of_the_caller_are_closed) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto output    = directory.path() / "output";

    // A descriptor of the caller without close-on-exec, at a free number chosen at run time, closed at the end
    struct Inherited
    {
        explicit Inherited(const fs::path& path) {
            const int opened = ::open(path.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
            fd               = opened < 0 ? -1 : ::fcntl(opened, F_DUPFD, 10); // F_DUPFD clears close-on-exec
            if (opened >= 0) {
                ::close(opened);
            }
        }
        Inherited(const Inherited&)            = delete;
        Inherited& operator=(const Inherited&) = delete;
        ~Inherited() {
            if (fd >= 0) {
                ::close(fd);
            }
        }
        int fd = -1;
    } inherited(output);
    BOOST_REQUIRE_GE(inherited.fd, 10);
    BOOST_REQUIRE_EQUAL(static_cast<unsigned>(::fcntl(inherited.fd, F_GETFD)) & static_cast<unsigned>(FD_CLOEXEC), 0U);

    const auto result  = directory.path() / "result";
    const auto fd      = std::to_string(inherited.fd);
    const auto spawned = spawn(plan_for("if [ -e /dev/fd/" + fd +
                                        " ]; then r=open; else r=closed; fi; "
                                        "read line; printf '%s %s' \"$r\" \"$?\" > '" +
                                        result.string() + "'; echo out; echo err >&2"));
    BOOST_REQUIRE_MESSAGE(!spawned.error, describe(spawned));
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 0);
    // The descriptor was closed, stdin is at its end (read fails), and nothing reaches the output of the test
    BOOST_CHECK_EQUAL(read_file(result), "closed 1");

    // The control: the same check, in a command given the descriptor, finds it open
    const auto control = directory.path() / "control";
    const pid_t child  = ::fork();
    BOOST_REQUIRE_GE(child, 0);
    if (child == 0) {
        ::execl(
            "/bin/sh",
            "sh",
            "-c",
            ("if [ -e /dev/fd/" + fd + " ]; then echo open; else echo closed; fi > '" + control.string() + "'").c_str(),
            static_cast<char*>(nullptr));
        ::_exit(127);
    }
    BOOST_CHECK_EQUAL(exit_status(collect(child)), 0);
    BOOST_CHECK_EQUAL(read_file(control), "open\n");
}

///
/// @brief The standard streams of a caller lacking one of them are arranged as for the commands of today (pinned by
///        TestSystemDescriptors): lacking 0, the command holds 0 on /dev/null and 1 and 2 closed; lacking 1, 0 and 1 on
///        /dev/null and 2 closed; lacking 2, all three on /dev/null (R-EXE-0670).
///
BOOST_AUTO_TEST_CASE(test_standard_streams_when_the_caller_lacks_one) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto report    = directory.path() / "report";
    // Each echo redirected on its own, so that the redirections do not affect the descriptors being checked
    const std::string to      = " >> '" + report.string() + "'; ";
    const std::string command = ": > '" + report.string() + "'; for fd in 0 1 2; do if [ -e /dev/fd/$fd ]; then " +
                                "if [ /dev/fd/$fd -ef /dev/null ]; then echo \"$fd null\"" + to +
                                "else echo \"$fd other\"" + to + "fi; else echo \"$fd closed\"" + to + "fi; done";

    // The probe is given HOME and SHELL: a bash run as /bin/sh looks up the account when either is unset, and with SSSD
    // the lookup opens a cache file on the lowest free descriptor, which would then appear open to the probe
    auto plan = plan_for(command);
    plan.environment.emplace_back("HOME=" + directory.path().string());
    plan.environment.emplace_back("SHELL=/bin/sh");

    const std::vector<std::pair<int, std::string>> cases{
        {-1, "0 null\n1 null\n2 null\n"},
        {0, "0 null\n1 closed\n2 closed\n"},
        {1, "0 null\n1 null\n2 closed\n"},
        {2, "0 null\n1 null\n2 null\n"},
    };
    for (const auto& [lacking, expected] : cases) {
        Spawned spawned;
        {
            std::optional<Closed> closed;
            if (lacking >= 0) {
                closed.emplace(lacking);
                if (closed->saved < 0) {
                    BOOST_TEST_MESSAGE("Skipped: the test process lacks descriptor " << lacking << " already");
                    continue;
                }
            }
            spawned = spawn(plan);
        }
        BOOST_TEST_CONTEXT("The caller lacks descriptor " << lacking) {
            BOOST_REQUIRE_MESSAGE(!spawned.error, describe(spawned));
            BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 0);
            BOOST_CHECK_EQUAL(read_file(report), expected);
        }
    }
}

///
/// @brief A failure to open /dev/null for the standard streams fails the set-up at its step, with its errno, the
///        command not run, the child left uncollected; an errno injected at another step is reported by the failure
///        before that step (R-EXE-0680, D31).
///
BOOST_AUTO_TEST_CASE(test_failed_opening_of_the_streams_is_reported) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto sentinel  = directory.path() / "sentinel";
    auto plan            = plan_for("echo ran > '" + sentinel.string() + "'");
    plan.fault           = InjectedFault{SetupStep::Descriptors, false, ENFILE};
    const auto spawned   = spawn(plan);
    BOOST_CHECK_MESSAGE(step_and_error(spawned.error) == failure(SetupStep::Descriptors, ENFILE), describe(spawned));
    BOOST_REQUIRE_GT(spawned.pid, 0);
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 127);
    BOOST_CHECK(!fs::exists(sentinel));

    // At any other step, the errno is reported by a failure before the step
    for (auto step : {SetupStep::GroupId, SetupStep::UserId, SetupStep::Execution}) {
        plan.fault             = InjectedFault{step, false, EPERM};
        const auto at_the_step = spawn(plan);
        BOOST_CHECK_MESSAGE(step_and_error(at_the_step.error) == failure(step, EPERM),
                            to_string(step) << ": " << (at_the_step.error ? describe(at_the_step) : "no failure"));
        BOOST_REQUIRE_GT(at_the_step.pid, 0);
        BOOST_CHECK_EQUAL(exit_status(collect(at_the_step.pid)), 127);
        BOOST_CHECK(!fs::exists(sentinel));
    }
}

///
/// @brief A genuine failure of the execution (an environment too large for execve: E2BIG) is reported with its step
///        and errno, the command not run, the child left uncollected (R-EXE-0680).
///
BOOST_AUTO_TEST_CASE(test_failed_execution_is_reported) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto sentinel  = directory.path() / "sentinel";
    auto plan            = plan_for("echo ran > '" + sentinel.string() + "'");
    // Beyond the limit of a single string on Linux (128 KiB), and of the whole arguments and environment on macOS
    plan.environment.push_back("ECF_TEST_HUGE=" + std::string(std::size_t{16} * 1024 * 1024, 'x'));
    const auto spawned = spawn(plan);
    BOOST_CHECK_MESSAGE(step_and_error(spawned.error) == failure(SetupStep::Execution, E2BIG), describe(spawned));
    BOOST_REQUIRE_GT(spawned.pid, 0);
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 127);
    BOOST_CHECK(!fs::exists(sentinel));
}

///
/// @brief A fault injected at each step of the set-up is reported with that step, before the command could run: the
///        command writes nothing, and the process id of the failed child is returned, the child left uncollected
///        (R-EXE-0680, D26, D31).
///
BOOST_AUTO_TEST_CASE(test_fault_at_each_step_is_reported) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto sentinel  = directory.path() / "sentinel";
    auto check           = [&](ChildPlan plan, SetupStep step) {
        plan.fault         = InjectedFault{step};
        const auto spawned = spawn(plan);
        BOOST_REQUIRE_MESSAGE(spawned.error.has_value(), "step " << to_string(step) << ": no failure reported");
        BOOST_CHECK_MESSAGE(spawned.error->step == step,
                            "step " << to_string(step) << ": " << spawned.error->message());
        BOOST_CHECK_EQUAL(spawned.error->error, 0);
        BOOST_REQUIRE_GT(spawned.pid, 0);
        // Not collected by spawn(): the caller collects it
        BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 127);
        BOOST_CHECK_MESSAGE(!fs::exists(sentinel), "step " << to_string(step) << ": the command ran");
    };

    const std::string command = "echo ran > '" + sentinel.string() + "'";
    for (auto step : steps_without_persona) {
        check(plan_for(command), step);
    }
    // The supplementary groups are only set with a Persona; the fault comes before the call, which needs privileges
    auto plan     = plan_for(command);
    plan.identity = another_account();
    check(plan, SetupStep::Groups);
}

///
/// @brief run_capture() returns the standard output of the command, as written, and its wait status; its standard
///        input and standard error are /dev/null (R-EXE-1210).
///
BOOST_AUTO_TEST_CASE(test_run_capture_returns_the_output_and_the_status) {
    ECF_NAME_THIS_TEST();

    auto captured = run_capture(plan_for("printf 'first\\n\\nthird\\nlast'; echo hidden >&2; exit 3"));
    BOOST_REQUIRE_MESSAGE(!captured.error, (captured.error ? captured.error->message() : std::string()));
    // What the command writes to its standard error is not part of its output
    BOOST_CHECK_EQUAL(captured.output, "first\n\nthird\nlast");
    BOOST_CHECK_EQUAL(exit_status(captured.status), 3);

    captured = run_capture(plan_for("echo \"$ECF_TEST_SPAWN\"; read line && echo \"read $line\""));
    BOOST_REQUIRE_MESSAGE(!captured.error, (captured.error ? captured.error->message() : std::string()));
    BOOST_CHECK_EQUAL(captured.output, "spawned\n"); // nothing read from /dev/null
    BOOST_CHECK_EQUAL(exit_status(captured.status), 1);

    // A large output does not block the command
    captured         = run_capture(plan_for("i=0; while [ $i -lt 20000 ]; do echo line$i; i=$((i+1)); done"));
    const auto lines = lines_as_read_by_fgets(captured.output, LINE_MAX);
    BOOST_CHECK_EQUAL(lines.size(), 20000U);
    BOOST_CHECK_EQUAL(lines.back(), "line19999");
    BOOST_CHECK_EQUAL(exit_status(captured.status), 0);
}

///
/// @brief The lines of an output are those that popen() and fgets() give, a line longer than LINE_MAX - 1 split, at and
///        around the limit, with and without a final line break (R-EXE-1210).
///
BOOST_AUTO_TEST_CASE(test_lines_are_split_as_by_fgets) {
    ECF_NAME_THIS_TEST();

    const auto most = static_cast<int>(LINE_MAX) - 1;
    for (const int length : {0, 1, most - 1, most, most + 1, 3000, 3 * most + 7, 70000}) {
        for (const char* end : {"", "\\n", "\\n\\n", "\\nlast"}) {
            BOOST_TEST_CONTEXT("length " << length << ", end '" << end << "'") {
                // A line of the length, then the end, written by a command
                const std::string command = "awk 'BEGIN { for (i = 0; i < " + std::to_string(length) +
                                            "; i++) printf \"x\" }'; printf '" + end + "'";
                const auto captured = run_capture(plan_for(command));
                BOOST_REQUIRE(!captured.error);
                BOOST_CHECK(lines_as_read_by_fgets(captured.output, LINE_MAX) == read_by_popen(command));
            }
        }
    }
    // NUL characters: a line ends at the first one, as the reader makes a string of each buffer of fgets()
    for (const char* output : {"a\\0b\\nnext\\n", "\\0\\n\\0", "x\\0\\0y", "a\\nb\\0c"}) {
        BOOST_TEST_CONTEXT("output '" << output << "'") {
            const std::string command = std::string("printf '") + output + "'";
            const auto captured       = run_capture(plan_for(command));
            BOOST_REQUIRE(!captured.error);
            BOOST_CHECK(lines_as_read_by_fgets(captured.output, LINE_MAX) == read_by_popen(command));
        }
    }
    {
        // A NUL beyond the limit of one call of fgets(): the next chunk starts after the limit, not after the NUL
        const std::string command = "awk 'BEGIN { for (i = 0; i < " + std::to_string(LINE_MAX + 10) +
                                    "; i++) printf \"x\" }'; printf '\\0tail\\n'";
        const auto captured = run_capture(plan_for(command));
        BOOST_CHECK(lines_as_read_by_fgets(captured.output, LINE_MAX) == read_by_popen(command));
    }
    {
        // A long line without a line break is scanned once: splitting it takes about as long as splitting an output of
        // the same size made of lines of one chunk each, which any splitter scans once (a search over the whole
        // remaining output for each chunk takes several hundred times longer for 16 MiB)
        const std::size_t size = std::size_t{16} << 20U;
        const std::string line(size, 'x');
        std::string chunked;
        chunked.reserve(size);
        while (chunked.size() + LINE_MAX - 1 <= size) {
            chunked.append(LINE_MAX - 2, 'x');
            chunked.push_back('\n');
        }
        chunked.append(size - chunked.size(), 'x');
        auto time = [](const std::string& output) {
            const auto start = std::chrono::steady_clock::now();
            const auto lines = lines_as_read_by_fgets(output, LINE_MAX);
            BOOST_CHECK(!lines.empty());
            return std::chrono::steady_clock::now() - start;
        };
        const auto baseline = time(chunked);
        const auto spent    = time(line);
        BOOST_CHECK_EQUAL(lines_as_read_by_fgets(line, LINE_MAX).size(), (size + LINE_MAX - 2) / (LINE_MAX - 1));
        BOOST_CHECK_MESSAGE(
            spent < 20 * baseline + std::chrono::milliseconds(50),
            "long line: " << std::chrono::duration_cast<std::chrono::microseconds>(spent).count() << " us, baseline: "
                          << std::chrono::duration_cast<std::chrono::microseconds>(baseline).count() << " us");
    }
    BOOST_CHECK(lines_as_read_by_fgets("", LINE_MAX).empty());
    BOOST_CHECK(lines_as_read_by_fgets("a\nbc", 3) == (std::vector<std::string>{"a", "bc"}));
    BOOST_CHECK(lines_as_read_by_fgets("abc\n", 3) == (std::vector<std::string>{"ab", "c"}));
    BOOST_CHECK(lines_as_read_by_fgets("ab\n", 3) == (std::vector<std::string>{"ab", ""}));
}

///
/// @brief run_capture() gives the command /dev/null as its standard input and standard error, and its pipe as its
///        standard output, also when the caller lacks one of its standard descriptors (R-EXE-1210).
///
BOOST_AUTO_TEST_CASE(test_run_capture_streams_when_the_caller_lacks_one) {
    ECF_NAME_THIS_TEST();

    const std::string command = "for fd in 0 2; do if [ -e /dev/fd/$fd ]; then if [ /dev/fd/$fd -ef /dev/null ]; then "
                                "echo \"$fd null\"; else echo \"$fd other\"; fi; else echo \"$fd closed\"; fi; done";
    for (const int lacking : {-1, 0, 1, 2}) {
        Captured captured;
        {
            std::optional<Closed> closed;
            if (lacking >= 0) {
                closed.emplace(lacking);
                if (closed->saved < 0) {
                    BOOST_TEST_MESSAGE("Skipped: the test process lacks descriptor " << lacking << " already");
                    continue;
                }
            }
            captured = run_capture(plan_for(command));
        }
        BOOST_TEST_CONTEXT("The caller lacks descriptor " << lacking) {
            BOOST_REQUIRE_MESSAGE(!captured.error, (captured.error ? captured.error->message() : std::string()));
            BOOST_CHECK_EQUAL(captured.output, "0 null\n2 null\n");
            BOOST_CHECK_EQUAL(exit_status(captured.status), 0);
        }
    }
}

///
/// @brief A failure to read the output, after some of it was read and while the command still writes, is reported with
///        its errno; the output is discarded, the pipe closed, and the child, ending on it, collected (R-EXE-1220).
///
BOOST_AUTO_TEST_CASE(test_run_capture_reports_a_failed_read) {
    ECF_NAME_THIS_TEST();

    // The read fails once some output was kept, which is then discarded
    auto plan           = plan_for("echo partial; while :; do echo more; done");
    plan.read_fault     = ChildPlan::ReadFault{4, EIO};
    const auto captured = run_capture(plan);
    BOOST_CHECK(!captured.error);
    BOOST_CHECK_EQUAL(captured.read_error, EIO); // the errno of the failed read
    BOOST_CHECK_MESSAGE(captured.output.empty(), captured.output);
    // Collected: ended by the closed pipe (SIGPIPE, or an exit on EPIPE)
    BOOST_CHECK(WIFSIGNALED(captured.status) || WIFEXITED(captured.status));
}

///
/// @brief An exception once the child of run_capture() exists leaves it collected: no child of the test process
/// remains.
///
BOOST_AUTO_TEST_CASE(test_run_capture_collects_its_child_on_an_exception) {
    ECF_NAME_THIS_TEST();

    auto plan       = plan_for("echo partial; while :; do echo more; done");
    plan.read_fault = ChildPlan::ReadFault{4, 0, true};
    BOOST_CHECK_THROW((void)run_capture(plan), std::runtime_error);
    int status = 0;
    errno      = 0;
    BOOST_CHECK_EQUAL(::waitpid(-1, &status, WNOHANG), -1);
    BOOST_CHECK_EQUAL(errno, ECHILD);
}

///
/// @brief After a failed set-up, run_capture() reports it, returns no output, and has collected the child.
///
BOOST_AUTO_TEST_CASE(test_run_capture_reports_a_failed_setup) {
    ECF_NAME_THIS_TEST();

    auto plan           = plan_for("echo ran");
    plan.fault          = InjectedFault{SetupStep::Capabilities};
    const auto captured = run_capture(plan);
    BOOST_REQUIRE(captured.error.has_value());
    BOOST_CHECK(step_and_error(captured.error) == failure(SetupStep::Capabilities, 0));
    BOOST_CHECK(captured.output.empty());
    BOOST_CHECK_EQUAL(exit_status(captured.status), 127);
}

///
/// @brief The output descriptor of a plan becomes the standard output of the command given to spawn().
///
BOOST_AUTO_TEST_CASE(test_output_descriptor_of_the_plan) {
    ECF_NAME_THIS_TEST();

    std::array<int, 2> ends{};
    BOOST_REQUIRE_EQUAL(::pipe(ends.data()), 0);
    const int read_end  = ::fcntl(ends.at(0), F_DUPFD_CLOEXEC, 3);
    const int write_end = ::fcntl(ends.at(1), F_DUPFD_CLOEXEC, 3);
    ::close(ends.at(0));
    ::close(ends.at(1));
    auto plan          = plan_for("echo through");
    plan.output        = write_end;
    const auto spawned = spawn(plan);
    ::close(write_end);
    BOOST_REQUIRE_MESSAGE(!spawned.error, describe(spawned));
    std::array<char, 64> buffer{};
    const ssize_t n = ::read(read_end, buffer.data(), buffer.size());
    ::close(read_end);
    BOOST_CHECK_EQUAL(std::string(buffer.data(), n > 0 ? static_cast<std::size_t>(n) : 0), "through\n");
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 0);
}

///
/// @brief A child dying before exec without writing a record is not reported as a failure of the set-up: its outcome
///        follows from its wait status, and its process id is returned (D26).
///
BOOST_AUTO_TEST_CASE(test_silent_death_is_left_to_the_wait_status) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto sentinel  = directory.path() / "sentinel";
    auto plan            = plan_for("echo ran > '" + sentinel.string() + "'");
    plan.fault           = InjectedFault{SetupStep::UserId, true};
    const auto spawned   = spawn(plan);
    BOOST_CHECK(!spawned.error);
    BOOST_REQUIRE_GT(spawned.pid, 0);
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 127);
    BOOST_CHECK(!fs::exists(sentinel));
}

///
/// @brief Without privileges, taking the identity of another account fails at the supplementary groups, with the
///        system error, and the command does not run.
///
BOOST_AUTO_TEST_CASE(test_unprivileged_persona_fails_at_the_groups) {
    ECF_NAME_THIS_TEST();

    if (::geteuid() == 0) {
        BOOST_TEST_MESSAGE("Skipped: the test runs as the superuser");
        return;
    }
    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto sentinel  = directory.path() / "sentinel";
    auto plan            = plan_for("echo ran > '" + sentinel.string() + "'");
    plan.identity        = another_account();
    const auto spawned   = spawn(plan);
    BOOST_CHECK_MESSAGE(step_and_error(spawned.error) == failure(SetupStep::Groups, EPERM), describe(spawned));
    BOOST_CHECK_EQUAL(exit_status(collect(spawned.pid)), 127);
    BOOST_CHECK(!fs::exists(sentinel));
}

///
/// @brief The error pipe: an end of file without a record reports no failure, a record reports its step and error, a
///        partial record reports a failure of the execution, and an unreadable pipe reports no failure but its errno.
///
BOOST_AUTO_TEST_CASE(test_error_pipe_records) {
    ECF_NAME_THIS_TEST();

    auto pipe_with = [](const void* data, std::size_t size) {
        std::array<int, 2> ends{};
        BOOST_REQUIRE_EQUAL(::pipe(ends.data()), 0);
        if (size > 0) {
            BOOST_REQUIRE_EQUAL(::write(ends.at(1), data, size), static_cast<ssize_t>(size));
        }
        ::close(ends.at(1));
        return ends.at(0);
    };

    int unreadable_error = -1;
    int fd               = pipe_with(nullptr, 0);
    BOOST_CHECK(!detail::await_exec(fd, unreadable_error, std::chrono::seconds(5)));
    BOOST_CHECK_EQUAL(unreadable_error, 0);
    ::close(fd);

    const std::array<int, 2> record{static_cast<int>(SetupStep::NoNewPrivileges), EINVAL};
    fd               = pipe_with(record.data(), sizeof(record));
    const auto whole = detail::await_exec(fd, unreadable_error, std::chrono::seconds(5));
    ::close(fd);
    BOOST_CHECK(step_and_error(whole) == failure(SetupStep::NoNewPrivileges, EINVAL));

    fd                 = pipe_with(record.data(), sizeof(int));
    const auto partial = detail::await_exec(fd, unreadable_error, std::chrono::seconds(5));
    ::close(fd);
    BOOST_CHECK(step_and_error(partial) == failure(SetupStep::Execution, EIO));

    // An unreadable pipe (a descriptor number that is closed): no failure of the set-up, the errno, the outcome unknown
    const int closed = ::open("/dev/null", O_RDONLY);
    BOOST_REQUIRE_GE(closed, 0);
    ::close(closed);
    const auto unreadable = detail::await_exec(closed, unreadable_error, std::chrono::seconds(5));
    BOOST_CHECK(!unreadable);
    BOOST_CHECK_EQUAL(unreadable_error, EBADF);

    // A pipe without record nor end of file within the bound: the outcome is unknown, ETIMEDOUT
    std::array<int, 2> open_ends{};
    BOOST_REQUIRE_EQUAL(::pipe(open_ends.data()), 0);
    const auto start   = std::chrono::steady_clock::now();
    const auto waiting = detail::await_exec(open_ends.at(0), unreadable_error, std::chrono::milliseconds(100));
    ::close(open_ends.at(0));
    ::close(open_ends.at(1));
    BOOST_CHECK(!waiting);
    BOOST_CHECK_EQUAL(unreadable_error, ETIMEDOUT);
    BOOST_CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
}

///
/// @brief A child stopped before exec never holds the caller beyond the bound: spawn() returns with the outcome
///        unknown (ETIMEDOUT), no failure reported, the child never signalled; continued, it runs the command, its
///        outcome its wait status (D26, CP2 review).
///
BOOST_AUTO_TEST_CASE(test_stalled_child_does_not_hold_the_caller) {
    ECF_NAME_THIS_TEST();

    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    const auto sentinel  = directory.path() / "sentinel";
    auto plan            = plan_for("echo ran > '" + sentinel.string() + "'");
    plan.fault           = InjectedFault{SetupStep::UserId, false, 0, true};
    plan.setup_timeout   = std::chrono::milliseconds(200);
    const auto start     = std::chrono::steady_clock::now();
    const auto spawned   = spawn(plan);
    BOOST_CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
    BOOST_CHECK_MESSAGE(!spawned.error, describe(spawned));
    BOOST_CHECK_EQUAL(spawned.unreadable, ETIMEDOUT);
    BOOST_REQUIRE_GT(spawned.pid, 0);
    BOOST_CHECK(!fs::exists(sentinel));

    // Waits, within a bound, for the child to stop or to terminate; never signals a child already collected
    enum class Seen { stopped, terminated, lost, nothing };
    auto wait_until = [pid = spawned.pid](int options, int& status) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (std::chrono::steady_clock::now() < deadline) {
            const pid_t result = ::waitpid(pid, &status, static_cast<int>(static_cast<unsigned>(options) | WNOHANG));
            if (result == pid) {
                return WIFSTOPPED(status) ? Seen::stopped : Seen::terminated;
            }
            if (result < 0 && errno != EINTR) {
                return Seen::lost; // nothing left to collect: never signalled again
            }
            ::usleep(10000);
        }
        return Seen::nothing;
    };
    auto give_up = [pid = spawned.pid](const char* why) {
        if (::kill(pid, SIGKILL) == 0) { // still ours: not collected
            int status = 0;
            while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        }
        BOOST_FAIL(why);
    };

    // Continued once seen stopped, and not before, else it would stop for good
    int status       = 0;
    const auto first = wait_until(WUNTRACED, status);
    BOOST_REQUIRE_MESSAGE(first != Seen::terminated, "the child terminated instead of stopping");
    BOOST_REQUIRE_MESSAGE(first != Seen::lost, "the child could not be waited for");
    if (first == Seen::nothing) {
        give_up("the child was not seen stopped");
    }
    BOOST_REQUIRE_EQUAL(::kill(spawned.pid, SIGCONT), 0);
    const auto last = wait_until(0, status);
    if (last == Seen::nothing) {
        give_up("the child did not terminate once continued");
    }
    BOOST_REQUIRE_MESSAGE(last == Seen::terminated, "the child could not be waited for once continued");
    BOOST_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    BOOST_CHECK(fs::exists(sentinel));
}

///
/// @brief The sort of the groups used by the child: any order, duplicates, none and one, and a large array of two
///        interleaved descending ranges, as a user namespace mapping its ids out of order may give; and the comparison
///        made by the child, as sets, of the groups read in any order with those planned (CP2 review).
///
BOOST_AUTO_TEST_CASE(test_sort_of_groups) {
    ECF_NAME_THIS_TEST();

    auto sorted = [](std::vector<gid_t> groups) {
        detail::sort_groups(groups.data(), groups.size());
        return groups;
    };
    BOOST_CHECK(sorted({}).empty());
    BOOST_CHECK(sorted({7}) == std::vector<gid_t>{7});
    BOOST_CHECK(sorted({1005, 100, 1003}) == (std::vector<gid_t>{100, 1003, 1005}));
    BOOST_CHECK(sorted({3, 1, 3, 2, 1}) == (std::vector<gid_t>{1, 1, 2, 3, 3}));

    std::vector<gid_t> large;
    for (gid_t id = 65536; id > 0; --id) {
        large.push_back(id % 2 == 0 ? id + 100000 : id); // two ranges, out of order
    }
    auto expected = large;
    std::sort(expected.begin(), expected.end());
    BOOST_CHECK(sorted(large) == expected);

    // The comparison of the child: equal as sets, whatever the order read; any difference refused
    auto match = [](std::vector<gid_t> observed, const std::vector<gid_t>& planned) {
        return detail::groups_match(observed.data(), observed.size(), planned.data(), planned.size());
    };
    BOOST_CHECK(match({1005, 100, 1003}, {100, 1003, 1005}));
    BOOST_CHECK(match(large, expected));
    BOOST_CHECK(match({}, {}));
    BOOST_CHECK(!match({1005, 100}, {100, 1003, 1005}));
    BOOST_CHECK(!match({100, 1003}, {100, 1003, 1005})); // a prefix of the planned groups, sorted
    BOOST_CHECK(!match({1005, 100, 1004}, {100, 1003, 1005}));
    BOOST_CHECK(!match({1005, 100, 1003, 7}, {100, 1003, 1005}));
}

///
/// @brief The bound of the descriptors is above every open descriptor, and unknown (-1) when the listing cannot be
///        read.
///
BOOST_AUTO_TEST_CASE(test_descriptor_bound) {
    ECF_NAME_THIS_TEST();

#if defined(__linux__)
    const char* listing = "/proc/self/fd";
#else
    const char* listing = "/dev/fd";
#endif
    const int high = ::fcntl(0, F_DUPFD_CLOEXEC, 200);
    BOOST_REQUIRE_GE(high, 200);
    const int bound = detail::descriptor_bound(listing);
    ::close(high);
    BOOST_CHECK_GT(bound, high);
    BOOST_CHECK_GE(static_cast<long>(bound), ::sysconf(_SC_OPEN_MAX) > 0 ? ::sysconf(_SC_OPEN_MAX) : 1024L);
    BOOST_CHECK_EQUAL(detail::descriptor_bound("/nonexistent/ecflow/fd"), -1);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
