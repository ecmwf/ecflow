// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <initializer_list>

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <chrono>
    #include <optional>
    #include <stdexcept>
    #include <string>
    #include <thread>
    #include <vector>

    #include <boost/test/unit_test.hpp>
    #include <sys/stat.h>

    #include "ecflow/attribute/PersonaAttr.hpp"
    #include "ecflow/client/ClientInvoker.hpp"
    #include "ecflow/node/Defs.hpp"
    #include "ecflow/node/Family.hpp"
    #include "ecflow/node/Suite.hpp"
    #include "ecflow/node/Task.hpp"
    #include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::persona;

namespace {

/// The configuration of a server enabling Personas, and the log of its commands; jobs are generated, and the terminated
/// children collected, every second
const std::string enabling_configuration =
    R"({"version": 1, "ecflow": {"server": {"variables": {"ECF_INTERVAL": 1}, "log": {"commands": {"enabled": true}},)"
    R"( "persona": {"enabled": true}}}})";

/// Waits, with a bound, until a file holds something; returns its content, without a final line break
std::string wait_for_content(const fs::path& path) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
        auto content = read_file(path);
        if (!content.empty()) {
            if (content.back() == '\n') {
                content.pop_back();
            }
            return content;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return "(nothing)";
}

/// Waits, with a bound, until the log of a server holds a text
bool wait_for_log(const LaunchedServer& server, const std::string& text) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
        if (server.log().find(text) != std::string::npos) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

/// A suite whose job, kill and status commands write the user they run as to <shared>/<task>.<kind>
suite_ptr suite_writing_users(Defs& defs, const fs::path& shared, const std::string& name = "s") {
    auto s         = defs.add_suite(name);
    const auto out = shared.string() + "/%TASK%";
    s->addVariable(Variable("ECF_NO_SCRIPT", "1"));
    s->addVariable(Variable("ECF_JOB_CMD", "id -un > " + out + ".job"));
    s->addVariable(Variable("ECF_KILL_CMD", "id -un > " + out + ".kill"));
    s->addVariable(Variable("ECF_STATUS_CMD", "id -un > " + out + ".status"));
    return s;
}

/// Loads the definitions into a server, restarts it and begins the suite s
void load_and_begin(const LaunchedServer& server, const defs_ptr& defs) {
    ClientInvoker client;
    server.configure(client, server_account);
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("s") == 0, client.errorMsg());
}

/// A copy of the server executable, owned by an account, with file capabilities (none when empty) and a mode
struct ServerCopy
{
    ServerCopy(const std::string& account, const std::string& capabilities, mode_t mode)
        : copy(fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_server", account, capabilities) {
        if (::chmod(copy.path().c_str(), mode) != 0) {
            throw std::runtime_error("Unable to set the mode of " + copy.path().string());
        }
    }
    PrivateCopy copy;
};

} // namespace

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Personas)

///
/// @brief A server enabling Personas through its configuration file runs the job, the kill and the status of two tasks
///        as the two test accounts, and logs that Personas are enabled (R-CFG-0370, R-CFG-0500, R-EXE-0530,
///        R-EXE-0540, R-EXE-0560).
///
BOOST_AUTO_TEST_CASE(test_server_runs_commands_as_personas) {
    ECF_NAME_THIS_TEST();

    AccountDirectory shared(server_account, 01777);
    Launch launch;
    launch.configuration = enabling_configuration;
    LaunchedServer server(launch);
    server.require_ready();
    BOOST_CHECK_MESSAGE(server.log().find("Personas are enabled") != std::string::npos, server.log());

    auto defs = Defs::create();
    auto s    = suite_writing_users(*defs, shared.path());
    s->add_task("ta")->addPersona(ecf::PersonaAttr::create(alice));
    s->add_task("tb")->addPersona(ecf::PersonaAttr::create(bob));
    load_and_begin(server, defs);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "ta.job"), alice);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "tb.job"), bob);

    ClientInvoker client;
    server.configure(client, server_account);
    BOOST_CHECK_MESSAGE(client.status(std::vector<std::string>{"/s/ta", "/s/tb"}) == 0, client.errorMsg());
    BOOST_CHECK_MESSAGE(client.kill(std::vector<std::string>{"/s/ta", "/s/tb"}) == 0, client.errorMsg());
    for (const auto& [task, user] :
         std::initializer_list<std::pair<std::string, std::string>>{{"ta", alice}, {"tb", bob}}) {
        BOOST_CHECK_EQUAL(wait_for_content(shared.path() / (task + ".status")), user);
        BOOST_CHECK_EQUAL(wait_for_content(shared.path() / (task + ".kill")), user);
    }
}

