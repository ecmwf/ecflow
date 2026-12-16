// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unistd.h>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <sys/wait.h>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/Spawn.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/DefsDelta.hpp"
#include "ecflow/node/EcfFile.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Flag.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Signal.hpp"
#include "ecflow/node/Submittable.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/SuiteChanged.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/FakeAccountDatabase.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"

using namespace ecf;
using ecf::test::scaffold::FakeAccountDatabase;
namespace scaffold = ecf::test::scaffold;

namespace {

/// A process id that no process can have: commands registered under it through the spawner seam never terminate
constexpr pid_t fake_pid = 2147483000;

/// The wait status of a process that exited with the given status
int exited_with(int status) {
    return static_cast<int>((static_cast<unsigned>(status) & 0xffU) << 8U);
}

///
/// @brief An account database recording every lookup in a shared journal, delegating to a fake database.
///
class RecordingDatabase : public ecf::os::AccountDatabase {
public:
    RecordingDatabase(std::shared_ptr<FakeAccountDatabase> db, std::shared_ptr<std::vector<std::string>> journal)
        : db_(std::move(db)),
          journal_(std::move(journal)) {}

    std::optional<ecf::os::Account> find_user(const std::string& name) const override {
        journal_->push_back("find_user " + name);
        return db_->find_user(name);
    }

    std::vector<gid_t> groups_of(const ecf::os::Account& account) const override {
        journal_->push_back("groups_of " + account.name);
        return db_->groups_of(account);
    }

private:
    std::shared_ptr<FakeAccountDatabase> db_;
    std::shared_ptr<std::vector<std::string>> journal_;
};

///
/// @brief Provides a log, a fake account database recording its lookups, and a System configured with them, for the
///        duration of a test; System is destroyed at the end, with its configuration and seams.
///
class WithPersonas {
public:
    explicit WithPersonas(bool enabled, bool log_commands = true)
        : directory_(scaffold::MakeDirectory{}.create()),
          log_path_((directory_.path() / "system.log").string()),
          log_(log_path_) {
        // Ids distinct from those of the account of the test, which is the server account here
        const uid_t base = ::getuid() + 10001;
        db_->add_user("alice", base, base, {base + 1000});
        db_->add_user("bob", base + 1, base + 1);
        db_->add_user("ecfroot", 0, 0);
        db_->add_user("ecfserver", ::getuid(), ::getgid());
        System::Configuration configuration;
        configuration.log_commands     = log_commands;
        configuration.personas_enabled = enabled;
        configuration.accounts         = std::make_shared<RecordingDatabase>(db_, journal_);
        System::instance()->set_configuration(configuration);
        System::instance()->setDefs(defs_);

        // By default, the commands run as the account of the test: it cannot take another identity
        System::TestSeams seams;
        seams.spawner = [this](const ecf::os::ChildPlan& plan) {
            journal_->push_back("spawn");
            if (plan.identity) {
                identities_.push_back(plan.identity->user + " " + plan.identity->home);
            }
            auto own = plan;
            own.identity.reset();
            return ecf::os::spawn(own);
        };
        seams.on_existing_spawn = [this] { ++existing_spawns_; };
        System::instance()->set_test_seams(seams);
    }

    WithPersonas(const WithPersonas&)            = delete;
    WithPersonas& operator=(const WithPersonas&) = delete;

    ~WithPersonas() { System::destroy(); }

    /// The whole content of the log
    std::string contents() const {
        Log::instance()->flush_only();
        std::string contents;
        BOOST_REQUIRE_MESSAGE(File::open(log_path_, contents), "Could not open the log " << log_path_);
        return contents;
    }

    /// The records of a type written to the log, without their type and time stamp
    std::vector<std::string> records(const std::string& type) const {
        const std::regex record("^" + type + R"(:\[[^\]]+\] (.*)$)");
        std::vector<std::string> found;
        std::istringstream lines(contents());
        for (std::string line; std::getline(lines, line);) {
            if (std::smatch match; std::regex_match(line, match, record)) {
                found.push_back(match.str(1));
            }
        }
        return found;
    }

    /// The number of records of a type holding a text
    std::size_t count(const std::string& type, const std::string& text) const {
        const auto all = records(type);
        return static_cast<std::size_t>(std::count_if(
            all.begin(), all.end(), [&](const std::string& r) { return r.find(text) != std::string::npos; }));
    }

    /// Sets the default Persona of System, or none
    void set_default(const std::optional<std::string>& user) {
        auto configuration            = System::instance()->configuration();
        configuration.default_persona = user;
        System::instance()->set_configuration(configuration);
    }

    FakeAccountDatabase& db() { return *db_; }
    std::vector<std::string>& journal() { return *journal_; }
    int existing_spawns() const { return existing_spawns_; }
    /// The user and the home of the identity of each plan spawned by the default spawner, with a Persona
    const std::vector<std::string>& identities() const { return identities_; }
    const fs::path& directory() const { return directory_.path(); }

    /// The definitions given to System
    const defs_ptr& defs() const { return defs_; }

    /// Adds the task /s/<name> to the definitions given to System, so that a failure is reported on it
    task_ptr add_task(const std::string& name) {
        suite_ptr suite = defs_->findSuite("s");
        if (!suite) {
            suite = defs_->add_suite("s");
        }
        return suite->add_task(name);
    }

    /// The seams of the fixture, counting the calls of the existing launcher, with another spawner
    System::TestSeams seams_with(std::function<ecf::os::Spawned(const ecf::os::ChildPlan&)> spawner) {
        System::TestSeams seams;
        seams.spawner           = std::move(spawner);
        seams.on_existing_spawn = [this] { ++existing_spawns_; };
        return seams;
    }

private:
    scaffold::Directory directory_;
    std::string log_path_;
    scaffold::TestLog log_;
    defs_ptr defs_                                     = Defs::create();
    std::shared_ptr<FakeAccountDatabase> db_           = std::make_shared<FakeAccountDatabase>();
    std::shared_ptr<std::vector<std::string>> journal_ = std::make_shared<std::vector<std::string>>();
    int existing_spawns_                               = 0;
    std::vector<std::string> identities_;
};

/// Waits for every child spawned by System to terminate, and handles the terminations
void wait_for_children() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (System::instance()->process() != 0) {
        if (std::chrono::steady_clock::now() > deadline) {
            BOOST_FAIL("The spawned commands did not terminate");
        }
        Signal unblock_on_destruction_then_reblock;
        System::instance()->processTerminatedChildren();
    }
}

/// Spawns a job command at a path, with a Persona or none; returns whether it was spawned, and the reason otherwise
std::pair<bool, std::string>
spawn_at(const std::string& path, const std::string& cmd, const std::optional<std::string>& persona) {
    std::string error;
    const auto attr = persona ? std::optional<PersonaAttr>(PersonaAttr::create(*persona)) : std::nullopt;
    const bool ok = System::instance()->spawn(System::ECF_JOB_CMD, cmd, cmd, {}, path, error, attr ? &*attr : nullptr);
    return {ok, error};
}

/// Whether SIGCHLD is blocked in the calling thread
bool sigchld_blocked() {
    sigset_t current;
    sigemptyset(&current);
    pthread_sigmask(SIG_BLOCK, nullptr, &current);
    return sigismember(&current, SIGCHLD) == 1;
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Node)

BOOST_AUTO_TEST_SUITE(T_SpawnAsPersona)

///
/// @brief With a default Persona, a command without an effective Persona runs as the default, resolved as any Persona;
///        one with an effective Persona runs as it; without a default, as the server account (R-EXE-1180,
///        R-EXE-0770.1).
///
BOOST_AUTO_TEST_CASE(test_default_persona_runs_the_commands_without_a_persona) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    personas.set_default("bob");
    BOOST_CHECK(spawn_at("/s/t", "true", std::nullopt).first);
    BOOST_CHECK(spawn_at("/s/u", "true", std::string("alice")).first);
    personas.set_default(std::nullopt);
    BOOST_CHECK(spawn_at("/s/v", "true", std::nullopt).first);
    wait_for_children();

    // bob for the first, alice for the second, the server account (no identity) for the third
    BOOST_REQUIRE_EQUAL(personas.identities().size(), 2U);
    BOOST_CHECK(personas.identities().at(0).rfind("bob ", 0) == 0);
    BOOST_CHECK(personas.identities().at(1).rfind("alice ", 0) == 0);
    BOOST_CHECK(
        personas.journal() ==
        (std::vector<std::string>{
            "find_user bob", "groups_of bob", "spawn", "find_user alice", "groups_of alice", "spawn", "spawn"}));
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief A refused effective Persona is never replaced by the default; a refused default is reported as such
///        (R-EXE-1190, R-EXE-0680).
///
BOOST_AUTO_TEST_CASE(test_refused_persona_never_falls_back_to_the_default) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    personas.set_default("bob");
    const auto [ok, error] = spawn_at("/s/t", "true", std::string("nosuchuser"));
    BOOST_CHECK(!ok);
    BOOST_CHECK_MESSAGE(error.find("ECF_JOB_CMD of /s/t as Persona nosuchuser") != std::string::npos, error);
    BOOST_CHECK(personas.journal() == (std::vector<std::string>{"find_user nosuchuser"})); // bob never looked up
    BOOST_CHECK(personas.identities().empty());

    // A default that cannot be used: the command is refused, never run as the server account
    personas.set_default("nosuchdefault");
    const auto [run, refusal] = spawn_at("/s/u", "true", std::nullopt);
    BOOST_CHECK(!run);
    BOOST_CHECK_MESSAGE(refusal.find("ECF_JOB_CMD of /s/u as the default Persona nosuchdefault") != std::string::npos,
                        refusal);
    BOOST_CHECK_EQUAL(personas.count("ERR", "as the default Persona nosuchdefault"), 1U);
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
    BOOST_CHECK_EQUAL(System::instance()->process(), 0);
}

