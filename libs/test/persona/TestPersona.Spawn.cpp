// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <algorithm>
    #include <csignal>
    #include <grp.h>
    #include <map>
    #include <optional>
    #include <pwd.h>
    #include <sstream>
    #include <string>
    #include <vector>

    #include <boost/test/unit_test.hpp>
    #include <sys/wait.h>

    #include "ecflow/core/os/AccountDatabase.hpp"
    #include "ecflow/core/os/PersonaEligibility.hpp"
    #include "ecflow/core/os/Spawn.hpp"
    #include "ecflow/node/System.hpp"
    #include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::persona;

namespace {

///
/// @brief The command observing its own process: status, environment, working directory, descriptors, and the standard
///        streams, each written to `<prefix>.<name>`, then `<prefix>.done`.
///
/// @details The descriptors and the standard streams are observed first, with builtins only, into variables: the shell
///          (dash) applies the redirection of a command to its own descriptors while the command runs, and the pipe of
///          a command substitution takes the lowest free descriptor, a closed standard one included. The standard
///          streams are written as `0:null 1:closed 2:other ` (other: neither /dev/null nor closed).
///
std::string observing_command(const fs::path& prefix) {
    const std::string p = prefix.string();
    return "s=; for d in 0 1 2; do if [ -e /dev/fd/$d ]; then if [ /dev/fd/$d -ef /dev/null ]; then s=\"$s$d:null \"; "
           "else s=\"$s$d:other \"; fi; else s=\"$s$d:closed \"; fi; done; "
           "f=; for e in /proc/$$/fd/*; do f=\"$f ${e##*/}\"; done; "
           "printf '%s' \"$s\" > '" +
           p + ".std'; printf '%s' \"$f\" > '" + p + ".fd'; cat /proc/$$/status > '" + p + ".status'; env > '" + p +
           ".env'; pwd -P > '" + p + ".cwd'; touch '" + p + ".done'";
}

/// Waits until a file exists, for at most 30 seconds; true when it does
bool wait_for_file(const fs::path& path) {
    for (int i = 0; i < 3000; ++i) {
        if (fs::exists(path)) {
            return true;
        }
        ::usleep(10000);
    }
    return false;
}

/// Returns the line of a field of /proc/<pid>/status, e.g. "SigBlk:\t0000000000010000"
std::string status_line(const std::string& status, const std::string& field) {
    std::istringstream lines(status);
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind(field + ":", 0) == 0) {
            return line;
        }
    }
    return "(no " + field + ")";
}

/// Returns the variables of an environment listing, but those named
std::vector<std::string> variables_without(const std::string& listing, const std::vector<std::string>& names) {
    std::vector<std::string> variables;
    std::istringstream lines(listing);
    for (std::string line; std::getline(lines, line);) {
        const auto name = line.substr(0, line.find('='));
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            variables.push_back(line);
        }
    }
    std::sort(variables.begin(), variables.end());
    return variables;
}

/// Returns the value of a variable in an environment listing
std::string variable(const std::string& listing, const std::string& name) {
    std::istringstream lines(listing);
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind(name + "=", 0) == 0) {
            return line.substr(name.size() + 1);
        }
    }
    return "(unset)";
}

/// The observations of one command
struct Observed
{
    std::string status;
    std::string env;
    std::string cwd;
    std::string fd;
    std::string std;
};

Observed observed(const fs::path& prefix) {
    auto part = [&](const std::string& name) { return read_file(prefix.string() + "." + name); };
    return Observed{part("status"), part("env"), part("cwd"), part("fd"), part("std")};
}

/// The accounts under which the commands run: alice, bob, and none (the server account, without a Persona)
const std::vector<std::string> runs{alice, bob, ""};

} // namespace

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Spawn)

