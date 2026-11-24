// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <initializer_list>

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <chrono>
    #include <fstream>
    #include <functional>
    #include <map>
    #include <sstream>
    #include <string>
    #include <vector>

    #include <boost/test/unit_test.hpp>

    #include "ecflow/attribute/PersonaAttr.hpp"
    #include "ecflow/attribute/ZombieAttr.hpp"
    #include "ecflow/base/ZombieCtrl.hpp"
    #include "ecflow/base/cts/task/InitCmd.hpp"
    #include "ecflow/core/Child.hpp"
    #include "ecflow/core/Log.hpp"
    #include "ecflow/node/Alias.hpp"
    #include "ecflow/node/Defs.hpp"
    #include "ecflow/node/Family.hpp"
    #include "ecflow/node/Flag.hpp"
    #include "ecflow/node/JobsParam.hpp"
    #include "ecflow/node/Signal.hpp"
    #include "ecflow/node/Suite.hpp"
    #include "ecflow/node/System.hpp"
    #include "ecflow/node/Task.hpp"
    #include "ecflow/test/scaffold/Naming.hpp"
    #include "ecflow/test/scaffold/TestLog.hpp"

using namespace ecf::test::persona;

namespace {

///
/// @brief Runs a scenario in the in-process harness, as the server runs: System with Personas enabled, resolving them
///        in the account database of the system.
///
/// @details Each command writes the user it runs as to `<shared>/<OUT>.<kind>`, where OUT is a variable of its node;
///          the scenario writes what it observes to the observation "outcome", one line each, which the test compares.
///
class Scenario {
public:
    Scenario()
        : shared_(server_account, 01777) {}

    /// Runs the scenario, given the definitions and the shared directory; returns the observation "outcome"
    std::string run(const std::function<void(Defs&, std::ostream&)>& scenario) {
        const int status = harness_.run([&](const fs::path& observations) {
            ecf::test::scaffold::TestLog log((observations / "system.log").string());
            ecf::System::Configuration configuration;
            configuration.personas_enabled = true;
            auto* system                   = ecf::System::instance();
            system->set_configuration(configuration);
            auto defs = Defs::create();
            system->setDefs(defs);
            std::ostringstream outcome;
            scenario(*defs, outcome);
            wait_for_children();
            std::ofstream(observations / "outcome") << outcome.str();
            ecf::System::destroy();
            return 0;
        });
        BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << harness_.observation("harness.error"));
        return harness_.observation("outcome");
    }

    /// The user a command ran as, or "(none)" when it did not run
    std::string user_of(const std::string& out, const std::string& kind) const {
        auto user = read_file(shared_.path() / (out + "." + kind));
        if (!user.empty() && user.back() == '\n') {
            user.pop_back();
        }
        return user.empty() ? std::string("(none)") : user;
    }

    /// Defines the commands of a node: each writes its user to <shared>/<out>.<kind>
    void commands_of(Node& node) const {
        const auto shared = shared_.path().string();
        node.addVariable(Variable("ECF_NO_SCRIPT", "1"));
        node.addVariable(Variable("ECF_JOB_CMD", "id -un > " + shared + "/%OUT%.job"));
        node.addVariable(Variable("ECF_KILL_CMD", "id -un > " + shared + "/%OUT%.kill # %ECF_RID%"));
        node.addVariable(Variable("ECF_STATUS_CMD", "id -un > " + shared + "/%OUT%.status"));
    }

private:
    static void wait_for_children() {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (ecf::System::instance()->process() != 0) {
            if (std::chrono::steady_clock::now() > deadline) {
                throw std::runtime_error("The commands did not terminate");
            }
            ecf::Signal unblock_on_destruction_then_reblock;
            ecf::System::instance()->processTerminatedChildren();
        }
    }

    AccountDirectory shared_;
    InProcess harness_;
};

/// Adds a task named, with its output name the same
task_ptr add_task(NodeContainer& parent, const std::string& name, const std::string& persona = "") {
    auto task = parent.add_task(name);
    task->addVariable(Variable("OUT", name));
    if (!persona.empty()) {
        task->addPersona(ecf::PersonaAttr::create(persona));
    }
    return task;
}