///
/// @brief capture() runs a command with the identity a job of its node would have, returns its output, and reports a
///        refusal, a failed set-up and a failing command; nothing is registered (R-EXE-1200, R-EXE-1210, R-EXE-1220).
///
BOOST_AUTO_TEST_CASE(test_capture_runs_as_the_identity_of_the_node) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    std::vector<std::string> planned;
    System::TestSeams seams = personas.seams_with({});
    seams.capturer          = [&](const ecf::os::ChildPlan& plan) {
        planned.push_back(plan.identity ? plan.identity->user : "<server>");
        auto own = plan;
        own.identity.reset(); // the account of the test cannot take another identity
        return ecf::os::run_capture(own);
    };
    System::instance()->set_test_seams(seams);
    auto capture = [](const std::string& command, const std::optional<std::string>& persona, std::string& error) {
        const auto attr = persona ? std::optional<PersonaAttr>(PersonaAttr::create(*persona)) : std::nullopt;
        std::vector<std::string> lines;
        const bool ok =
            System::instance()->capture("ECF_FETCH", command, "/s/t", attr ? &*attr : nullptr, lines, error);
        return std::pair{ok, lines};
    };

    std::string error;
    auto [ok, lines] = capture("printf 'a\\nb'", std::string("alice"), error);
    BOOST_CHECK_MESSAGE(ok, error);
    BOOST_CHECK(lines == (std::vector<std::string>{"a", "b"}));
    personas.set_default("bob");
    BOOST_CHECK(capture("true", std::nullopt, error).first);
    personas.set_default(std::nullopt);
    BOOST_CHECK(capture("true", std::nullopt, error).first);
    BOOST_CHECK(planned == (std::vector<std::string>{"alice", "bob", "<server>"}));

    // A refused account: nothing runs, the reason is logged
    error.clear();
    BOOST_CHECK(!capture("true", std::string("ecfroot"), error).first);
    BOOST_CHECK_MESSAGE(error.find("Could not run ECF_FETCH of /s/t as Persona ecfroot") != std::string::npos, error);
    BOOST_CHECK_EQUAL(personas.count("ERR", "ECF_FETCH of /s/t as Persona ecfroot"), 1U);
    BOOST_CHECK_EQUAL(planned.size(), 3U);

    // A failing command, and one ended by a signal: their output is not used
    error.clear();
    std::tie(ok, lines) = capture("echo partial; exit 4", std::string("alice"), error);
    BOOST_CHECK(!ok);
    BOOST_CHECK(lines.empty());
    BOOST_CHECK_MESSAGE(error.find("exited with status 4") != std::string::npos, error);
    error.clear();
    BOOST_CHECK(!capture("kill -TERM $$", std::string("alice"), error).first);
    BOOST_CHECK_MESSAGE(error.find("ended by signal " + std::to_string(SIGTERM)) != std::string::npos, error);

    // A set-up that could not be confirmed: a warning, the outcome from the wait status (here, success)
    seams.capturer = [](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        auto captured       = ecf::os::run_capture(own);
        captured.unreadable = ETIMEDOUT;
        return captured;
    };
    System::instance()->set_test_seams(seams);
    error.clear();
    BOOST_CHECK_MESSAGE(capture("echo fine", std::string("alice"), error).first, error);
    BOOST_CHECK_EQUAL(personas.count("WAR", "The set-up of ECF_FETCH of /s/t as Persona alice could not be confirmed"),
                      1U);

    // A failed set-up
    seams.capturer = [](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::Capabilities};
        return ecf::os::run_capture(own);
    };
    System::instance()->set_test_seams(seams);
    error.clear();
    BOOST_CHECK(!capture("echo ran", std::string("alice"), error).first);
    BOOST_CHECK_MESSAGE(error.find("Could not run ECF_FETCH of /s/t as Persona alice") != std::string::npos, error);

    BOOST_CHECK_EQUAL(System::instance()->process(), 0);
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief While Personas are disabled, a command with a Persona runs as the server account through the existing
///        launcher, with a log line saying so, and without any lookup in the account database (R-EXE-0780,
///        R-EXE-0790).
///
BOOST_AUTO_TEST_CASE(test_disabled_logs_and_never_looks_up) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(false);
    personas.db().fail_lookups(true, true); // a lookup would throw
    const auto output      = personas.directory() / "uid";
    const auto [ok, error] = spawn_at("/s/t", "id -u > '" + output.string() + "'", "alice");
    BOOST_REQUIRE_MESSAGE(ok, error);
    wait_for_children();

    BOOST_CHECK(personas.journal().empty());
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 1);
    BOOST_CHECK_EQUAL(personas.count("WAR", "ECF_JOB_CMD of /s/t runs as the server account, not as its Persona alice"),
                      1U);
    std::string uid;
    BOOST_REQUIRE(File::open(output.string(), uid));
    BOOST_CHECK_EQUAL(uid, std::to_string(::getuid()) + "\n");

    // Without a Persona, no line
    const auto [plain, plain_error] = spawn_at("/s/u", "true", std::nullopt);
    BOOST_REQUIRE_MESSAGE(plain, plain_error);
    wait_for_children();
    BOOST_CHECK_EQUAL(personas.count("WAR", "Persona"), 1U);
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 2);
}

///
/// @brief While Personas are enabled, the account is looked up and its groups listed before the child is created
///        (R-EXE-0580), and the existing launcher is never used.
///
BOOST_AUTO_TEST_CASE(test_enabled_looks_up_before_the_child) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    const auto [ok, error] = spawn_at("/s/t", "true", "alice");
    BOOST_REQUIRE_MESSAGE(ok, error);
    wait_for_children();

    const std::vector<std::string> expected{"find_user alice", "groups_of alice", "spawn"};
    BOOST_CHECK(personas.journal() == expected);
    // The whole identity reaches the spawn, as resolved
    BOOST_CHECK(personas.identities() == std::vector<std::string>{"alice /home/alice"});
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
    BOOST_CHECK_EQUAL(personas.count("EXT", "ECF_JOB_CMD exit"), 1U);

    // Without a Persona, no lookup, and still not the existing launcher (the server account without privileges)
    personas.journal().clear();
    const auto [plain, plain_error] = spawn_at("/s/u", "true", std::nullopt);
    BOOST_REQUIRE_MESSAGE(plain, plain_error);
    wait_for_children();
    BOOST_CHECK(personas.journal() == std::vector<std::string>{"spawn"});
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief Every refusal on the enabled path is logged with its reason, reported to the caller, and never falls back
///        to the existing launcher or to any other account (R-EXE-0680, R-EXE-0690).
///
BOOST_AUTO_TEST_CASE(test_refusals_are_logged_without_fallback) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    const std::vector<std::pair<std::string, std::string>> cases{
        {"nosuchuser", "unknown"},
        {"ecfroot", "superuser"},
        // As root, the server account is the superuser, refused as such
        {"ecfserver", ::getuid() == 0 ? "superuser" : "server account"}};
    for (const auto& [account, reason] : cases) {
        BOOST_TEST_CONTEXT(account) {
            const auto [ok, error] = spawn_at("/s/" + account, "true", account);
            BOOST_CHECK(!ok);
            BOOST_CHECK_MESSAGE(error.find(reason) != std::string::npos, error);
            BOOST_CHECK_MESSAGE(
                error.find("ECF_JOB_CMD of /s/" + account + " as Persona " + account) != std::string::npos, error);
            BOOST_CHECK_EQUAL(personas.count("ERR", error), 1U);
        }
    }

    // An unavailable account database is a refusal too
    personas.db().fail_lookups(true, false);
    const auto [ok, error] = spawn_at("/s/t", "true", "alice");
    BOOST_CHECK(!ok);
    BOOST_CHECK_MESSAGE(error.find("FakeAccountDatabase") != std::string::npos, error);

    // A failure to create the child is a refusal too
    personas.db().fail_lookups(false, false);
    System::TestSeams seams;
    seams.spawner = [](const ecf::os::ChildPlan&) -> ecf::os::Spawned { throw std::runtime_error("no fork"); };
    int existing  = 0;
    seams.on_existing_spawn = [&] { ++existing; };
    System::instance()->set_test_seams(seams);
    const auto [forked, fork_error] = spawn_at("/s/t", "true", "alice");
    BOOST_CHECK(!forked);
    BOOST_CHECK_MESSAGE(fork_error.find("no fork") != std::string::npos, fork_error);

    BOOST_CHECK_EQUAL(personas.existing_spawns() + existing, 0);
    BOOST_CHECK_EQUAL(System::instance()->process(), 0);
}