///
/// @brief Through a server enabling Personas, ECF_FETCH runs as the Persona of its task, or, without one, as the server
///        account, with no capability and no_new_privs either way; a --file request, outside job generation, runs
///        ECF_SCRIPT_CMD as the Persona too; the next job is then collected by the reaper as usual (R-EXE-1200,
///        R-EXE-1210, R-EXE-0770.1, D26).
///
BOOST_AUTO_TEST_CASE(test_fetch_and_script_commands_run_as_the_persona) {
    ECF_NAME_THIS_TEST();

    AccountDirectory shared(server_account, 01777);
    const auto sh = shared.path().string();
    // Writes, under the name of its task, its account and its capabilities, each renamed once complete
    write_file_of(shared.path() / "fetch.sh",
                  "id -un > " + sh + "/$1.tmp && mv " + sh + "/$1.tmp " + sh +
                      "/$1.user\n"
                      "grep -E '^(Cap|NoNewPrivs)' /proc/self/status > " +
                      sh + "/$1.ctmp && mv " + sh + "/$1.ctmp " + sh + "/$1.caps\necho 'echo fetched'\n",
                  server_account,
                  0644);
    write_file_of(shared.path() / "script.sh",
                  "id -un > " + sh + "/script.tmp && mv " + sh + "/script.tmp " + sh +
                      "/script.user\n"
                      "grep -E '^(Cap|NoNewPrivs)' /proc/self/status > " +
                      sh + "/script.ctmp && mv " + sh + "/script.ctmp " + sh +
                      "/script.caps\necho 'echo from the script command'\n",
                  server_account,
                  0644);

    Launch launch;
    launch.configuration = enabling_configuration;
    LaunchedServer server(launch);
    server.require_ready();

    auto defs = Defs::create();
    auto s    = defs->add_suite("s");
    s->addPersona(ecf::PersonaAttr::create(alice));
    auto fetched = s->add_task("fetched");
    fetched->addVariable(Variable("ECF_FETCH", "sh " + sh + "/fetch.sh fetched; true"));
    fetched->addVariable(Variable("ECF_JOB_CMD", "id -un > " + sh + "/fetched.job"));
    auto scripted = s->add_task("scripted");
    scripted->addVariable(Variable("ECF_SCRIPT_CMD", "sh " + sh + "/script.sh"));
    scripted->addDefStatus(DState::SUSPENDED);      // never submitted: its script is asked for through --file only
    auto plain          = defs->add_suite("plain"); // without a Persona, and no default: the server account
    auto plain_scripted = plain->add_task("plain_scripted");
    plain_scripted->addVariable(Variable("ECF_SCRIPT_CMD", "sh " + sh + "/fetch.sh plain_scripted"));
    plain_scripted->addDefStatus(DState::SUSPENDED);
    auto bare = plain->add_task("bare");
    bare->addVariable(Variable("ECF_FETCH", "sh " + sh + "/fetch.sh bare; true"));
    bare->addVariable(Variable("ECF_JOB_CMD", "id -un > " + sh + "/bare.job"));
    load_and_begin(server, defs);
    ClientInvoker client;
    server.configure(client, server_account);
    BOOST_REQUIRE_MESSAGE(client.begin("plain") == 0, client.errorMsg());

    for (const auto& [task, user] :
         std::initializer_list<std::pair<std::string, std::string>>{{"fetched", alice}, {"bare", server_account}}) {
        BOOST_TEST_CONTEXT(task) {
            BOOST_CHECK_EQUAL(wait_for_content(shared.path() / (task + ".user")), user);
            BOOST_CHECK_EQUAL(wait_for_content(shared.path() / (task + ".job")), user);
            const auto caps = wait_for_content(shared.path() / (task + ".caps"));
            for (const auto* field : {"CapInh", "CapPrm", "CapEff", "CapAmb"}) {
                BOOST_CHECK_MESSAGE(caps.find(std::string(field) + ":\t0000000000000000") != std::string::npos,
                                    field << ":\n"
                                          << caps);
            }
            BOOST_CHECK_MESSAGE(caps.find("NoNewPrivs:\t1") != std::string::npos, caps);
        }
    }

    // --file outside job generation: the script command runs as the Persona, its output returned
    BOOST_REQUIRE_MESSAGE(client.file("/s/scripted", "script") == 0, client.errorMsg());
    BOOST_CHECK_MESSAGE(client.get_string().find("echo from the script command") != std::string::npos,
                        client.get_string());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "script.user"), alice);
    {
        const auto caps = wait_for_content(shared.path() / "script.caps");
        for (const auto* field : {"CapInh", "CapPrm", "CapEff", "CapAmb"}) {
            BOOST_CHECK_MESSAGE(caps.find(std::string(field) + ":\t0000000000000000") != std::string::npos,
                                field << ":\n"
                                      << caps);
        }
        BOOST_CHECK_MESSAGE(caps.find("NoNewPrivs:\t1") != std::string::npos, caps);
    }
    // And as the server account, without a Persona nor a default, with no capability and no_new_privs
    BOOST_REQUIRE_MESSAGE(client.file("/plain/plain_scripted", "script") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "plain_scripted.user"), server_account);
    {
        const auto caps = wait_for_content(shared.path() / "plain_scripted.caps");
        BOOST_CHECK_MESSAGE(caps.find("CapEff:\t0000000000000000") != std::string::npos &&
                                caps.find("CapPrm:\t0000000000000000") != std::string::npos &&
                                caps.find("NoNewPrivs:\t1") != std::string::npos,
                            caps);
    }

    // The next job, collected by the reaper
    auto next = Defs::create();
    auto n    = next->add_suite("n");
    n->addPersona(ecf::PersonaAttr::create(bob));
    n->addVariable(Variable("ECF_NO_SCRIPT", "1"));
    n->addVariable(Variable("ECF_JOB_CMD", "id -un > " + sh + "/next.job"));
    n->add_task("next");
    BOOST_REQUIRE_MESSAGE(client.load(next) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("n") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "next.job"), bob);
    BOOST_CHECK_MESSAGE(wait_for_log(server, "path(/n/next) status(0)"), server.log());
}