/// Submits the job of a submittable, then makes it active, so that it can be killed and its status asked
void submit_and_activate(Submittable& submittable, const std::string& rid, std::ostream& outcome) {
    JobsParam jobs(60, true, true);
    if (!submittable.submitJob(jobs)) {
        outcome << submittable.absNodePath() << " job refused: " << submittable.abortedReason() << "\n";
        return;
    }
    submittable.init(rid);
    submittable.set_state(NState::ACTIVE);
}

/// Kills a submittable and asks its status, writing any refusal to the outcome
void kill_and_status(Submittable& submittable, std::ostream& outcome) {
    for (const auto* kind : {"kill", "status"}) {
        try {
            std::string(kind) == "kill" ? submittable.kill() : submittable.status();
        }
        catch (const std::exception& e) {
            outcome << submittable.absNodePath() << " " << kind << " refused: " << e.what() << "\n";
        }
    }
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Jobs)

///
/// @brief The job, kill and status commands run as the effective Persona: of the task, of its family, of its suite, of
///        the task of an alias; a task without a Persona runs them as the server account; after a change of Persona,
///        kill and status run as the new one (R-EXE-0530, R-EXE-0540, R-EXE-0560, D12).
///
BOOST_AUTO_TEST_CASE(test_commands_run_as_the_effective_persona) {
    ECF_NAME_THIS_TEST();

    Scenario scenario;
    const auto outcome = scenario.run([&](Defs& defs, std::ostream& out) {
        auto s = defs.add_suite("s");
        s->addPersona(ecf::PersonaAttr::create(alice));
        scenario.commands_of(*s);
        auto of_suite = add_task(*s, "of_suite");
        auto f        = s->add_family("f");
        f->addPersona(ecf::PersonaAttr::create(bob));
        auto of_family = add_task(*f, "of_family");
        auto own       = add_task(*s, "own", bob);
        auto alias     = of_suite->add_alias_only();
        alias->add_alias_variable("OUT", "alias");
        auto q = defs.add_suite("q");
        scenario.commands_of(*q);
        auto none = add_task(*q, "none");

        int rid = 100;
        for (Submittable* submittable :
             std::vector<Submittable*>{of_suite.get(), of_family.get(), own.get(), alias.get(), none.get()}) {
            submit_and_activate(*submittable, std::to_string(++rid), out);
            kill_and_status(*submittable, out);
        }

        // A change of Persona: the suite now names bob; kill and status of of_suite run as bob
        of_suite->addVariable(Variable("OUT", "changed"));
        s->deletePersona();
        s->addPersona(ecf::PersonaAttr::create(bob));
        kill_and_status(*of_suite, out);
    });
    BOOST_CHECK_EQUAL(outcome, "");

    const std::map<std::string, std::string> expected{
        {"of_suite", alice}, {"of_family", bob}, {"own", bob}, {"alias", alice}, {"none", server_account}};
    for (const auto& [out, user] : expected) {
        for (const auto* kind : {"job", "kill", "status"}) {
            BOOST_CHECK_MESSAGE(scenario.user_of(out, kind) == user,
                                out << "." << kind << ": " << scenario.user_of(out, kind) << " instead of " << user);
        }
    }
    BOOST_CHECK_EQUAL(scenario.user_of("changed", "kill"), bob);
    BOOST_CHECK_EQUAL(scenario.user_of("changed", "status"), bob);
}