///
/// @brief A command exiting before its registration, forced through a seam that delays the registration until the
///        child has exited, is collected and reported once, as is a set-up failing at once, whose termination is
///        not reported on its task (R-EXE-0800, R-EXE-0810, D26).
///
BOOST_AUTO_TEST_CASE(test_terminations_before_the_registration) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    System::TestSeams seams;
    seams.spawner = [](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        if (plan.command == "fail") {
            own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::UserId};
        }
        return ecf::os::spawn(own);
    };
    seams.before_registration = [](pid_t pid) {
        // Waits until the child has exited, without collecting it
        siginfo_t info{};
        while (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT) < 0 && errno == EINTR) {}
    };
    System::instance()->set_test_seams(seams);

    const auto quick       = personas.add_task("quick");
    const auto fail        = personas.add_task("fail");
    const auto [ok, error] = spawn_at("/s/quick", "exit 3", "alice");
    BOOST_REQUIRE_MESSAGE(ok, error);
    BOOST_CHECK(sigchld_blocked()); // spawn() never unblocks SIGCHLD
    const auto [failed, failure] = spawn_at("/s/fail", "fail", "alice");
    BOOST_CHECK(!failed);
    BOOST_CHECK_MESSAGE(failure.find("could not set the user id") != std::string::npos, failure);
    BOOST_CHECK_EQUAL(System::instance()->process(), 2); // the failed child is registered, to be collected
    wait_for_children();

    BOOST_CHECK_EQUAL(personas.count("EXT", "ECF_JOB_CMD exit pid"), 1U);
    BOOST_CHECK_EQUAL(personas.count("EXT", "path(/s/quick) status(3)"), 1U);
    BOOST_CHECK_EQUAL(personas.count("ERR", "path(/s/quick) exited with status 3"), 1U);
    BOOST_CHECK_EQUAL(personas.count("ERR", "/s/fail"), 1U); // the refusal, never its termination
    BOOST_CHECK_EQUAL(personas.count("EXT", "/s/fail"), 0U);
    BOOST_CHECK(quick->state() == NState::ABORTED);
    BOOST_CHECK(fail->state() != NState::ABORTED);
    BOOST_CHECK(!fail->get_flag().is_set(Flag::JOBCMD_FAILED));
}

///
/// @brief A child dying before exec without writing a record is reported from its wait status, as any command that
///        fails (D26, R-EXE-0810).
///
BOOST_AUTO_TEST_CASE(test_silent_death_reported_from_the_wait_status) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    System::TestSeams seams;
    seams.spawner = [](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::GroupId, true};
        return ecf::os::spawn(own);
    };
    System::instance()->set_test_seams(seams);

    const auto task        = personas.add_task("t");
    const auto [ok, error] = spawn_at("/s/t", "true", "alice");
    BOOST_REQUIRE_MESSAGE(ok, error);
    wait_for_children();
    BOOST_CHECK_EQUAL(personas.count("EXT", "path(/s/t) status(127)"), 1U);
    BOOST_CHECK_EQUAL(personas.count("ERR", "path(/s/t) exited with status 127"), 1U);
    BOOST_CHECK_MESSAGE(task->abortedReason().find("intended to run as Persona alice") != std::string::npos,
                        task->abortedReason());
}

///
/// @brief The termination of a child whose set-up failed is never reported, even when a later command is given the
///        same process id, which is forced through the seams; the later command is reported once (R-EXE-0820).
///
BOOST_AUTO_TEST_CASE(test_failed_child_never_reported_for_a_later_command) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    System::TestSeams seams;
    seams.spawner = [](const ecf::os::ChildPlan& plan) {
        ecf::os::Spawned spawned;
        spawned.pid = fake_pid;
        if (plan.command == "fail") {
            spawned.error = ecf::os::SetupError{ecf::os::SetupStep::Groups, EPERM};
        }
        return spawned;
    };
    System::instance()->set_test_seams(seams);
    const auto first  = personas.add_task("first");
    const auto second = personas.add_task("second");
    const auto third  = personas.add_task("third");

    const auto [failed, failure] = spawn_at("/s/first", "fail", "alice");
    BOOST_CHECK(!failed);
    System::deliver_termination(fake_pid, exited_with(127)); // collected, not yet processed
    const auto [ok, error] = spawn_at("/s/second", "exit 3", "alice");
    BOOST_REQUIRE_MESSAGE(ok, error);
    BOOST_CHECK_EQUAL(System::instance()->process(), 2);
    System::deliver_termination(fake_pid, exited_with(3));
    System::instance()->processTerminatedChildren();

    BOOST_CHECK_EQUAL(System::instance()->process(), 0);
    BOOST_CHECK_EQUAL(personas.count("EXT", "path(/s/second) status(3)"), 1U);
    BOOST_CHECK_EQUAL(personas.count("EXT", "/s/first"), 0U);
    BOOST_CHECK_EQUAL(personas.count("ERR", "exited with status"), 1U);
    // The task of the failed child is untouched by any termination; the later command fails its own task only
    BOOST_CHECK(first->state() != NState::ABORTED);
    BOOST_CHECK(!first->get_flag().is_set(Flag::JOBCMD_FAILED));
    BOOST_CHECK(second->state() == NState::ABORTED);
    BOOST_CHECK(second->get_flag().is_set(Flag::JOBCMD_FAILED));
    BOOST_CHECK_MESSAGE(second->abortedReason().find("exited with status 3") != std::string::npos,
                        second->abortedReason());

    // In the other order of delivery, too: the failed child last
    const auto [again, again_error] = spawn_at("/s/third", "fail", "alice");
    BOOST_CHECK(!again);
    System::deliver_termination(fake_pid, exited_with(127));
    System::instance()->processTerminatedChildren();
    BOOST_CHECK_EQUAL(System::instance()->process(), 0);
    BOOST_CHECK_EQUAL(personas.count("EXT", "/s/third"), 0U);
    BOOST_CHECK_EQUAL(personas.count("ERR", "exited with status"), 1U);
    BOOST_CHECK(third->state() != NState::ABORTED);
    BOOST_CHECK(!third->get_flag().is_set(Flag::JOBCMD_FAILED));
}

///
/// @brief A set-up failing at each of its steps, through System, refuses the command with the reason logged once,
///        runs nothing, never reaches the existing launcher, and its termination is collected without being reported on
///        its task; so too an unavailable listing of the groups of the account (R-EXE-0680, R-EXE-0690, D26).
///
BOOST_AUTO_TEST_CASE(test_failure_at_each_step_never_falls_back) {
    ECF_NAME_THIS_TEST();

    using ecf::os::SetupStep;
    WithPersonas personas(true);
    const auto sentinel       = personas.directory() / "sentinel";
    const std::string command = "echo ran > '" + sentinel.string() + "'";
    int step_index            = 0;
    for (auto step : {SetupStep::Descriptors,
                      SetupStep::Groups,
                      SetupStep::GroupId,
                      SetupStep::UserId,
                      SetupStep::Capabilities,
                      SetupStep::NoNewPrivileges,
                      SetupStep::Verification,
                      SetupStep::Execution}) {
        BOOST_TEST_CONTEXT(ecf::os::to_string(step)) {
            System::instance()->set_test_seams(personas.seams_with([step](const ecf::os::ChildPlan& plan) {
                auto own = plan;
                if (step != SetupStep::Groups) {
                    own.identity.reset(); // the earlier steps would need privileges; Groups fails before its call
                }
                own.fault = ecf::os::InjectedFault{step};
                return ecf::os::spawn(own);
            }));
            const std::string name = "step" + std::to_string(++step_index);
            const auto task        = personas.add_task(name);
            const auto [ok, error] = spawn_at("/s/" + name, command, "alice");
            BOOST_CHECK(!ok);
            BOOST_CHECK_MESSAGE(error.find("could not " + ecf::os::to_string(step)) != std::string::npos, error);
            BOOST_CHECK_EQUAL(personas.count("ERR", "/s/" + name + " as Persona alice"), 1U);
            wait_for_children();
            BOOST_CHECK(!fs::exists(sentinel));
            BOOST_CHECK_EQUAL(personas.count("EXT", "path(/s/" + name + ")"), 0U);
            BOOST_CHECK(task->state() != NState::ABORTED);
            BOOST_CHECK(!task->get_flag().is_set(Flag::JOBCMD_FAILED));
        }
    }

    // The groups of the account cannot be listed: refused before any child
    personas.journal().clear();
    personas.db().fail_lookups(false, true);
    System::instance()->set_test_seams(personas.seams_with([&](const ecf::os::ChildPlan& plan) {
        personas.journal().push_back("spawn");
        return ecf::os::spawn(plan);
    }));
    const auto [ok, error] = spawn_at("/s/groups", command, "alice");
    BOOST_CHECK(!ok);
    BOOST_CHECK_MESSAGE(error.find("FakeAccountDatabase: the listing of the groups") != std::string::npos, error);
    BOOST_CHECK(personas.journal() == (std::vector<std::string>{"find_user alice", "groups_of alice"}));
    BOOST_CHECK_EQUAL(System::instance()->process(), 0);

    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
    BOOST_CHECK_EQUAL(personas.count("ERR", "exited with status"), 0U);
}