///
/// @brief With a default Persona, the job, kill and status of a task without a Persona, and its ECF_FETCH, run as the
///        default; a task with a Persona runs as it; a task whose Persona is an unknown account is refused, never run
///        as the default, its fetch never run; --persona read and --stats tell them apart (R-EXE-1180, R-EXE-1190,
///        R-EXE-1200, R-EXE-1220, R-CMD-1230, R-CFG-1170).
///
BOOST_AUTO_TEST_CASE(test_default_persona_runs_the_commands_without_a_persona) {
    ECF_NAME_THIS_TEST();

    AccountDirectory shared(server_account, 01777);
    const auto sh = shared.path().string();
    write_file_of(shared.path() / "fetch.sh",
                  "id -un > " + sh + "/$1.tmp && mv " + sh + "/$1.tmp " + sh +
                      "/$1.fetch\n"
                      "grep -E '^(Cap|NoNewPrivs)' /proc/self/status > " +
                      sh + "/$1.ctmp && mv " + sh + "/$1.ctmp " + sh + "/$1.caps\necho 'echo fetched'\n",
                  server_account,
                  0644);

    Launch launch;
    launch.configuration =
        R"({"version": 1, "ecflow": {"server": {"variables": {"ECF_INTERVAL": 1}, "log": {"commands": {"enabled": true}},)"
        R"( "persona": {"enabled": true, "default": ")" +
        default_account + R"("}}}})";
    LaunchedServer server(launch);
    server.require_ready();
    BOOST_CHECK_MESSAGE(server.log().find("as the default Persona " + default_account) != std::string::npos,
                        server.log());

    auto defs = Defs::create();
    auto s    = suite_writing_users(*defs, shared.path());
    s->add_task("none");
    s->add_task("own")->addPersona(ecf::PersonaAttr::create(alice));
    s->add_task("unknown")->addPersona(ecf::PersonaAttr::create("ecfnosuchaccount1958"));
    auto f       = defs->add_suite("f"); // with a script, fetched: ECF_NO_SCRIPT is not set
    auto fetched = f->add_task("fetched");
    fetched->addVariable(Variable("ECF_FETCH", "sh " + sh + "/fetch.sh fetched; true"));
    fetched->addVariable(Variable("ECF_JOB_CMD", "id -un > " + sh + "/fetched.job"));
    auto scripted = f->add_task("scripted");
    scripted->addVariable(Variable("ECF_SCRIPT_CMD", "sh " + sh + "/fetch.sh scripted"));
    scripted->addVariable(Variable("ECF_JOB_CMD", "id -un > " + sh + "/scripted.job"));
    // An unknown Persona: its fetch is refused, never run as the default, and no job is created
    auto refused = f->add_task("refused");
    refused->addPersona(ecf::PersonaAttr::create("ecfnosuchaccount1958"));
    refused->addVariable(Variable("ECF_FETCH", "sh " + sh + "/fetch.sh refused; true"));
    refused->addVariable(Variable("ECF_JOB_CMD", "id -un > " + sh + "/refused.job"));
    load_and_begin(server, defs);
    {
        ClientInvoker begin;
        server.configure(begin, server_account);
        BOOST_REQUIRE_MESSAGE(begin.begin("f") == 0, begin.errorMsg());
    }

    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "none.job"), default_account);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "own.job"), alice);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "fetched.fetch"), default_account);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "fetched.job"), default_account);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "scripted.fetch"), default_account);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "scripted.job"), default_account);
    for (const auto* task : {"fetched", "scripted"}) {
        const auto caps = wait_for_content(shared.path() / (std::string(task) + ".caps"));
        BOOST_CHECK_MESSAGE(caps.find("CapEff:\t0000000000000000") != std::string::npos &&
                                caps.find("CapPrm:\t0000000000000000") != std::string::npos &&
                                caps.find("NoNewPrivs:\t1") != std::string::npos,
                            task << ":\n"
                                 << caps);
    }
    BOOST_CHECK_MESSAGE(wait_for_log(server, "ECF_FETCH of /f/refused as Persona ecfnosuchaccount1958"), server.log());
    BOOST_CHECK(!fs::exists(shared.path() / "refused.fetch"));
    BOOST_CHECK(!fs::exists(shared.path() / "refused.job"));
    BOOST_CHECK_MESSAGE(wait_for_log(server, "/s/unknown as Persona ecfnosuchaccount1958"), server.log());
    BOOST_CHECK(!fs::exists(shared.path() / "unknown.job"));

    ClientInvoker client;
    server.configure(client, server_account);
    BOOST_CHECK_MESSAGE(client.status("/s/none") == 0, client.errorMsg());
    BOOST_CHECK_MESSAGE(client.kill("/s/none") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "none.status"), default_account);
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "none.kill"), default_account);

    // The definitions hold no Persona for /s/none; the statistics name the default
    BOOST_REQUIRE_MESSAGE(client.persona("read", "/s/none") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(client.server_reply().get_string(), "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");
    BOOST_REQUIRE_MESSAGE(client.stats() == 0, client.errorMsg());
    BOOST_CHECK_MESSAGE(client.server_reply().get_string().find(default_account) != std::string::npos,
                        client.server_reply().get_string());
}