///
/// @brief A zombie is killed as the effective Persona, at the time of the kill, of the task that the definitions hold
///        at its path: the task that survives, a replacement, a task deleted and recreated, the server account for a
///        node without a Persona; no kill is spawned when no task exists there, as on the base commit (R-EXE-0540,
///        R-EXE-0550).
///
BOOST_AUTO_TEST_CASE(test_zombies_are_killed_as_the_task_at_their_path) {
    ECF_NAME_THIS_TEST();

    Scenario scenario;
    const auto outcome = scenario.run([&](Defs& defs, std::ostream& out) {
        auto s = defs.add_suite("s");
        s->addPersona(ecf::PersonaAttr::create(alice));
        scenario.commands_of(*s);
        auto q = defs.add_suite("q");
        scenario.commands_of(*q);

        ZombieCtrl zombies;
        auto zombie_of = [&](const task_ptr& task, const std::string& rid) {
            task->init(rid);
            task->set_state(NState::ACTIVE);
            zombies.add_user_zombies(std::vector<Submittable*>{task.get()}, "test");
        };
        auto kill_at = [&](const std::string& path) {
            const auto node = defs.findAbsNode(path);
            try {
                zombies.killCli(path, node ? node->isSubmittable() : nullptr);
            }
            catch (const std::exception& e) {
                out << path << " no kill: " << e.what() << "\n";
            }
        };

        zombie_of(add_task(*s, "survives"), "201");
        kill_at("/s/survives");

        // Replaced by a task under another Persona (as a forced --replace does)
        auto replaced = add_task(*s, "replaced");
        zombie_of(replaced, "202");
        defs.deleteChild(replaced.get());
        add_task(*s, "replaced", bob)->addVariable(Variable("OUT", "replacement"));
        kill_at("/s/replaced");

        // Deleted and recreated at the same path, without the Persona it held
        auto recreated = add_task(*s, "recreated", bob);
        zombie_of(recreated, "203");
        defs.deleteChild(recreated.get());
        add_task(*s, "recreated");
        kill_at("/s/recreated");

        // No longer exists
        auto gone = add_task(*s, "gone");
        zombie_of(gone, "204");
        defs.deleteChild(gone.get());
        kill_at("/s/gone");

        // No effective Persona
        zombie_of(add_task(*q, "unowned"), "205");
        kill_at("/q/unowned");
    });

    BOOST_CHECK_EQUAL(scenario.user_of("survives", "kill"), alice);
    BOOST_CHECK_EQUAL(scenario.user_of("replacement", "kill"), bob);
    BOOST_CHECK_EQUAL(scenario.user_of("replaced", "kill"), "(none)");
    BOOST_CHECK_EQUAL(scenario.user_of("recreated", "kill"), alice);
    BOOST_CHECK_EQUAL(scenario.user_of("gone", "kill"), "(none)");
    BOOST_CHECK_EQUAL(scenario.user_of("unowned", "kill"), server_account);
    BOOST_CHECK_MESSAGE(outcome.find("/s/gone no kill: ") != std::string::npos, outcome);
    std::istringstream lines(outcome);
    std::string line;
    int count = 0;
    while (std::getline(lines, line)) {
        ++count;
    }
    BOOST_CHECK_MESSAGE(count == 1, outcome);
}

///
/// @brief A zombie of an alias, on the automatic path (a child command of the alias with the wrong password, under a
///        zombie attribute that kills), is killed as the Persona of the task of the alias (R-EXE-0540).
///
BOOST_AUTO_TEST_CASE(test_zombie_of_an_alias_killed_on_the_automatic_path) {
    ECF_NAME_THIS_TEST();

    Scenario scenario;
    const auto outcome = scenario.run([&](Defs& defs, std::ostream& out) {
        auto s = defs.add_suite("s");
        s->addPersona(ecf::PersonaAttr::create(alice));
        scenario.commands_of(*s);
        auto task  = add_task(*s, "t", bob);
        auto alias = task->add_alias_only();
        alias->add_alias_variable("OUT", "alias_zombie");
        alias->addZombie(ZombieAttr(ecf::Child::ECF, {}, ecf::ZombieCtrlAction::KILL));
        alias->init("301");
        alias->set_state(NState::ACTIVE);

        ZombieCtrl zombies;
        InitCmd child(alias->absNodePath(), "not-the-password", "302", 1);
        std::string action;
        STC_Cmd_ptr reply;
        zombies.handle_zombie(alias.get(), &child, action, reply);
        out << action << "\n";
    });
    BOOST_CHECK_MESSAGE(outcome.find("kill") != std::string::npos, outcome);
    BOOST_CHECK_EQUAL(scenario.user_of("alias_zombie", "kill"), bob);
}