///
/// @brief A child whose error pipe could not be read is not a failure of its set-up: a warning is logged, and the
///        child is registered and reported from its wait status, as any command, once (D26).
///
BOOST_AUTO_TEST_CASE(test_unreadable_error_pipe_is_left_to_the_wait_status) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    System::instance()->set_test_seams(personas.seams_with([](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        auto spawned       = ecf::os::spawn(own);
        spawned.unreadable = EBADF;
        return spawned;
    }));
    const auto runs  = personas.add_task("runs");
    const auto fails = personas.add_task("fails");
    for (const auto& [name, cmd] :
         std::initializer_list<std::pair<std::string, std::string>>{{"runs", "true"}, {"fails", "exit 3"}}) {
        const auto [ok, error] = spawn_at("/s/" + name, cmd, "alice");
        BOOST_REQUIRE_MESSAGE(ok, error);
    }
    BOOST_CHECK_EQUAL(System::instance()->process(), 2);
    wait_for_children();

    BOOST_CHECK_EQUAL(personas.count("WAR", "could not be confirmed"), 2U);
    BOOST_CHECK_EQUAL(personas.count("EXT", "path(/s/runs) status(0)"), 1U);
    BOOST_CHECK_EQUAL(personas.count("EXT", "path(/s/fails) status(3)"), 1U);
    BOOST_CHECK(runs->state() != NState::ABORTED);
    BOOST_CHECK(fails->state() == NState::ABORTED);
    BOOST_CHECK(fails->get_flag().is_set(Flag::JOBCMD_FAILED));
    BOOST_CHECK_MESSAGE(fails->abortedReason().find("intended to run as Persona alice") != std::string::npos,
                        fails->abortedReason());
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief Many commands, running, failing, failing their set-up and dying silently, terminating together, are each
///        collected and reported once, and every entry is removed (D26).
///
BOOST_AUTO_TEST_CASE(test_terminations_under_load) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    System::TestSeams seams;
    seams.spawner = [](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        if (plan.command == "setup") {
            own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::Capabilities};
        }
        else if (plan.command == "silent") {
            own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::Verification, true};
        }
        return ecf::os::spawn(own);
    };
    System::instance()->set_test_seams(seams);

    const std::vector<std::string> kinds{"true", "exit 3", "setup", "silent"};
    constexpr int rounds = 24;
    for (int i = 0; i < rounds; ++i) {
        for (const auto& kind : kinds) {
            const auto path = "/s/" + std::to_string(i) + "/" +
                              (kind == "exit 3" ? "fails"
                               : kind == "true" ? "runs"
                                                : kind);
            const auto [ok, error] =
                spawn_at(path, kind, i % 2 == 0 ? std::optional<std::string>("alice") : std::nullopt);
            BOOST_CHECK_EQUAL(ok, kind != "setup");
        }
    }
    wait_for_children();

    BOOST_CHECK_EQUAL(personas.count("EXT", "ECF_JOB_CMD exit pid"), 3U * rounds);
    BOOST_CHECK_EQUAL(personas.count("EXT", "/runs) status(0)"), rounds);
    BOOST_CHECK_EQUAL(personas.count("EXT", "/fails) status(3)"), rounds);
    BOOST_CHECK_EQUAL(personas.count("EXT", "/silent) status(127)"), rounds);
    BOOST_CHECK_EQUAL(personas.count("EXT", "/setup"), 0U);
    BOOST_CHECK_EQUAL(personas.count("ERR", "/setup"), rounds); // each refusal, once
    BOOST_CHECK_EQUAL(System::instance()->process(), 0);
}

///
/// @brief A child of popen, unrelated to System, is still collected by pclose while SIGCHLD is blocked, between
///        commands spawned as Personas (D26).
///
BOOST_AUTO_TEST_CASE(test_popen_child_collected_by_pclose) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    const auto [ok, error] = spawn_at("/s/t", "true", "alice");
    BOOST_REQUIRE_MESSAGE(ok, error);
    FILE* pipe = ::popen("exit 4", "r"); // NOLINT(bugprone-command-processor): the child of popen is the subject
    BOOST_REQUIRE(pipe != nullptr);
    const int status = ::pclose(pipe);
    BOOST_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 4);
    wait_for_children();
    BOOST_CHECK_EQUAL(personas.count("EXT", "ECF_JOB_CMD exit pid"), 1U);
}

///
/// @brief A command spawned while Personas are enabled sees the signal mask and dispositions of a command spawned while
///        they are disabled (R-EXE-0670).
///
BOOST_AUTO_TEST_CASE(test_signals_as_while_disabled) {
    ECF_NAME_THIS_TEST();

    if (!fs::exists("/proc/self/status")) {
        BOOST_TEST_MESSAGE("Skipped: no /proc/self/status");
        return;
    }
    std::vector<std::string> seen;
    for (const bool enabled : {false, true}) {
        WithPersonas personas(enabled);
        const auto output = personas.directory() / "signals";
        // The command reads its own status: with exec, grep replaces the shell. Reading the status of the shell ($$)
        // instead would race with it: while waiting for a child, dash briefly blocks every signal
        const auto [ok, error] =
            spawn_at("/s/t", "exec grep -E '^Sig(Blk|Ign|Cgt)' /proc/self/status > '" + output.string() + "'", "alice");
        BOOST_REQUIRE_MESSAGE(ok, error);
        wait_for_children();
        std::string signals;
        BOOST_REQUIRE(File::open(output.string(), signals));
        BOOST_REQUIRE(!signals.empty());
        seen.push_back(signals);
    }
    BOOST_CHECK_EQUAL(seen.at(1), seen.at(0));
}

///
/// @brief A task run without a script, with its own Persona when one is given: its job, kill and status commands
///        append "job", "kill" and "status" to the file named after the task, in the directory of the test.
///
task_ptr no_script_task(WithPersonas& personas, const std::string& name, const std::string& persona) {
    const auto task = personas.add_task(name);
    task->addVariable(Variable::new_variable("ECF_NO_SCRIPT", "1"));
    const auto out = personas.directory().string();
    task->addVariable(Variable::new_variable("ECF_JOB_CMD", "echo job >> '" + out + "/" + name + "'"));
    task->addVariable(Variable::new_variable("ECF_KILL_CMD", "echo kill >> '" + out + "/" + name + "'"));
    task->addVariable(Variable::new_variable("ECF_STATUS_CMD", "echo status >> '" + out + "/" + name + "'"));
    if (!persona.empty()) {
        task->addPersona(PersonaAttr::create(persona));
    }
    return task;
}