///
/// @brief A real server refuses to start, with its reason on its standard error and a non-zero exit status, for each
///        default Persona it cannot use: set while Personas are disabled, without the syntax of a Persona, an unknown
///        account, root, the server account, an account in the group of the server account (R-CFG-1120, R-CFG-1130,
///        R-CFG-1140, R-CFG-1150, R-CFG-1160).
///
BOOST_AUTO_TEST_CASE(test_server_refused_for_each_default_persona) {
    ECF_NAME_THIS_TEST();

    auto configuration = [](const std::string& persona) {
        return R"({"version": 1, "ecflow": {"server": {"variables": {}, "persona": )" + persona + "}}}";
    };
    struct Case
    {
        std::string name;
        std::string persona; ///< The persona block of the configuration
        std::string reason;
    };
    const std::vector<Case> cases{
        {"disabled", R"({"enabled": false, "default": ")" + default_account + R"("})", "while Personas are disabled"},
        {"no syntax", R"({"enabled": true, "default": "-dash"})", "Invalid Persona"},
        {"unknown", R"({"enabled": true, "default": "ecfnosuchaccount1958"})", "unknown account"},
        {"root", R"({"enabled": true, "default": "root"})", "superuser"},
        {"server account", R"({"enabled": true, "default": ")" + server_account + R"("})", "server account"},
        {"shared group",
         R"({"enabled": true, "default": ")" + sharing_account + R"("})",
         "of the server, through which"},
    };
    for (const auto& c : cases) {
        BOOST_TEST_CONTEXT(c.name) {
            Launch launch;
            launch.configuration = configuration(c.persona);
            LaunchedServer server(launch);
            const auto status = server.wait_for_exit();
            BOOST_REQUIRE_MESSAGE(status.has_value(), "the server did not exit; output:\n" << server.output());
            BOOST_CHECK_NE(*status, 0);
            // On the standard error, not only somewhere in the output
            BOOST_CHECK_MESSAGE(server.error_output().find(c.reason) != std::string::npos,
                                "standard error:\n"
                                    << server.error_output() << "\nstandard output:\n"
                                    << server.output());
            BOOST_CHECK_MESSAGE(server.error_output().find("/ecflow/server/persona/default") != std::string::npos ||
                                    server.error_output().find("The default Persona cannot be used") !=
                                        std::string::npos,
                                server.error_output());
        }
    }
}