///
/// @brief A command spawned as each test account, and without a Persona, by a process holding CAP_SETUID and CAP_SETGID
///        as the server does, takes exactly the ids and groups of its account irreversibly, holds no capability, runs
///        with no_new_privs and the environment of its account, and keeps the working directory, descriptors, standard
///        streams, signal mask and signal dispositions of a command spawned as today (R-EXE-0570, R-EXE-0620,
///        R-EXE-0630, R-EXE-0640, R-EXE-0650, R-EXE-0660, R-EXE-0670, R-EXE-0680, R-EXE-0750, R-EXE-0760, R-EXE-0770).
///
BOOST_AUTO_TEST_CASE(test_commands_take_the_identity_of_their_account) {
    ECF_NAME_THIS_TEST();

    // Written by the commands of every account
    AccountDirectory shared(server_account, 01777);
    InProcess harness;
    const int status = harness.run([&](const fs::path&) {
        // The state of the server: SIGCHLD blocked and caught (by System), SIGPIPE ignored
        ::signal(SIGPIPE, SIG_IGN);
        auto* system = ecf::System::instance();

        std::string error;
        if (!system->spawn(
                ecf::System::ECF_JOB_CMD, observing_command(shared.path() / "today"), "today", {}, "/today", error)) {
            throw std::runtime_error("System::spawn failed: " + error);
        }

        const ecf::os::SystemAccountDatabase db;
        const ecf::os::PersonaEligibility eligibility(db, ::getuid());
        std::ostringstream outcomes;
        for (const auto& account : runs) {
            const std::string tag = account.empty() ? "none" : account;
            ecf::os::ChildPlan plan;
            plan.command = observing_command(shared.path() / tag);
            if (account.empty()) {
                for (char** entry = environ; entry && *entry; ++entry) {
                    plan.environment.emplace_back(*entry);
                }
            }
            else {
                const auto resolved = eligibility.check(account);
                if (!resolved.ok()) {
                    throw std::runtime_error(account + ": " + resolved.reason());
                }
                plan.identity    = resolved.value();
                plan.environment = ecf::os::persona_environment(resolved.value(), environ);
            }
            const auto spawned = ecf::os::spawn(plan);
            if (spawned.error) {
                outcomes << tag << " " << spawned.error->message() << "\n";
            }
            int child_status = 0;
            pid_t collected  = -1;
            while ((collected = ::waitpid(spawned.pid, &child_status, 0)) < 0 && errno == EINTR) {}
            if (collected != spawned.pid) {
                throw std::runtime_error("could not collect the child " + std::to_string(spawned.pid));
            }
            outcomes << tag << " exit " << (WIFEXITED(child_status) ? WEXITSTATUS(child_status) : -1) << "\n";
        }
        std::ofstream(shared.path() / "outcomes") << outcomes.str();
        return wait_for_file(shared.path() / "today.done") ? 0 : 3;
    });
    BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << harness.observation("harness.error"));
    BOOST_CHECK_EQUAL(read_file(shared.path() / "outcomes"), "alice exit 0\nbob exit 0\nnone exit 0\n");

    const auto today = observed(shared.path() / "today");
    BOOST_REQUIRE_MESSAGE(!today.status.empty(), "no observation of the command spawned as today");
    const auto [server_uid, server_gid] = ids_of(server_account);

    for (const auto& account : runs) {
        const std::string tag = account.empty() ? "none" : account;
        BOOST_TEST_CONTEXT(tag) {
            BOOST_REQUIRE(fs::exists(shared.path() / (tag + ".done")));
            const auto now     = observed(shared.path() / tag);
            const auto process = ProcessStatus::parse(now.status);

            // Ids and groups: exactly those of the account, in all of real, effective, saved and file system ids
            const auto [uid, gid] = account.empty() ? std::pair{server_uid, server_gid} : ids_of(account);
            for (int i = 0; i < 4; ++i) {
                BOOST_CHECK_EQUAL(process.uids.at(i), uid);
                BOOST_CHECK_EQUAL(process.gids.at(i), gid);
            }
            std::vector<unsigned long> groups = process.groups;
            std::sort(groups.begin(), groups.end());
            std::vector<unsigned long> expected_groups;
            if (account.empty()) {
                // Without a Persona, the groups of the server are kept, as today
                expected_groups = ProcessStatus::parse(today.status).groups;
            }
            else {
                expected_groups = {gid};
                if (account == alice) {
                    expected_groups.push_back(::getgrnam(supplementary_group.c_str())->gr_gid);
                    expected_groups.push_back(::getgrnam(low_group.c_str())->gr_gid); // below her own group
                }
            }
            std::sort(expected_groups.begin(), expected_groups.end());
            BOOST_CHECK(groups == expected_groups);

            // No capability left, no_new_privs set
            BOOST_CHECK_EQUAL(process.effective, 0U);
            BOOST_CHECK_EQUAL(process.permitted, 0U);
            BOOST_CHECK_EQUAL(process.inheritable, 0U);
            BOOST_CHECK_EQUAL(process.ambient, 0U);
            BOOST_CHECK_EQUAL(process.no_new_privs, 1);

            // As today: working directory, descriptors, standard streams, signal mask and dispositions
            BOOST_CHECK_EQUAL(now.cwd, today.cwd);
            BOOST_CHECK_EQUAL(now.fd, today.fd);
            BOOST_CHECK_EQUAL(now.std, "0:null 1:null 2:null ");
            BOOST_CHECK_EQUAL(now.std, today.std);
            for (const auto* field : {"SigBlk", "SigIgn", "SigCgt"}) {
                BOOST_CHECK_EQUAL(status_line(now.status, field), status_line(today.status, field));
            }

            // The environment: that of today, with HOME, USER, LOGNAME and SHELL of the account
            const std::vector<std::string> replaced{"HOME", "USER", "LOGNAME", "SHELL"};
            BOOST_CHECK(variables_without(now.env, replaced) == variables_without(today.env, replaced));
            if (account.empty()) {
                for (const auto& name : replaced) {
                    BOOST_CHECK_EQUAL(variable(now.env, name), variable(today.env, name));
                }
            }
            else {
                const passwd* entry = ::getpwnam(account.c_str());
                BOOST_REQUIRE(entry);
                BOOST_CHECK_EQUAL(variable(now.env, "HOME"), std::string(entry->pw_dir));
                BOOST_CHECK_EQUAL(variable(now.env, "USER"), account);
                BOOST_CHECK_EQUAL(variable(now.env, "LOGNAME"), account);
                BOOST_CHECK_EQUAL(variable(now.env, "SHELL"), std::string(entry->pw_shell));
            }
        }
    }
}