///
/// @brief A job that cannot run as its Persona aborts its task with JOBCMD_FAILED and an abort reason holding the
///        reason of the refusal, which is logged; nothing runs (R-EXE-0590, R-EXE-0600, R-EXE-0610, R-EXE-0700,
///        R-EXE-0710).
///
BOOST_AUTO_TEST_CASE(test_refused_job_aborts_with_the_reason) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    const std::vector<std::pair<std::string, std::string>> cases{
        {"nosuchuser", "unknown"},
        {"ecfroot", "superuser"},
        {"ecfserver", ::getuid() == 0 ? "superuser" : "server account"}};
    for (const auto& [account, reason] : cases) {
        BOOST_TEST_CONTEXT(account) {
            const auto task = no_script_task(personas, "job_" + account, account);
            JobsParam jobs(60, true, true);
            BOOST_CHECK(!task->submitJob(jobs));
            BOOST_CHECK(task->state() == NState::ABORTED);
            BOOST_CHECK(task->get_flag().is_set(Flag::JOBCMD_FAILED));
            BOOST_CHECK_MESSAGE(task->abortedReason().find("Persona " + account) != std::string::npos,
                                task->abortedReason());
            BOOST_CHECK_MESSAGE(task->abortedReason().find(reason) != std::string::npos, task->abortedReason());
            BOOST_CHECK_EQUAL(personas.count("ERR", "/s/job_" + account + " as Persona " + account), 1U);
            // The reason appears once among the errors of the submission
            const std::string errors = jobs.errorMsg();
            const std::string what   = "ECF_JOB_CMD of /s/job_" + account + " as Persona " + account;
            BOOST_CHECK_MESSAGE(errors.find(what) != std::string::npos && errors.find(what) == errors.rfind(what),
                                errors);
            wait_for_children();
            BOOST_CHECK(!fs::exists(personas.directory() / ("job_" + account)));
        }
    }
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief A job whose set-up fails, and a job submitted from a script, abort with the reason too; a job that ran and
///        failed is aborted from its exit status, without the reason of a refusal (R-EXE-0700, D30).
///
BOOST_AUTO_TEST_CASE(test_failed_setup_and_failed_job_are_distinct) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    System::instance()->set_test_seams(personas.seams_with([](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        if (plan.command.find("setup") != std::string::npos) {
            own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::UserId};
        }
        return ecf::os::spawn(own);
    }));

    const auto setup = no_script_task(personas, "setup", "alice");
    JobsParam setup_jobs(60, true, true);
    BOOST_CHECK(!setup->submitJob(setup_jobs));
    BOOST_CHECK(setup->state() == NState::ABORTED);
    BOOST_CHECK_MESSAGE(setup->abortedReason().find("could not set the user id") != std::string::npos,
                        setup->abortedReason());

    // From a script: the other submission function
    const auto home = personas.directory() / "home";
    fs::create_directories(home / "s");
    std::ofstream(home / "s" / "scripted.ecf") << "echo hello\n";
    const auto scripted = personas.add_task("scripted");
    scripted->addVariable(Variable::new_variable("ECF_HOME", home.string()));
    scripted->addVariable(Variable::new_variable("ECF_JOB_CMD", "echo setup > /dev/null"));
    scripted->addPersona(PersonaAttr::create("nosuchuser"));
    JobsParam script_jobs(60, true, true);
    BOOST_CHECK(!scripted->submitJob(script_jobs));
    BOOST_CHECK(scripted->state() == NState::ABORTED);
    BOOST_CHECK(scripted->get_flag().is_set(Flag::JOBCMD_FAILED));
    BOOST_CHECK_MESSAGE(scripted->abortedReason().find("Persona nosuchuser") != std::string::npos,
                        scripted->abortedReason());
    BOOST_CHECK_MESSAGE(scripted->abortedReason().find("unknown") != std::string::npos, scripted->abortedReason());

    // A job that runs, and fails
    const auto ran = personas.add_task("ran");
    ran->addVariable(Variable::new_variable("ECF_NO_SCRIPT", "1"));
    ran->addVariable(Variable::new_variable("ECF_JOB_CMD", "exit 3"));
    ran->addPersona(PersonaAttr::create("alice"));
    JobsParam ran_jobs(60, true, true);
    BOOST_CHECK(ran->submitJob(ran_jobs));
    BOOST_CHECK(ran->state() == NState::SUBMITTED);
    wait_for_children();
    BOOST_CHECK(ran->state() == NState::ABORTED);
    BOOST_CHECK_MESSAGE(ran->abortedReason().find("exited with status 3") != std::string::npos, ran->abortedReason());
    BOOST_CHECK_MESSAGE(ran->abortedReason().find("Could not run") == std::string::npos, ran->abortedReason());
}

///
/// @brief With Personas disabled, the script of a task through ECF_SCRIPT_CMD is obtained by popen(), and a failure
///        reported as before Personas, without a detail of the capture (R-EXE-0780).
///
BOOST_AUTO_TEST_CASE(test_script_commands_while_disabled_are_unchanged) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(false);
    int captures            = 0;
    System::TestSeams seams = personas.seams_with({});
    seams.capturer          = [&](const ecf::os::ChildPlan& plan) {
        ++captures;
        return ecf::os::run_capture(plan);
    };
    System::instance()->set_test_seams(seams);
    const auto home = personas.directory() / "home";
    fs::create_directories(home / "s");
    const auto task = personas.add_task("disabled");
    task->addVariable(Variable::new_variable("ECF_HOME", home.string()));
    task->addVariable(Variable::new_variable("ECF_SCRIPT_CMD", "exit 1"));
    task->addPersona(PersonaAttr::create("alice"));
    BOOST_CHECK_EXCEPTION(
        {
            std::string script;
            task->locatedEcfFile().script(script);
        },
        std::runtime_error,
        [](const std::runtime_error& e) {
            const std::string expected = "EcfFile::script: Could not open script for task/alias /s/disabled using "
                                         "command exit 1";
            BOOST_TEST_INFO("what: " << e.what());
            return std::string(e.what()) == expected;
        });
    BOOST_CHECK_EQUAL(captures, 0);
}

///
/// @brief Without Personas, an edited submission whose script command fails leaves the task aborted with the reason
///        of the failure, reported once among the errors of the submission.
///
BOOST_AUTO_TEST_CASE(test_an_edited_submission_reports_a_failed_script_command) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(false);
    const auto home = personas.directory() / "home";
    fs::create_directories(home / "s");
    const auto task = personas.add_task("edited");
    task->addVariable(Variable::new_variable("ECF_HOME", home.string()));
    task->addVariable(Variable::new_variable("ECF_SCRIPT_CMD", "exit 3"));
    task->addVariable(Variable::new_variable("ECF_JOB_CMD", "true"));

    JobsParam jobs(60, true, true);
    jobs.set_user_edit_variables({{"SOME", "value"}});
    BOOST_CHECK(!task->submitJob(jobs));
    BOOST_CHECK(task->state() == NState::ABORTED);

    const std::string reason = "non-zero exit : script via cmd exit 3 for task /s/edited";
    const std::string reply  = jobs.errorMsg();
    BOOST_CHECK_MESSAGE(reply.find(reason) != std::string::npos && reply.find(reason) == reply.rfind(reason), reply);
    BOOST_CHECK_MESSAGE(task->abortedReason().find(reason) != std::string::npos, task->abortedReason());
    BOOST_CHECK(!fs::exists(home / "s" / "edited.job1"));
}