///
/// @brief A private copy of the server, executable by the server account only, with CAP_SETUID and CAP_SETGID permitted
///        only, starts with Personas enabled (R-CFG-0420).
///
BOOST_AUTO_TEST_CASE(test_private_executable_with_permitted_capabilities_starts) {
    ECF_NAME_THIS_TEST();

    ServerCopy copy(server_account, "cap_setuid,cap_setgid=p", 0700);
    Launch launch;
    launch.configuration = enabling_configuration;
    launch.setid         = false;
    launch.executable    = copy.copy.path();
    LaunchedServer server(launch);
    server.require_ready();
    BOOST_CHECK_MESSAGE(server.log().find("Personas are enabled") != std::string::npos, server.log());

    // It runs a command as its Persona, and one without a Persona as the server account; each with its account in all
    // four user ids, no capability in any set, and no_new_privs (R-EXE-0530, R-EXE-0620 to R-EXE-0640, R-EXE-0750 to
    // R-EXE-0770)
    AccountDirectory shared(server_account, 01777);
    auto defs = Defs::create();
    auto s    = defs->add_suite("s");
    s->addVariable(Variable("ECF_NO_SCRIPT", "1"));
    // Written whole, then renamed: the observation is complete once it exists
    s->addVariable(Variable("ECF_JOB_CMD",
                            "cat /proc/self/status > " + shared.path().string() + "/%TASK%.tmp && mv " +
                                shared.path().string() + "/%TASK%.tmp " + shared.path().string() + "/%TASK%.status"));
    s->add_task("with")->addPersona(ecf::PersonaAttr::create(alice));
    s->add_task("without");
    load_and_begin(server, defs);
    for (const auto& [task, account] :
         std::initializer_list<std::pair<std::string, std::string>>{{"with", alice}, {"without", server_account}}) {
        BOOST_TEST_CONTEXT(task) {
            const auto observed = wait_for_content(shared.path() / (task + ".status"));
            BOOST_REQUIRE(observed != "(nothing)");
            const auto status = ProcessStatus::parse(observed); // the bytes that passed the check
            for (const auto id : status.uids) {
                BOOST_CHECK_EQUAL(id, ids_of(account).first);
            }
            BOOST_CHECK_EQUAL(status.permitted, 0U);
            BOOST_CHECK_EQUAL(status.effective, 0U);
            BOOST_CHECK_EQUAL(status.inheritable, 0U);
            BOOST_CHECK_EQUAL(status.ambient, 0U);
            BOOST_CHECK_EQUAL(status.no_new_privs, 1);
        }
    }
}