///
/// @brief When the server lacks one of its standard descriptors, a command run as a Persona, and one run without a
///        Persona, receive the same standard streams and descriptors as the same command spawned by System::spawn as
///        today (R-EXE-0670).
///
BOOST_AUTO_TEST_CASE(test_standard_streams_as_today_when_the_server_lacks_one) {
    ECF_NAME_THIS_TEST();

    for (int lacking = 0; lacking <= 2; ++lacking) {
        BOOST_TEST_CONTEXT("The server lacks descriptor " << lacking) {
            AccountDirectory shared(server_account, 01777);
            InProcess harness;
            const int status = harness.run([&](const fs::path&) {
                ::close(lacking); // in the child of the harness only
                std::string error;
                if (!ecf::System::instance()->spawn(ecf::System::ECF_JOB_CMD,
                                                    observing_command(shared.path() / "today"),
                                                    "today",
                                                    {},
                                                    "/today",
                                                    error)) {
                    throw std::runtime_error("System::spawn failed: " + error);
                }
                const ecf::os::SystemAccountDatabase db;
                const auto resolved = ecf::os::PersonaEligibility(db, ::getuid()).check(alice);
                if (!resolved.ok()) {
                    throw std::runtime_error(resolved.reason());
                }
                for (const auto* tag : {"alice", "none"}) {
                    ecf::os::ChildPlan plan;
                    plan.command = observing_command(shared.path() / tag);
                    if (std::string(tag) == "alice") {
                        plan.identity    = resolved.value();
                        plan.environment = ecf::os::persona_environment(resolved.value(), environ);
                    }
                    const auto spawned = ecf::os::spawn(plan);
                    if (spawned.error) {
                        throw std::runtime_error(std::string(tag) + ": " + spawned.error->message());
                    }
                    int child_status = 0;
                    pid_t collected  = -1;
                    while ((collected = ::waitpid(spawned.pid, &child_status, 0)) < 0 && errno == EINTR) {}
                    if (collected != spawned.pid) {
                        throw std::runtime_error("could not collect the child " + std::to_string(spawned.pid));
                    }
                }
                return wait_for_file(shared.path() / "today.done") ? 0 : 3;
            });
            BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << harness.observation("harness.error"));

            const auto today = observed(shared.path() / "today");
            BOOST_REQUIRE(!today.std.empty());
            // The pinned behaviour of today (TestSystemDescriptors): lacking 0, 1 and 2 are closed; lacking 1, 2 is
            // closed; lacking 2, none is
            const std::vector<std::string> pinned{
                "0:null 1:closed 2:closed ", "0:null 1:null 2:closed ", "0:null 1:null 2:null "};
            BOOST_CHECK_EQUAL(today.std, pinned.at(lacking));
            for (const auto* tag : {"alice", "none"}) {
                const auto now = observed(shared.path() / tag);
                BOOST_CHECK_MESSAGE(now.std == today.std,
                                    tag << ": streams\n"
                                        << now.std << "instead of\n"
                                        << today.std);
                BOOST_CHECK_MESSAGE(now.fd == today.fd,
                                    tag << ": descriptors\n"
                                        << now.fd << "instead of\n"
                                        << today.fd);
            }
        }
    }
}