///
/// @brief The script of a job obtained by ECF_SCRIPT_CMD or ECF_FETCH is produced by a command run as the Persona of
///        the task, otherwise as the default Persona; one that cannot run so leaves the job uncreated, the task
///        aborted, with the reason among the errors of the submission (R-EXE-1200, R-EXE-1210, R-EXE-1220).
///
BOOST_AUTO_TEST_CASE(test_script_commands_run_as_the_persona_of_the_task) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    personas.set_default("bob");
    std::vector<std::string> planned;
    System::TestSeams seams = personas.seams_with([](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        return ecf::os::spawn(own);
    });
    seams.capturer          = [&](const ecf::os::ChildPlan& plan) {
        planned.push_back((plan.identity ? plan.identity->user : "<server>") + ": " + plan.command);
        auto own = plan;
        own.identity.reset();
        return ecf::os::run_capture(own);
    };
    System::instance()->set_test_seams(seams);

    const auto home = personas.directory() / "home";
    fs::create_directories(home / "s");
    auto scripted = [&](const std::string& name, const std::string& variable, const std::string& persona) {
        const auto task = personas.add_task(name);
        task->addVariable(Variable::new_variable("ECF_HOME", home.string()));
        task->addVariable(Variable::new_variable(
            variable, variable == "ECF_FETCH" ? "printf 'echo fetched\\n'; true" : "printf 'echo scripted\\n'"));
        task->addVariable(Variable::new_variable("ECF_JOB_CMD", "true"));
        if (!persona.empty()) {
            task->addPersona(PersonaAttr::create(persona));
        }
        return task;
    };

    const auto by_alice = scripted("by_alice", "ECF_SCRIPT_CMD", "alice");
    const auto by_bob   = scripted("by_bob", "ECF_FETCH", "");
    JobsParam jobs(60, true, true);
    BOOST_CHECK_MESSAGE(by_alice->submitJob(jobs), jobs.errorMsg());
    BOOST_CHECK_MESSAGE(by_bob->submitJob(jobs), jobs.errorMsg());
    wait_for_children();
    BOOST_REQUIRE_EQUAL(planned.size(), 2U);
    BOOST_CHECK_MESSAGE(planned.at(0) == "alice: printf 'echo scripted\\n'", planned.at(0));
    BOOST_CHECK_MESSAGE(planned.at(1).rfind("bob: printf 'echo fetched\\n'; true -s by_bob", 0) == 0, planned.at(1));
    std::string job;
    BOOST_REQUIRE(File::open((home / "s" / "by_alice.job1").string(), job));
    BOOST_CHECK_MESSAGE(job.find("echo scripted") != std::string::npos, job);
    BOOST_REQUIRE(File::open((home / "s" / "by_bob.job1").string(), job));
    BOOST_CHECK_MESSAGE(job.find("echo fetched") != std::string::npos, job);

    // Refused: no job, the task aborted, the reason reported
    const auto refused = scripted("refused", "ECF_SCRIPT_CMD", "nosuchuser");
    JobsParam refused_jobs(60, true, true);
    BOOST_CHECK(!refused->submitJob(refused_jobs));
    BOOST_CHECK(refused->state() == NState::ABORTED);
    BOOST_CHECK_MESSAGE(refused_jobs.errorMsg().find(
                            "Could not run ECF_SCRIPT_CMD of /s/refused as Persona nosuchuser") != std::string::npos,
                        refused_jobs.errorMsg());
    BOOST_CHECK(!fs::exists(home / "s" / "refused.job1"));
    BOOST_CHECK_EQUAL(planned.size(), 2U);

    // The script asked for by --file: the reason of the refusal returned with the error (R-EXE-1220)
    BOOST_CHECK_EXCEPTION(
        {
            std::string script;
            refused->locatedEcfFile().script(script);
        },
        std::runtime_error,
        [](const std::runtime_error& e) {
            const std::string what = e.what();
            BOOST_TEST_INFO("what: " << what);
            return what.find("Could not run ECF_SCRIPT_CMD of /s/refused as Persona nosuchuser") != std::string::npos &&
                   what.find("unknown account") != std::string::npos;
        });

    // Submitted with user variables (an edited submission): the reason reaches the abort reason of the task too
    const auto edited = scripted("edited", "ECF_SCRIPT_CMD", "nosuchuser");
    JobsParam edited_jobs(60, true, true);
    edited_jobs.set_user_edit_variables({{"SOME", "value"}});
    BOOST_CHECK(!edited->submitJob(edited_jobs));
    BOOST_CHECK(edited->state() == NState::ABORTED);
    {
        // Once in the reply of the submission
        const std::string reply = edited_jobs.errorMsg();
        const std::string what  = "ECF_SCRIPT_CMD of /s/edited as Persona nosuchuser";
        BOOST_CHECK_MESSAGE(reply.find(what) != std::string::npos && reply.find(what) == reply.rfind(what), reply);
    }
    BOOST_CHECK_MESSAGE(edited->abortedReason().find("ECF_SCRIPT_CMD of /s/edited as Persona nosuchuser") !=
                            std::string::npos,
                        edited->abortedReason());

    // The include of a fetched script is obtained through a command too, run as the identity of the task. (As on the
    // base commit, that command is the path of the include followed by -i, not ECF_FETCH: it fails here, and so does
    // the job; see U11 of the report)
    std::ofstream(home / "fetch.sh") << "printf '%%include <inc.h>\\necho body\\n'\n";
    const auto with_include = personas.add_task("with_include");
    with_include->addVariable(Variable::new_variable("ECF_HOME", home.string()));
    with_include->addVariable(Variable::new_variable("ECF_FETCH", "sh " + (home / "fetch.sh").string()));
    with_include->addVariable(Variable::new_variable("ECF_JOB_CMD", "true"));
    with_include->addPersona(PersonaAttr::create("alice"));
    planned.clear();
    JobsParam include_jobs(60, true, true);
    BOOST_CHECK(!with_include->submitJob(include_jobs));
    BOOST_REQUIRE_EQUAL(planned.size(), 2U);
    BOOST_CHECK_MESSAGE(planned.at(0).find("alice: sh ") == 0 &&
                            planned.at(0).find(" -s with_include") != std::string::npos,
                        planned.at(0));
    BOOST_CHECK_MESSAGE(planned.at(1).find("alice: ") == 0 && planned.at(1).find("inc.h -i") != std::string::npos,
                        planned.at(1));

    // An output that cannot be read is a failure, never a script (R-EXE-1220)
    seams.capturer = [](const ecf::os::ChildPlan&) {
        ecf::os::Captured captured;
        captured.status     = 0;
        captured.read_error = EIO;
        return captured;
    };
    System::instance()->set_test_seams(seams);
    const auto unread = scripted("unread", "ECF_SCRIPT_CMD", "alice");
    JobsParam unread_jobs(60, true, true);
    BOOST_CHECK(!unread->submitJob(unread_jobs));
    BOOST_CHECK_MESSAGE(unread_jobs.errorMsg().find("Could not read the output of ECF_SCRIPT_CMD of /s/unread") !=
                            std::string::npos,
                        unread_jobs.errorMsg());
    BOOST_CHECK(!fs::exists(home / "s" / "unread.job1"));
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief A kill or a status that cannot run as its Persona sets its flag, leaves the active task as it is, and
///        throws the reason, which the server returns to the client; a kill or a status that ran and failed sets its
///        flag from its exit status only (R-EXE-0720, R-EXE-0730, R-EXE-0740, D30).
///
BOOST_AUTO_TEST_CASE(test_refused_kill_and_status_keep_the_task) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    // Each refused account, and a set-up failing (as alice)
    const std::vector<std::tuple<std::string, std::string, bool>> cases{
        {"nosuchuser", "unknown", false},
        {"ecfroot", "superuser", false},
        {"ecfserver", ::getuid() == 0 ? "superuser" : "server account", false},
        {"alice", "could not set the user id", true}};
    for (const auto& [account, reason, setup] : cases) {
        BOOST_TEST_CONTEXT(account << (setup ? " (set-up)" : "")) {
            System::instance()->set_test_seams(personas.seams_with([setup = setup](const ecf::os::ChildPlan& plan) {
                auto own = plan;
                own.identity.reset();
                if (setup) {
                    own.fault = ecf::os::InjectedFault{ecf::os::SetupStep::UserId};
                }
                return ecf::os::spawn(own);
            }));
            const std::string name = "active_" + account + (setup ? "_setup" : "");
            const auto task        = no_script_task(personas, name, account);
            task->init("4242");
            task->set_state(NState::ACTIVE);
            const std::string what     = "of /s/" + name + " as Persona " + account;
            const std::string expected = reason; // a structured binding cannot be captured in C++17

            BOOST_CHECK_EXCEPTION(task->kill(), std::runtime_error, [&](const std::runtime_error& e) {
                const std::string text = e.what();
                BOOST_CHECK_MESSAGE(text.find(expected) != std::string::npos, text);
                return text.find("ECF_KILL_CMD " + what) != std::string::npos;
            });
            BOOST_CHECK_EXCEPTION(task->status(), std::runtime_error, [&](const std::runtime_error& e) {
                const std::string text = e.what();
                BOOST_CHECK_MESSAGE(text.find(expected) != std::string::npos, text);
                return text.find("ECF_STATUS_CMD " + what) != std::string::npos;
            });
            wait_for_children(); // a failed child, collected
            BOOST_CHECK(task->get_flag().is_set(Flag::KILLCMD_FAILED));
            BOOST_CHECK(task->get_flag().is_set(Flag::STATUSCMD_FAILED));
            const auto& kill_failure   = task->command_failure(Flag::KILLCMD_FAILED);
            const auto& status_failure = task->command_failure(Flag::STATUSCMD_FAILED);
            BOOST_CHECK_MESSAGE(kill_failure.find("Could not run ECF_KILL_CMD " + what) == 0, kill_failure);
            BOOST_CHECK_MESSAGE(status_failure.find("Could not run ECF_STATUS_CMD " + what) == 0, status_failure);
            BOOST_CHECK(kill_failure.find(" [ ") == std::string::npos);
            BOOST_CHECK(status_failure.find(" [ ") == std::string::npos);
            BOOST_CHECK(!task->get_flag().is_set(Flag::KILLED));
            BOOST_CHECK(!task->get_flag().is_set(Flag::STATUS));
            BOOST_CHECK(task->state() == NState::ACTIVE);
            BOOST_CHECK(!fs::exists(personas.directory() / name));
        }
    }
    System::instance()->set_test_seams(personas.seams_with([](const ecf::os::ChildPlan& plan) {
        auto own = plan;
        own.identity.reset();
        return ecf::os::spawn(own);
    }));

    // Commands that run as their Persona, and fail
    const auto ran = personas.add_task("ran");
    ran->addVariable(Variable::new_variable("ECF_KILL_CMD", "exit 3"));
    ran->addVariable(Variable::new_variable("ECF_STATUS_CMD", "exit 4"));
    ran->addPersona(PersonaAttr::create("alice"));
    ran->init("4243");
    ran->set_state(NState::ACTIVE);
    BOOST_CHECK_NO_THROW(ran->kill());
    BOOST_CHECK_NO_THROW(ran->status());
    BOOST_CHECK(!ran->get_flag().is_set(Flag::KILLCMD_FAILED));
    wait_for_children();
    BOOST_CHECK(ran->get_flag().is_set(Flag::KILLCMD_FAILED));
    BOOST_CHECK(ran->get_flag().is_set(Flag::STATUSCMD_FAILED));
    BOOST_CHECK(ran->state() == NState::ACTIVE);
    BOOST_CHECK_EQUAL(personas.count("ERR", "Could not run ECF_KILL_CMD of /s/ran"), 0U);
    BOOST_CHECK_EQUAL(personas.existing_spawns(), 0);
}