///
/// @brief Through the requests of a client to a server enabling Personas: a kill and a status that cannot run as their
///        Persona return the reason to the client (R-EXE-0740); an idle task moved by --plug runs its next job as its
///        new Persona; after a forced --replace, the zombie of the job is killed as the Persona of the replacement;
///        once its task is deleted, no kill is spawned for a zombie (R-EXE-0540, R-EXE-0550).
///
BOOST_AUTO_TEST_CASE(test_requests_of_clients) {
    ECF_NAME_THIS_TEST();

    AccountDirectory shared(server_account, 01777);
    Launch launch;
    launch.configuration = enabling_configuration;
    LaunchedServer server(launch);
    server.require_ready();

    auto defs = Defs::create();
    auto s    = suite_writing_users(*defs, shared.path(), "s");
    s->addPersona(ecf::PersonaAttr::create(alice));
    for (const auto* task : {"refused", "replaced", "deleted"}) {
        s->add_task(task);
    }
    // The job of replaced reports itself active, as a job does, so that its zombie holds a process id: a zombie without
    // one is killed as the current job of the task at its path, if any (as on the base commit)
    const auto client_executable = fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_client";
    defs->findAbsNode("/s/replaced")
        ->addVariable(Variable("ECF_JOB_CMD",
                               "ECF_HOST=" + server.host() +
                                   " ECF_PORT=%ECF_PORT% ECF_NAME=%ECF_NAME% ECF_PASS=%ECF_PASS% "
                                   "ECF_TRYNO=%ECF_TRYNO% " +
                                   client_executable.string() + " --init=$$ && id -un > " + shared.path().string() +
                                   "/%TASK%.job"));
    suite_writing_users(*defs, shared.path(), "b")->addPersona(ecf::PersonaAttr::create(bob));
    suite_writing_users(*defs, shared.path(), "idle_suite")->add_task("idle"); // never begun: its task stays idle
    ClientInvoker client;
    server.configure(client, server_account);
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("s") == 0, client.errorMsg());
    for (const auto* task : {"refused", "replaced", "deleted"}) {
        BOOST_REQUIRE_EQUAL(wait_for_content(shared.path() / (std::string(task) + ".job")), alice);
    }
    // replaced is active, with its process id
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    bool active         = false;
    while (!active && std::chrono::steady_clock::now() < deadline) {
        BOOST_REQUIRE_MESSAGE(client.sync_local() == 0, client.errorMsg());
        const auto node = client.defs()->findAbsNode("/s/replaced");
        active          = node && node->state() == NState::ACTIVE;
        if (!active) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    BOOST_REQUIRE_MESSAGE(active, "/s/replaced did not become active");

    // A kill and a status refused: the reason reaches the client
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s/refused", "ecfnosuchaccount1958") == 0, client.errorMsg());
    BOOST_CHECK(client.kill("/s/refused") != 0);
    BOOST_CHECK_MESSAGE(client.errorMsg().find("ECF_KILL_CMD of /s/refused as Persona ecfnosuchaccount1958") !=
                            std::string::npos,
                        client.errorMsg());
    BOOST_CHECK_MESSAGE(client.errorMsg().find("unknown account") != std::string::npos, client.errorMsg());
    BOOST_CHECK(client.status("/s/refused") != 0);
    BOOST_CHECK_MESSAGE(client.errorMsg().find("ECF_STATUS_CMD of /s/refused as Persona ecfnosuchaccount1958") !=
                            std::string::npos,
                        client.errorMsg());
    BOOST_CHECK_MESSAGE(client.errorMsg().find("unknown account") != std::string::npos, client.errorMsg());

    // An idle task moved by --plug under the Persona of b runs its next job as bob
    BOOST_REQUIRE_MESSAGE(client.plug("/idle_suite/idle", "/b") == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("b") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "idle.job"), bob);

    // A forced --replace of the submitted task by one under bob: the zombie of its job is killed as bob
    auto replacement = Defs::create();
    suite_writing_users(*replacement, shared.path(), "s")
        ->add_task("replaced")
        ->addPersona(ecf::PersonaAttr::create(bob));
    BOOST_REQUIRE_MESSAGE(client.replace_1("/s/replaced", replacement, true, true) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.zombieKillCli("/s/replaced") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "replaced.kill"), bob);

    // A forced deletion of the submitted task: no task holds the path, and no kill is spawned for its zombie
    BOOST_REQUIRE_MESSAGE(client.delete_nodes({"/s/deleted"}, true) == 0, client.errorMsg());
    BOOST_CHECK(client.zombieKillCli("/s/deleted") != 0);
    BOOST_CHECK_MESSAGE(client.errorMsg().find("no corresponding task") != std::string::npos, client.errorMsg());
    std::this_thread::sleep_for(std::chrono::seconds(2));
    BOOST_CHECK(!fs::exists(shared.path() / "deleted.kill"));
}