///
/// @brief An idle task moved under another Persona runs its next job as the new one (D12, D27).
///
BOOST_AUTO_TEST_CASE(test_moved_task_runs_as_its_new_persona) {
    ECF_NAME_THIS_TEST();

    Scenario scenario;
    const auto outcome = scenario.run([&](Defs& defs, std::ostream& out) {
        auto s = defs.add_suite("s");
        s->addPersona(ecf::PersonaAttr::create(alice));
        scenario.commands_of(*s);
        auto r = defs.add_suite("r");
        r->addPersona(ecf::PersonaAttr::create(bob));
        scenario.commands_of(*r);

        auto task = add_task(*s, "moved");
        defs.deleteChild(task.get()); // as --plug moves an idle task: removed from its parent, added to another
        r->addChild(task);
        JobsParam jobs(60, true, true);
        if (!task->submitJob(jobs)) {
            out << "refused: " << task->abortedReason() << "\n";
        }
    });
    BOOST_CHECK_EQUAL(outcome, "");
    BOOST_CHECK_EQUAL(scenario.user_of("moved", "job"), bob);
}

///
/// @brief The superuser, the server account and an unknown account are refused: the job aborts with the reason, the
///        kill and the status of an active task are refused with it, and nothing runs (R-EXE-0590, R-EXE-0600,
///        R-EXE-0610, R-EXE-0700).
///
BOOST_AUTO_TEST_CASE(test_refused_accounts_run_nothing) {
    ECF_NAME_THIS_TEST();

    Scenario scenario;
    const std::vector<std::pair<std::string, std::string>> accounts{
        {"root", "superuser"}, {server_account, "server account"}, {"ecfnosuchaccount1958", "unknown"}};
    const auto outcome = scenario.run([&](Defs& defs, std::ostream& out) {
        auto s = defs.add_suite("s");
        scenario.commands_of(*s);
        int i = 0;
        for (const auto& [account, reason] : accounts) {
            const std::string name = "refused" + std::to_string(++i);
            auto job               = add_task(*s, name + "_job", account);
            JobsParam jobs(60, true, true);
            const bool ran = job->submitJob(jobs);
            // One line per job: its path, whether it ran, its state, its flag, then its abort reason
            out << "JOB " << job->absNodePath() << " " << (ran ? "ran" : "refused") << " "
                << NState::toString(job->state()) << " " << job->get_flag().is_set(ecf::Flag::JOBCMD_FAILED) << " "
                << job->abortedReason() << "\n";
            auto active = add_task(*s, name + "_active", account);
            active->init(std::to_string(400 + i));
            active->set_state(NState::ACTIVE);
            kill_and_status(*active, out);
        }
    });

    int i = 0;
    for (const auto& [account, reason] : accounts) {
        const std::string name = "refused" + std::to_string(++i);
        BOOST_TEST_CONTEXT(account) {
            for (const auto& [out, kind] : std::initializer_list<std::pair<std::string, std::string>>{
                     {name + "_job", "job"}, {name + "_active", "kill"}, {name + "_active", "status"}}) {
                BOOST_CHECK_EQUAL(scenario.user_of(out, kind), "(none)");
            }
            // The line of this job: refused, aborted, flagged, with the account and the reason in its abort reason
            const std::string prefix = "JOB /s/" + name + "_job ";
            std::string job_line;
            std::istringstream lines(outcome);
            for (std::string line; std::getline(lines, line);) {
                if (line.rfind(prefix, 0) == 0) {
                    job_line = line.substr(prefix.size());
                }
            }
            BOOST_CHECK_MESSAGE(job_line.rfind("refused aborted 1 ", 0) == 0, job_line);
            BOOST_CHECK_MESSAGE(job_line.find("Persona " + account + ": ") != std::string::npos, job_line);
            BOOST_CHECK_MESSAGE(job_line.find(reason) != std::string::npos, job_line);
            BOOST_CHECK_MESSAGE(outcome.find("/s/" + name + "_active kill refused") != std::string::npos, outcome);
            BOOST_CHECK_MESSAGE(outcome.find("/s/" + name + "_active status refused") != std::string::npos, outcome);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