///
/// @brief The job, kill and status commands resolve the effective Persona at the moment of the spawn: of the task, of
///        its family, of its suite, of the task of an alias, and the Persona set since (R-EXE-0530, R-EXE-0540,
///        R-EXE-0560, D12, D27).
///
BOOST_AUTO_TEST_CASE(test_commands_resolve_the_effective_persona) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    // Records the user of each plan
    auto users = std::make_shared<std::vector<std::string>>();
    System::instance()->set_test_seams(personas.seams_with([users](const ecf::os::ChildPlan& plan) {
        users->push_back(plan.identity ? plan.identity->user : std::string("(server)"));
        auto own = plan;
        own.identity.reset();
        return ecf::os::spawn(own);
    }));

    const auto suite = personas.defs()->add_suite("p");
    suite->addPersona(PersonaAttr::create("alice"));
    suite->addVariable(Variable::new_variable("ECF_NO_SCRIPT", "1"));
    suite->addVariable(Variable::new_variable("ECF_JOB_CMD", "true"));
    suite->addVariable(Variable::new_variable("ECF_KILL_CMD", "true"));
    suite->addVariable(Variable::new_variable("ECF_STATUS_CMD", "true"));
    const auto of_suite  = suite->add_task("of_suite");
    const auto family    = suite->add_family("f");
    const auto of_family = family->add_task("of_family");
    family->addPersona(PersonaAttr::create("bob"));
    const auto own_task = family->add_task("own");
    own_task->addPersona(PersonaAttr::create("alice"));
    const auto alias = own_task->add_alias_only();
    const auto none  = personas.defs()->add_suite("q")->add_task("none");
    none->addVariable(Variable::new_variable("ECF_NO_SCRIPT", "1"));
    none->addVariable(Variable::new_variable("ECF_JOB_CMD", "true"));

    for (Submittable* submittable :
         std::vector<Submittable*>{of_suite.get(), of_family.get(), own_task.get(), alias.get(), none.get()}) {
        JobsParam jobs(60, true, true);
        BOOST_CHECK_MESSAGE(submittable->submitJob(jobs), jobs.errorMsg());
    }
    {
        const std::vector<std::string> expected{"alice", "bob", "alice", "alice", "(server)"};
        BOOST_CHECK_EQUAL_COLLECTIONS(users->begin(), users->end(), expected.begin(), expected.end());
    }

    // Kill and status after a change of Persona: resolved again
    users->clear();
    own_task->init("4300");
    own_task->set_state(NState::ACTIVE);
    own_task->deletePersona();
    own_task->addPersona(PersonaAttr::create("bob"));
    own_task->add_variable("ECF_KILL_CMD", "test %ECF_PERSONA% = bob");
    own_task->add_variable("ECF_STATUS_CMD", "test %ECF_PERSONA:missing% = bob");
    own_task->kill();
    own_task->status();
    {
        const std::vector<std::string> expected{"bob", "bob"};
        BOOST_CHECK_EQUAL_COLLECTIONS(users->begin(), users->end(), expected.begin(), expected.end());
    }
    wait_for_children();
    BOOST_CHECK(!own_task->get_flag().is_set(Flag::KILLCMD_FAILED));
    BOOST_CHECK(!own_task->get_flag().is_set(Flag::STATUSCMD_FAILED));
}

///
/// @brief Reports the Persona selected at spawn time and synchronises failure details without aborting an active task.
///
BOOST_AUTO_TEST_CASE(test_failed_commands_report_the_persona_that_ran_them) {
    ECF_NAME_THIS_TEST();

    struct ServerScope
    {
        const bool previous = Ecf::server();
        ServerScope() { Ecf::set_server(true); }
        ~ServerScope() { Ecf::set_server(previous); }
    } server;
    WithPersonas personas(true, false);
    personas.set_default("bob");
    const auto task = personas.add_task("running");
    task->addVariable(Variable::new_variable("ECF_KILL_CMD", "exit 3"));
    task->addVariable(Variable::new_variable("ECF_STATUS_CMD", "exit 4"));
    task->init("4242");
    const auto job = personas.add_task("submission");
    job->set_state(NState::SUBMITTED);
    const auto client_before_failures = Defs::create();
    std::string full;
    personas.defs()->write_to_string(full, PrintStyle::NET);
    client_before_failures->restore_from_string(full);
    const auto before_failures = Ecf::state_change_no();

    auto pid = fake_pid;
    System::instance()->set_test_seams(personas.seams_with([&](const ecf::os::ChildPlan&) {
        ecf::os::Spawned result;
        result.pid = pid--;
        return result;
    }));

    task->kill(); // the default Persona, bob
    task->addPersona(PersonaAttr::create("alice"));
    task->status(); // the task Persona, alice
    const auto [spawned, error] = spawn_at("/s/submission", "exit 5", "alice");
    BOOST_REQUIRE_MESSAGE(spawned, error);

    task->changePersona(PersonaAttr::create("bob"));
    personas.set_default("alice");
    System::deliver_termination(fake_pid, exited_with(3));
    System::deliver_termination(fake_pid - 1, SIGTERM);
    System::deliver_termination(fake_pid - 2, exited_with(5));
    System::instance()->processTerminatedChildren();

    const std::string kill_failure = "ECF_KILL_CMD as the default Persona bob exited with status 3";
    const std::string status_failure =
        "ECF_STATUS_CMD (intended to run as Persona alice) died of signal " + std::to_string(SIGTERM);
    BOOST_CHECK(task->state() == NState::ACTIVE);
    BOOST_CHECK(task->abortedReason().empty());
    BOOST_CHECK_EQUAL(task->command_failure(Flag::KILLCMD_FAILED), kill_failure);
    BOOST_CHECK_EQUAL(task->command_failure(Flag::STATUSCMD_FAILED), status_failure);
    BOOST_CHECK(job->state() == NState::ABORTED);
    BOOST_CHECK_MESSAGE(job->abortedReason().find("ECF_JOB_CMD as Persona alice ") != std::string::npos,
                        job->abortedReason());
    BOOST_CHECK_MESSAGE(job->abortedReason().find("exited with status 5") != std::string::npos, job->abortedReason());

    const auto client_after_failures = Defs::create();
    personas.defs()->write_to_string(full, PrintStyle::NET);
    client_after_failures->restore_from_string(full);
    const auto full_node = client_after_failures->findAbsNode("/s/running");
    BOOST_REQUIRE(full_node);
    const auto* full_task = full_node->isSubmittable();
    BOOST_REQUIRE(full_task);
    BOOST_CHECK_EQUAL(full_task->command_failure(Flag::KILLCMD_FAILED), kill_failure);
    BOOST_CHECK_EQUAL(full_task->command_failure(Flag::STATUSCMD_FAILED), status_failure);

    auto sync = [&](unsigned int since) {
        DefsDelta changes(since);
        personas.defs()->collateChanges(0, changes);
        std::string archived;
        ecf::save_as_string(archived, changes);
        DefsDelta received(0);
        ecf::restore_from_string(archived, received);
        std::vector<std::string> changed;
        BOOST_REQUIRE(received.incremental_sync(client_before_failures, changed, 0));
    };
    sync(before_failures);
    const auto synced_node = client_before_failures->findAbsNode("/s/running");
    BOOST_REQUIRE(synced_node);
    const auto* synced_task = synced_node->isSubmittable();
    BOOST_REQUIRE(synced_task);
    BOOST_CHECK_EQUAL(synced_task->command_failure(Flag::KILLCMD_FAILED), kill_failure);
    BOOST_CHECK_EQUAL(synced_task->command_failure(Flag::STATUSCMD_FAILED), status_failure);

    const auto before_retry = Ecf::state_change_no();
    {
        SuiteChangedPtr changed(task.get());
        task->status();
    }
    System::deliver_termination(fake_pid - 3, exited_with(0));
    System::instance()->processTerminatedChildren();
    sync(before_retry);
    BOOST_CHECK_EQUAL(synced_task->command_failure(Flag::KILLCMD_FAILED), kill_failure);
    BOOST_CHECK(synced_task->command_failure(Flag::STATUSCMD_FAILED).empty());

    const auto before_complete = Ecf::state_change_no();
    {
        SuiteChangedPtr changed(task.get());
        task->complete();
    }
    sync(before_complete);
    BOOST_CHECK(synced_task->state() == NState::COMPLETE);
    BOOST_CHECK_EQUAL(synced_task->command_failure(Flag::KILLCMD_FAILED), kill_failure);
}