///
/// @brief A real server enabling Personas is refused for each check it can reach, with its reason on the standard error
///        and a non-zero exit status: as root (R-CFG-0400), without the capabilities (R-CFG-0410), an executable with
///        file capabilities that others can execute (R-CFG-0430), with the set-user-ID bit (R-CFG-0440), owned by
///        another account (R-CFG-0450) (R-CFG-0480, R-CFG-0490).
///
BOOST_AUTO_TEST_CASE(test_server_refused_for_each_check) {
    ECF_NAME_THIS_TEST();

    struct Case
    {
        std::string name;
        std::string account;
        bool setid;
        std::string owner; ///< The owner of a copy of the server; the executable of the build when empty
        std::string capabilities;
        mode_t mode;
        std::string reason;
    };
    const std::vector<Case> cases{
        {"as root", "root", false, "", "", 0, "real user id is 0"},
        {"no capabilities", server_account, false, "", "", 0, "not both in the permitted capability set"},
        {"executable by others",
         server_account,
         false,
         server_account,
         "cap_setuid,cap_setgid=p",
         0755,
         "can be executed by other accounts"},
        {"set-user-ID", server_account, false, server_account, "cap_setuid,cap_setgid=p", 04700, "set-user-ID"},
        {"foreign owner", server_account, true, bob, "", 0755, "belongs to another account"},
    };
    for (const auto& c : cases) {
        BOOST_TEST_CONTEXT(c.name) {
            std::optional<ServerCopy> copy;
            Launch launch;
            launch.configuration = enabling_configuration;
            launch.account       = c.account;
            launch.setid         = c.setid;
            if (!c.owner.empty()) {
                copy.emplace(c.owner, c.capabilities, c.mode);
                launch.executable = copy->copy.path();
            }
            LaunchedServer server(launch);
            const auto status = server.wait_for_exit();
            BOOST_REQUIRE_MESSAGE(status.has_value(), "the server did not exit; output:\n" << server.output());
            BOOST_CHECK_NE(*status, 0);
            BOOST_CHECK_MESSAGE(server.output().find(c.reason) != std::string::npos, server.output());
            BOOST_CHECK_MESSAGE(server.output().find("Personas are enabled") != std::string::npos, server.output());
        }
    }
}

///
/// @brief A server enabling Personas restarted from a checkpoint restores every Persona, and runs the next job as its
///        Persona (R-MOD-0100, R-EXE-0530).
///
BOOST_AUTO_TEST_CASE(test_restart_from_a_checkpoint_keeps_the_personas) {
    ECF_NAME_THIS_TEST();

    AccountDirectory shared(server_account, 01777);
    AccountDirectory saved(server_account);
    {
        Launch launch;
        launch.configuration = enabling_configuration;
        LaunchedServer first(launch);
        first.require_ready();
        auto defs = Defs::create();
        auto s    = suite_writing_users(*defs, shared.path());
        s->add_task("restored")->addPersona(ecf::PersonaAttr::create(bob));
        s->addPersona(ecf::PersonaAttr::create(alice));
        ClientInvoker client;
        first.configure(client, server_account);
        BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());
        BOOST_REQUIRE_MESSAGE(client.checkPtDefs() == 0, client.errorMsg());
        const auto checkpoint = first.home() / (first.host() + "." + first.port() + ".ecf.check");
        BOOST_REQUIRE_MESSAGE(fs::exists(checkpoint), checkpoint);
        fs::copy_file(checkpoint, saved.path() / "saved.check");
    }

    Launch launch;
    launch.configuration = enabling_configuration;
    launch.checkpoint    = saved.path() / "saved.check";
    LaunchedServer second(launch);
    second.require_ready();
    ClientInvoker client;
    second.configure(client, server_account);
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    const auto restored = client.defs();
    BOOST_REQUIRE(restored);
    const auto suite = restored->findSuite("s");
    BOOST_REQUIRE(suite);
    BOOST_REQUIRE(suite->get_persona());
    BOOST_CHECK_EQUAL(suite->get_persona()->user(), alice);
    const auto task = restored->findAbsNode("/s/restored");
    BOOST_REQUIRE(task && task->get_persona());
    BOOST_CHECK_EQUAL(task->get_persona()->user(), bob);

    BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("s") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(wait_for_content(shared.path() / "restored.job"), bob);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