///
/// @brief A command run as a Persona cannot take back the server identity: neither directly, nor through a program
///        that would grant it the capabilities to do so, which no_new_privs makes ineffective; the same program run by
///        the account without no_new_privs does take the identity, so that the check can fail (R-EXE-0620,
///        R-EXE-0640).
///
BOOST_AUTO_TEST_CASE(test_server_identity_cannot_be_taken_back) {
    ECF_NAME_THIS_TEST();

    const auto [server_uid, server_gid] = ids_of(server_account);
    const std::string setid_args = "--reuid=" + std::to_string(server_uid) + " --regid=" + std::to_string(server_gid) +
                                   " --clear-groups /usr/bin/id -u";
    const auto setpriv = required_executable("setpriv");
    // A copy of setpriv that alice alone may run, granting her the two capabilities when executed
    PrivateCopy granting(setpriv, alice, "cap_setuid,cap_setgid=ep");

    // The control: without no_new_privs, the copy takes the server identity
    const auto [control_status, control_output] = run_as(alice,
                                                         false,
                                                         granting.path(),
                                                         {"--reuid=" + std::to_string(server_uid),
                                                          "--regid=" + std::to_string(server_gid),
                                                          "--clear-groups",
                                                          "/usr/bin/id",
                                                          "-u"});
    BOOST_REQUIRE_MESSAGE(control_status == 0 && control_output == std::to_string(server_uid) + "\n",
                          "the control failed (" << control_status << "): " << control_output);

    AccountDirectory shared(server_account, 01777);
    InProcess harness;
    const int status = harness.run([&](const fs::path&) {
        const ecf::os::SystemAccountDatabase db;
        const auto resolved = ecf::os::PersonaEligibility(db, ::getuid()).check(alice);
        if (!resolved.ok()) {
            throw std::runtime_error(resolved.reason());
        }
        ecf::os::ChildPlan plan;
        plan.identity    = resolved.value();
        plan.environment = ecf::os::persona_environment(resolved.value(), environ);
        const auto out   = shared.path().string();
        plan.command     = setpriv.string() + " " + setid_args + " > '" + out + "/direct' 2>&1; echo $? >> '" + out +
                       "/direct'; " + granting.path().string() + " " + setid_args + " > '" + out +
                       "/granting' 2>&1; echo $? >> '" + out + "/granting'";
        const auto spawned = ecf::os::spawn(plan);
        if (spawned.error) {
            throw std::runtime_error(spawned.error->message());
        }
        int child_status = 0;
        pid_t collected  = -1;
        while ((collected = ::waitpid(spawned.pid, &child_status, 0)) < 0 && errno == EINTR) {}
        if (collected != spawned.pid) {
            throw std::runtime_error("could not collect the child " + std::to_string(spawned.pid));
        }
        return WIFEXITED(child_status) ? WEXITSTATUS(child_status) : 2;
    });
    BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << harness.observation("harness.error"));

    for (const auto* attempt : {"direct", "granting"}) {
        const auto output = read_file(shared.path() / attempt);
        BOOST_TEST_CONTEXT(attempt << ": " << output) {
            BOOST_REQUIRE(!output.empty());
            // A failure (the last line is a non-zero status), and the server uid never printed
            BOOST_CHECK(output.substr(output.rfind('\n', output.size() - 2) + 1) != "0\n");
            BOOST_CHECK(output.find(std::to_string(server_uid) + "\n") == std::string::npos);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