///
/// @brief Keeps superseded exits in the log without marking the newer command or task run as failed.
///
BOOST_AUTO_TEST_CASE(test_late_persona_command_exits_do_not_label_a_newer_attempt) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true, false);
    const auto task = personas.add_task("running");
    task->addVariable(Variable::new_variable("ECF_STATUS_CMD", "true"));
    task->addPersona(PersonaAttr::create("alice"));
    task->init("4242");

    auto pid = fake_pid;
    System::instance()->set_test_seams(personas.seams_with([&](const ecf::os::ChildPlan&) {
        ecf::os::Spawned result;
        result.pid = pid--;
        return result;
    }));

    task->status();
    task->changePersona(PersonaAttr::create("bob"));
    task->status();
    System::deliver_termination(fake_pid - 1, exited_with(0));
    System::instance()->processTerminatedChildren();
    System::deliver_termination(fake_pid, exited_with(3));
    System::instance()->processTerminatedChildren();
    BOOST_CHECK(!task->get_flag().is_set(Flag::STATUSCMD_FAILED));
    BOOST_CHECK(task->command_failure(Flag::STATUSCMD_FAILED).empty());
    BOOST_CHECK_EQUAL(personas.count("ERR", "ECF_STATUS_CMD as Persona alice"), 1U);

    task->status();
    Node::Requeue_args args;
    task->requeue(args);
    task->init("4243");
    System::deliver_termination(fake_pid - 2, exited_with(3));
    System::instance()->processTerminatedChildren();
    BOOST_CHECK(!task->get_flag().is_set(Flag::STATUSCMD_FAILED));
    BOOST_CHECK(task->command_failure(Flag::STATUSCMD_FAILED).empty());
    BOOST_CHECK_EQUAL(personas.count("ERR", "ECF_STATUS_CMD as Persona bob"), 1U);
    BOOST_CHECK(task->state() == NState::ACTIVE);

    task->deletePersona();
    task->status();
    System::deliver_termination(fake_pid - 3, exited_with(6));
    System::instance()->processTerminatedChildren();
    BOOST_CHECK_EQUAL(task->command_failure(Flag::STATUSCMD_FAILED),
                      "ECF_STATUS_CMD without a Persona exited with status 6");

    task->addPersona(PersonaAttr::create("alice"));
    task->status();
    task->changeVariable("ECF_STATUS_CMD", "");
    BOOST_CHECK_THROW(task->status(), std::runtime_error);
    System::deliver_termination(fake_pid - 4, exited_with(3));
    System::instance()->processTerminatedChildren();
    BOOST_CHECK(task->get_flag().is_set(Flag::STATUSCMD_FAILED));
    BOOST_CHECK(task->command_failure(Flag::STATUSCMD_FAILED).empty());
    BOOST_CHECK_EQUAL(personas.count("ERR", "ECF_STATUS_CMD as Persona alice"), 2U);

    const auto [spawned, error] = spawn_at("/s/running", "exit 7", "alice");
    BOOST_REQUIRE_MESSAGE(spawned, error);
    System::deliver_termination(fake_pid - 5, exited_with(7));
    System::instance()->processTerminatedChildren();
    BOOST_CHECK(task->state() == NState::ACTIVE);
    BOOST_CHECK_EQUAL(task->command_failure(Flag::JOBCMD_FAILED), "ECF_JOB_CMD as Persona alice exited with status 7");
}

///
/// @brief Resolves the generated variable at lookup time, using the same Persona choice as a command.
///
BOOST_AUTO_TEST_CASE(test_ecf_persona_follows_the_command_identity) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    const auto task = personas.add_task("task");
    std::vector<std::string> alias_script;
    const auto alias =
        task->add_alias(alias_script, {{"ECF_PERSONA", "stale"}, {"ECF_PERSONA:fallback", "stale"}}, false);
    auto listed_persona = [](const Node& node) -> std::optional<std::string> {
        std::vector<Variable> variables;
        node.gen_variables(variables);
        const auto generated = std::find_if(variables.begin(), variables.end(), [](const Variable& variable) {
            return variable.name() == "ECF_PERSONA";
        });
        if (generated == variables.end()) {
            return std::nullopt;
        }
        return generated->value();
    };
    auto check = [&](const Node& node, const std::string& user) {
        BOOST_CHECK_EQUAL(node.findGenVariable("ECF_PERSONA").value(), user);
        std::string path = "/tokens/%ECF_PERSONA%/%ECF_PERSONA:fallback%/ecflowapirc";
        BOOST_CHECK(node.variableSubstitution(path));
        BOOST_CHECK_EQUAL(path, "/tokens/" + user + "/" + user + "/ecflowapirc");
        const auto listed = listed_persona(node);
        BOOST_REQUIRE(listed);
        BOOST_CHECK_EQUAL(*listed, user);
        std::string queried;
        BOOST_CHECK(node.findParentVariableValue("ECF_PERSONA", queried));
        BOOST_CHECK_EQUAL(queried, user);
    };
    auto check_absent = [&](const Node& node) {
        BOOST_CHECK(node.findGenVariable("ECF_PERSONA").empty());
        BOOST_CHECK(!listed_persona(node));
        std::string path = "/tokens/%ECF_PERSONA:fallback%/ecflowapirc";
        BOOST_CHECK(node.variableSubstitution(path));
        BOOST_CHECK_EQUAL(path, "/tokens/fallback/ecflowapirc");
        std::string optional_user = "user=%ECF_PERSONA:%";
        BOOST_CHECK(node.variableSubstitution(optional_user));
        BOOST_CHECK_EQUAL(optional_user, "user=");
    };

    check_absent(*task);
    personas.set_default("bob");
    check(*task, "bob");
    check(*alias, "bob");

    task->suite()->addPersona(PersonaAttr::create("alice"));
    check(*task, "alice");
    check(*alias, "alice");
    task->addPersona(PersonaAttr::create("bob"));
    check(*task, "bob");
    check(*alias, "bob");
    task->deletePersona();
    task->suite()->deletePersona();
    personas.set_default(std::nullopt);
    check_absent(*task);

    task->addPersona(PersonaAttr::create("alice"));
    auto configuration             = System::instance()->configuration();
    configuration.personas_enabled = false;
    System::instance()->set_configuration(configuration);
    check_absent(*task);
    task->add_variable("ECF_PERSONA", "local");
    std::string path = "/tokens/%ECF_PERSONA%/ecflowapirc";
    BOOST_CHECK(task->variableSubstitution(path));
    BOOST_CHECK_EQUAL(path, "/tokens/local/ecflowapirc");
}

///
/// @brief An edited script always uses the current launch account despite conflicting saved variables.
///
BOOST_AUTO_TEST_CASE(test_ecf_persona_is_substituted_in_the_job_file) {
    ECF_NAME_THIS_TEST();

    WithPersonas personas(true);
    personas.set_default("bob");
    const auto task = personas.add_task("token_file");
    const auto home = personas.directory() / "home";
    fs::create_directories(home / "s");
    std::ofstream(home / "s" / "token_file.ecf") << "export ECF_AUTHTOKENS=/tokens/%ECF_PERSONA%/ecflowapirc\n"
                                                 << "test %ECF_PERSONA:legacy% = %ECF_PERSONA%\n";
    task->addVariable(Variable::new_variable("ECF_HOME", home.string()));
    task->addVariable(Variable::new_variable("ECF_JOB_CMD", "test %ECF_PERSONA% = alice"));
    task->addVariable(Variable::new_variable("ECF_PERSONA", "old_setting"));

    std::string editable_script;
    task->locatedEcfFile().edit_used_variables(editable_script);
    BOOST_CHECK_MESSAGE(editable_script.find("ECF_PERSONA = ") == std::string::npos, editable_script);
    BOOST_CHECK_MESSAGE(editable_script.find("ECF_PERSONA:legacy = ") == std::string::npos, editable_script);
    personas.set_default("alice");

    JobsParam jobs(60, true, true);
    jobs.set_user_edit_variables({{"ECF_PERSONA", "bob"}, {"ECF_PERSONA:legacy", "bob"}});
    BOOST_REQUIRE_MESSAGE(task->submitJob(jobs), jobs.errorMsg());
    wait_for_children();
    BOOST_REQUIRE_EQUAL(personas.identities().size(), 1U);
    BOOST_CHECK_EQUAL(personas.identities().front().substr(0, 6), "alice ");
    BOOST_CHECK(!task->get_flag().is_set(Flag::JOBCMD_FAILED));
    std::string job_file;
    BOOST_REQUIRE(File::open((home / "s" / "token_file.job1").string(), job_file));
    BOOST_CHECK_MESSAGE(job_file.find("export ECF_AUTHTOKENS=/tokens/alice/ecflowapirc") != std::string::npos,
                        job_file);
    BOOST_CHECK_MESSAGE(job_file.find("test alice = alice") != std::string::npos, job_file);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
