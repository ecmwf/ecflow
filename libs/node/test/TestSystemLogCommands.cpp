// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <chrono>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ecflow/core/File.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Signal.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using ecf::test::scaffold::TestLog;

namespace {

///
/// @brief Provides a log, and a System configured to log the spawned commands or not, for the duration of a test.
///
class WithSystemLog {
public:
    ///
    /// @brief Creates the log and configures System.
    ///
    /// @param[in] log_commands Whether System logs the spawned commands
    ///
    explicit WithSystemLog(bool log_commands)
        : directory_(ecf::test::scaffold::MakeDirectory{}.create()),
          log_path_((directory_.path() / "system.log").string()),
          log_(log_path_) {
        System::Configuration configuration;
        configuration.log_commands = log_commands;
        System::instance()->set_configuration(configuration);
        // A failed command is reported to the node of its path, which is looked up in the Defs
        System::instance()->setDefs(defs_);
    }

    WithSystemLog(const WithSystemLog&)            = delete;
    WithSystemLog& operator=(const WithSystemLog&) = delete;

    ~WithSystemLog() { System::destroy(); }

    ///
    /// @brief Returns the EXT records written to the log, without their type and time stamp.
    ///
    /// @return The records, in the order written.
    ///
    std::vector<std::string> ext_records() const {
        Log::instance()->flush_only();
        std::string contents;
        ECF_REQUIREM(File::open(log_path_, contents), {"Could not open the log ", log_path_});

        const std::regex record(R"(^EXT:\[[^\]]+\] (.*)$)");
        std::vector<std::string> records;
        std::istringstream lines(contents);
        for (std::string line; std::getline(lines, line);) {
            if (std::smatch match; std::regex_match(line, match, record)) {
                records.push_back(match[1]);
            }
        }
        return records;
    }

    ///
    /// @brief Returns the whole content of the log.
    ///
    /// @return The content.
    ///
    std::string contents() const {
        Log::instance()->flush_only();
        std::string contents;
        ECF_REQUIREM(File::open(log_path_, contents), {"Could not open the log ", log_path_});
        return contents;
    }

    ///
    /// @brief Returns the Defs given to System, in which a failed command looks up the node of its path.
    ///
    /// @return The Defs.
    ///
    const defs_ptr& defs() const { return defs_; }

private:
    ecf::test::scaffold::Directory directory_;
    std::string log_path_;
    TestLog log_;
    defs_ptr defs_ = Defs::create();
};

///
/// @brief Waits for every child spawned by System to terminate, and handles the terminations.
///
void wait_for_children() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (System::instance()->process() != 0) {
        ECF_REQUIREM(std::chrono::steady_clock::now() < deadline, "The spawned commands did not terminate");
        // Unblocks SIGCHLD while in scope, so that the terminations are caught
        Signal unblock_on_destruction_then_reblock;
        System::instance()->processTerminatedChildren();
    }
}

///
/// @brief Spawns a command, at the path `/s/t`.
///
/// @param[in] cmd_type The kind of command
/// @param[in] cmd The command, spawned and logged as is
/// @param[in] context The context of the command
///
void spawn(System::CmdType cmd_type, const std::string& cmd, const System::Context& context = {}) {
    std::string errorMsg;
    ECF_REQUIREM(System::instance()->spawn(cmd_type, cmd, cmd, context, "/s/t", errorMsg),
                 {"System::spawn() failed: ", errorMsg});
}

///
/// @brief Returns the records, with every pid replaced by `pid(N)`, so that they can be compared.
///
/// @param[in] records The records
/// @return The records without their pids.
///
std::vector<std::string> without_pids(std::vector<std::string> records) {
    const std::regex pid(R"(pid\([0-9]+\))");
    for (auto& record : records) {
        record = std::regex_replace(record, pid, "pid(N)");
    }
    return records;
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_SystemLogCommands)

///
/// @brief Verifies that a job, kill or status command each logs a spawn, a context and an exit record, in this order
///        and with the expected content.
///
ECF_TEST_CASE(test_system_logs_the_records_of_each_kind_of_command) {
    WithSystemLog log(true);
    for (const auto& [cmd_type, name] :
         std::vector<std::pair<System::CmdType, std::string>>{{System::ECF_JOB_CMD, "ECF_JOB_CMD"},
                                                              {System::ECF_KILL_CMD, "ECF_KILL_CMD"},
                                                              {System::ECF_STATUS_CMD, "ECF_STATUS_CMD"}}) {
        ECF_TEST_CONTEXT("Command: " << name) {
            const auto before = log.ext_records().size();
            spawn(cmd_type, "true", {{"QUEUE", "nf"}, {"HOST", "hpc"}});
            wait_for_children();

            const auto records = without_pids(log.ext_records());
            const std::vector<std::string> expected{name + " spawn pid(N) path(/s/t) cmd[ true ]",
                                                    name + R"( context pid(N) path(/s/t) {"QUEUE":"nf","HOST":"hpc"})",
                                                    name + " exit pid(N) path(/s/t) status(0)"};
            ECF_REQUIRE_EQUAL(records.size(), before + expected.size());
            ECF_CHECK_EQUAL_COLLECTIONS(records.begin() + before, records.end(), expected.begin(), expected.end());
        }
    }
}

///
/// @brief Verifies that the three records of a command carry the same process identifier, which is not zero.
///
ECF_TEST_CASE(test_system_logs_the_same_pid_in_the_records_of_a_command) {
    WithSystemLog log(true);
    spawn(System::ECF_JOB_CMD, "true");
    wait_for_children();

    const auto records = log.ext_records();
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    const std::regex pid(R"(pid\(([0-9]+)\))");
    std::smatch first;
    ECF_REQUIRE(std::regex_search(records[0], first, pid));
    ECF_CHECK_NE(first[1].str(), "0");
    for (const auto& record : records) {
        std::smatch match;
        ECF_REQUIRE(std::regex_search(record, match, pid));
        ECF_CHECK_EQUAL(match[1].str(), first[1].str());
    }
}

///
/// @brief Verifies that a command that fails logs its exit status, and that a command killed by a signal logs the
///        signal number.
///
ECF_TEST_CASE(test_system_logs_every_termination) {
    WithSystemLog log(true);
    spawn(System::ECF_JOB_CMD, "exit 3");
    wait_for_children();
    spawn(System::ECF_JOB_CMD, "kill -9 $$");
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 6U);
    ECF_CHECK_EQUAL(records[2], "ECF_JOB_CMD exit pid(N) path(/s/t) status(3)");
    ECF_CHECK_EQUAL(records[5], "ECF_JOB_CMD signal pid(N) path(/s/t) signal(9)");
}

///
/// @brief Verifies that no record is written for successful and failed commands when the log of commands is disabled.
///
ECF_TEST_CASE(test_system_logs_no_record_when_disabled) {
    WithSystemLog log(false);
    spawn(System::ECF_JOB_CMD, "true", {{"QUEUE", "nf"}});
    spawn(System::ECF_JOB_CMD, "exit 3");
    wait_for_children();

    ECF_CHECK(log.ext_records().empty());
}

///
/// @brief Verifies that line breaks in a command or in a context value are escaped, so that each record stays on one
///        line.
///
ECF_TEST_CASE(test_system_logs_each_record_on_one_line) {
    WithSystemLog log(true);
    spawn(System::ECF_STATUS_CMD, "true\ntrue", {{"SCRIPT", "a\nb\r"}});
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[0], R"(ECF_STATUS_CMD spawn pid(N) path(/s/t) cmd[ true\ntrue ])");
    ECF_CHECK_EQUAL(records[1], R"(ECF_STATUS_CMD context pid(N) path(/s/t) {"SCRIPT":"a\nb\r"})");
}

///
/// @brief Verifies that the log holds the command given for logging instead of the one run, with the credentials
///        written literally masked as well.
///
ECF_TEST_CASE(test_system_logs_the_command_to_log_with_the_fixed_rules) {
    WithSystemLog log(true);
    // The caller masks the substituted credentials; System masks those written literally
    std::string errorMsg;
    ECF_REQUIRE(System::instance()->spawn(System::ECF_JOB_CMD,
                                          "true abc123 --password literal",
                                          "true *** --password literal",
                                          {{"API_TOKEN", "***"}, {"OPTS", "--token literal"}},
                                          "/s/t",
                                          errorMsg));
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[0], "ECF_JOB_CMD spawn pid(N) path(/s/t) cmd[ true *** --password *** ]");
    ECF_CHECK_EQUAL(records[1], R"(ECF_JOB_CMD context pid(N) path(/s/t) {"API_TOKEN":"***","OPTS":"--token ***"})");
    ECF_CHECK(log.contents().find("abc123") == std::string::npos);
    ECF_CHECK(log.contents().find("literal") == std::string::npos);
}

///
/// @brief Verifies that a kill command logs no credential value, whether substituted directly, through another
///        variable, from a default or written literally.
///
ECF_TEST_CASE(test_submittable_logs_no_credential_value) {
    WithSystemLog log(true);
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    s->addVariable(Variable::new_variable("API_TOKEN", "abc123"));
    s->addVariable(Variable::new_variable("AUTH", "Bearer %API_TOKEN%"));
    s->addVariable(Variable::new_variable("DB_PASSWORD", "s3cr3t"));
    // The credentials are substituted directly, through another variable, as %NAME:default%, and written literally
    t->addVariable(Variable::new_variable(
        "ECF_KILL_CMD", "true %API_TOKEN% '%AUTH%' %DB_PASSWORD:x% %MY_SECRET:fallback% --token literal %ECF_RID%"));

    t->kill("4242");
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[0],
                    "ECF_KILL_CMD spawn pid(N) path(/s/t) cmd[ true *** 'Bearer ***' *** *** --token *** 4242 ]");
    ECF_CHECK_EQUAL(records[1],
                    R"(ECF_KILL_CMD context pid(N) path(/s/t) {"API_TOKEN":"***","AUTH":"Bearer ***",)"
                    R"("DB_PASSWORD":"***","MY_SECRET":"***","ECF_RID":"4242"})");
    for (const auto* secret : {"abc123", "s3cr3t", "fallback", "literal"}) {
        ECF_CHECKM(log.contents().find(secret) == std::string::npos, {"Found '", secret, "' in the log"});
    }
}

///
/// @brief Verifies that the log of commands is disabled by default, can be enabled by the configuration, and is
///        disabled again once System is destroyed.
///
ECF_TEST_CASE(test_system_configuration_defaults_and_is_discarded_by_destroy) {
    System::destroy();
    ECF_CHECK(!System::instance()->configuration().log_commands);

    System::Configuration configuration;
    configuration.log_commands = true;
    System::instance()->set_configuration(configuration);
    ECF_CHECK(System::instance()->configuration().log_commands);

    System::destroy();
    ECF_CHECK(!System::instance()->configuration().log_commands);
    System::destroy();
}

///
/// @brief Verifies that a command spawned without a context and without a path logs an empty context and an empty path.
///
ECF_TEST_CASE(test_system_logs_an_empty_context_and_an_empty_path) {
    WithSystemLog log(true);
    std::string errorMsg;
    ECF_REQUIRE(System::instance()->spawn(System::ECF_STATUS_CMD, "true", "true", {}, "", errorMsg));
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    const std::vector<std::string> expected{"ECF_STATUS_CMD spawn pid(N) path() cmd[ true ]",
                                            "ECF_STATUS_CMD context pid(N) path() {}",
                                            "ECF_STATUS_CMD exit pid(N) path() status(0)"};
    ECF_CHECK_EQUAL_COLLECTIONS(records.begin(), records.end(), expected.begin(), expected.end());
}

///
/// @brief Verifies that a failed job command still logs its earlier message with the exit status, in addition to the
///        new exit record.
///
ECF_TEST_CASE(test_system_keeps_the_existing_records_of_a_failed_command) {
    WithSystemLog log(true);
    spawn(System::ECF_JOB_CMD, "exit 3");
    wait_for_children();

    ECF_CHECK(log.contents().find("exited with status 3 [ exit 3 ]") != std::string::npos);
    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[2], "ECF_JOB_CMD exit pid(N) path(/s/t) status(3)");
}

///
/// @brief Verifies that the spawn and exit records of two concurrent commands can be paired by their process
///        identifier.
///
ECF_TEST_CASE(test_system_identifies_the_records_of_concurrent_commands) {
    WithSystemLog log(true);
    // Both commands run at the same time, and terminate in either order
    spawn(System::ECF_JOB_CMD, "sleep 0.2; exit 4");
    spawn(System::ECF_JOB_CMD, "exit 5");
    wait_for_children();

    const auto records = log.ext_records();
    ECF_REQUIRE_EQUAL(records.size(), 6U);
    const std::regex spawned(R"(ECF_JOB_CMD spawn pid\(([0-9]+)\) path\(/s/t\) cmd\[ (.*) \])");
    std::size_t matched = 0;
    for (const auto& record : records) {
        std::smatch spawn_match;
        if (!std::regex_match(record, spawn_match, spawned)) {
            continue;
        }
        const auto status = spawn_match[2].str() == "exit 5" ? "5" : "4";
        const auto exit   = "ECF_JOB_CMD exit pid(" + spawn_match[1].str() + ") path(/s/t) status(" + status + ")";
        ECF_CHECKM(std::find(records.begin(), records.end(), exit) != records.end(), {"Missing: ", exit});
        ++matched;
    }
    ECF_CHECK_EQUAL(matched, 2U);
}

///
/// @brief Verifies that the status command of a submitted task is logged with its context, and with the credential
///        masked.
///
ECF_TEST_CASE(test_submittable_logs_the_status_command) {
    WithSystemLog log(true);
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    s->addVariable(Variable::new_variable("API_TOKEN", "abc123"));
    t->addVariable(Variable::new_variable("ECF_STATUS_CMD", "true %API_TOKEN%"));
    t->set_state(NState::SUBMITTED);

    t->status();
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[0], "ECF_STATUS_CMD spawn pid(N) path(/s/t) cmd[ true *** ]");
    ECF_CHECK_EQUAL(records[1], R"(ECF_STATUS_CMD context pid(N) path(/s/t) {"API_TOKEN":"***"})");
}

///
/// @brief Verifies that the context of a kill command that does not refer to ECF_RID is logged empty.
///
ECF_TEST_CASE(test_submittable_records_no_rid_when_the_kill_command_has_none) {
    WithSystemLog log(true);
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    t->addVariable(Variable::new_variable("ECF_KILL_CMD", "true kill"));

    t->kill("4242");
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[0], "ECF_KILL_CMD spawn pid(N) path(/s/t) cmd[ true kill ]");
    ECF_CHECK_EQUAL(records[1], "ECF_KILL_CMD context pid(N) path(/s/t) {}");
}

///
/// @brief Verifies that the kill command of an alias runs with the value of an alias variable named after a credential,
///        while the log shows it masked.
///
ECF_TEST_CASE(test_submittable_logs_no_credential_value_of_an_alias_variable) {
    WithSystemLog log(true);
    auto output = ecf::test::scaffold::MakeDirectory{}.create();
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    s->addVariable(Variable::new_variable(
        "ECF_KILL_CMD", "echo %API_TOKEN:0% > " + (output.path() / "kill.out").string() + " # %ECF_RID%"));
    // The name of an alias variable holds a ':', which separates the parts of a credential name as well
    alias_ptr a = t->add_alias_only();
    a->add_alias_variable("API_TOKEN:0", "abc123");

    a->kill("4242");
    wait_for_children();

    // The command runs with the value
    std::string run;
    ECF_REQUIRE(File::open((output.path() / "kill.out").string(), run));
    ECF_CHECK_EQUAL(run, "abc123\n");

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECKM(records[0].find("cmd[ echo *** > ") != std::string::npos, records[0]);
    ECF_CHECKM(records[1].find(R"({"API_TOKEN:0":"***","ECF_RID":"4242"})") != std::string::npos, records[1]);
    ECF_CHECKM(log.contents().find("abc123") == std::string::npos, "Found 'abc123' in the log");
}

///
/// @brief Verifies that a kill command with an undefined variable throws, spawns no process and logs no record.
///
ECF_TEST_CASE(test_submittable_logs_no_record_when_the_substitution_fails) {
    WithSystemLog log(true);
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    t->addVariable(Variable::new_variable("ECF_KILL_CMD", "true %UNDEFINED%"));

    ECF_CHECK_THROW(t->kill("4242"), std::runtime_error);
    ECF_CHECK_EQUAL(System::instance()->process(), 0);
    ECF_CHECK(log.ext_records().empty());
}

///
/// @brief Verifies that context values with spaces, equal signs, quotes, backslashes or no text are logged quoted and
///        escaped, so that they cannot be read as other variables.
///
ECF_TEST_CASE(test_system_logs_the_context_with_explicit_boundaries) {
    WithSystemLog log(true);
    // A value holding spaces, '=', quotes and backslashes cannot be mistaken for further variables
    spawn(System::ECF_JOB_CMD, "true", {{"X", "XXX VAR=VALUE"}, {"Q", R"(say "hi" \ bye)"}, {"EMPTY", ""}});
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(
        records[1],
        R"(ECF_JOB_CMD context pid(N) path(/s/t) {"X":"XXX VAR=VALUE","Q":"say \"hi\" \\ bye","EMPTY":""})");
}

///
/// @brief Verifies that a byte of a context value that is not valid UTF-8 is logged as the Unicode replacement
///        character.
///
ECF_TEST_CASE(test_system_logs_a_context_value_that_is_not_utf8) {
    WithSystemLog log(true);
    spawn(System::ECF_JOB_CMD,
          "true",
          {{"BYTES",
            std::string("a\xff"
                        "b")}});
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[1],
                    "ECF_JOB_CMD context pid(N) path(/s/t) {\"BYTES\":\"a\xEF\xBF\xBD"
                    "b\"}");
}

///
/// @brief Verifies that a context name given twice is logged once, with its last value and at its first position.
///
ECF_TEST_CASE(test_system_logs_the_last_value_of_a_name_given_twice) {
    WithSystemLog log(true);
    spawn(System::ECF_KILL_CMD, "true", {{"ECF_RID", "1"}, {"QUEUE", "nf"}, {"ECF_RID", "4242"}});
    wait_for_children();

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK_EQUAL(records[1], R"(ECF_KILL_CMD context pid(N) path(/s/t) {"ECF_RID":"4242","QUEUE":"nf"})");
}

//
// The records and messages holding a command, existing before the log of commands, are masked whatever the setting
//

///
/// @brief Verifies that the credentials of a job command that fails are masked in the log and in the abort reason of
///        the task, whether commands are logged or not.
///
ECF_TEST_CASE(test_system_masks_the_command_of_a_failed_command_and_the_abort_reason) {
    for (bool log_commands : {false, true}) {
        ECF_TEST_CONTEXT("log_commands: " << log_commands) {
            WithSystemLog log(log_commands);
            task_ptr t = log.defs()->add_suite("s")->add_task("t");

            // The command to log masks the credential variable; the credential written literally is masked by the
            // fixed rules
            std::string errorMsg;
            ECF_REQUIRE(System::instance()->spawn(System::ECF_JOB_CMD,
                                                  "true abc123 --password literal && exit 3",
                                                  "true *** --password literal && exit 3",
                                                  {},
                                                  "/s/t",
                                                  errorMsg));
            wait_for_children();

            const auto expected = "exited with status 3 [ true *** --password *** && exit 3 ]";
            ECF_CHECKM(log.contents().find(expected) != std::string::npos, log.contents());
            ECF_CHECK_EQUAL(t->state(), NState::ABORTED);
            ECF_CHECKM(t->abortedReason().find(expected) != std::string::npos, t->abortedReason());
            for (const auto* secret : {"abc123", "literal"}) {
                ECF_CHECKM(log.contents().find(secret) == std::string::npos, {"Found '", secret, "' in the log"});
                ECF_CHECKM(t->abortedReason().find(secret) == std::string::npos,
                           {"Found '", secret, "' in the abort reason"});
            }
        }
    }
}

///
/// @brief Verifies that the credentials of a job command killed by a signal are masked in the log and in the abort
///        reason, whether commands are logged or not.
///
ECF_TEST_CASE(test_system_masks_the_command_of_a_command_killed_by_a_signal) {
    for (bool log_commands : {false, true}) {
        ECF_TEST_CONTEXT("log_commands: " << log_commands) {
            WithSystemLog log(log_commands);
            task_ptr t = log.defs()->add_suite("s")->add_task("t");

            std::string errorMsg;
            ECF_REQUIRE(System::instance()->spawn(System::ECF_JOB_CMD,
                                                  "true abc123 --password literal && kill -9 $$",
                                                  "true *** --password literal && kill -9 $$",
                                                  {},
                                                  "/s/t",
                                                  errorMsg));
            wait_for_children();

            const auto expected = "died of signal 9 [ true *** --password *** && kill -9 $$ ]";
            ECF_CHECKM(log.contents().find(expected) != std::string::npos, log.contents());
            ECF_CHECKM(t->abortedReason().find(expected) != std::string::npos, t->abortedReason());
            for (const auto* secret : {"abc123", "literal"}) {
                ECF_CHECKM(log.contents().find(secret) == std::string::npos, {"Found '", secret, "' in the log"});
            }
        }
    }
}

///
/// @brief Verifies that a failed command without credentials is written to the log unchanged, whether commands are
///        logged or not.
///
ECF_TEST_CASE(test_system_keeps_a_failed_command_without_credentials_unchanged) {
    for (bool log_commands : {false, true}) {
        ECF_TEST_CONTEXT("log_commands: " << log_commands) {
            WithSystemLog log(log_commands);
            spawn(System::ECF_JOB_CMD, "test -n 'a=b' && exit 3");
            wait_for_children();

            ECF_CHECKM(log.contents().find("exited with status 3 [ test -n 'a=b' && exit 3 ]") != std::string::npos,
                       log.contents());
        }
    }
}

///
/// @brief Verifies that the errors of kill, status and job commands with an undefined variable show the command with
///        its credentials masked, and that no process is spawned.
///
ECF_TEST_CASE(test_submittable_masks_the_command_of_a_failed_substitution) {
    for (bool log_commands : {false, true}) {
        ECF_TEST_CONTEXT("log_commands: " << log_commands) {
            WithSystemLog log(log_commands);
            Defs defs;
            suite_ptr s = defs.add_suite("s");
            task_ptr t  = s->add_task("t");
            s->addVariable(Variable::new_variable("API_TOKEN", "abc123"));
            s->addVariable(Variable::new_variable("ECF_NO_SCRIPT", "1"));
            for (const auto* name : {"ECF_KILL_CMD", "ECF_STATUS_CMD", "ECF_JOB_CMD"}) {
                t->addVariable(Variable::new_variable(name, "true %API_TOKEN% --password literal %UNDEFINED%"));
            }
            const std::string expected = "(true *** --password *** %UNDEFINED%)";

            // The kill and the status commands report the failure to the client
            try {
                t->kill("4242");
                ECF_CHECKM(false, "Submittable::kill() did not throw");
            }
            catch (const std::runtime_error& e) {
                ECF_CHECKM(std::string(e.what()).find(expected) != std::string::npos, e.what());
            }
            t->set_state(NState::SUBMITTED);
            try {
                t->status();
                ECF_CHECKM(false, "Submittable::status() did not throw");
            }
            catch (const std::runtime_error& e) {
                ECF_CHECKM(std::string(e.what()).find(expected) != std::string::npos, e.what());
            }

            // The job command reports the failure to the job generation, which writes it to the log
            t->set_state(NState::QUEUED);
            JobsParam jobsParam;
            ECF_CHECK(!t->submitJob(jobsParam));
            ECF_CHECKM(jobsParam.errorMsg().find(expected) != std::string::npos, jobsParam.errorMsg());

            ECF_CHECK_EQUAL(System::instance()->process(), 0);
            for (const auto* secret : {"abc123", "literal"}) {
                ECF_CHECK(jobsParam.errorMsg().find(secret) == std::string::npos);
                ECF_CHECK(t->abortedReason().find(secret) == std::string::npos);
            }
        }
    }
}

///
/// @brief Verifies that the token after Bearer is masked in the records and in the abort reason, while the command runs
///        with it and an ordinary variable is kept.
///
ECF_TEST_CASE(test_submittable_masks_the_credential_of_an_authorization_scheme) {
    WithSystemLog log(true);
    auto output = ecf::test::scaffold::MakeDirectory{}.create();
    Defs defs;
    suite_ptr s = defs.add_suite("s");
    task_ptr t  = s->add_task("t");
    // AUTH and PLAIN are not credential names: the value of AUTH is masked by the fixed rules, that of PLAIN is not
    s->addVariable(Variable::new_variable("AUTH", "Bearer abc123"));
    s->addVariable(Variable::new_variable("PLAIN", "plain-secret"));
    t->addVariable(Variable::new_variable(
        "ECF_KILL_CMD", "echo %AUTH% %PLAIN% > " + (output.path() / "kill.out").string() + "; exit 3 # %ECF_RID%"));

    t->kill("4242");
    wait_for_children();

    // The command runs with the value
    std::string run;
    ECF_REQUIRE(File::open((output.path() / "kill.out").string(), run));
    ECF_CHECK_EQUAL(run, "Bearer abc123 plain-secret\n");

    const auto records = without_pids(log.ext_records());
    ECF_REQUIRE_EQUAL(records.size(), 3U);
    ECF_CHECK(records[0].find("cmd[ echo Bearer *** plain-secret > ") != std::string::npos);
    ECF_CHECK(records[1].find(R"("AUTH":"Bearer ***","PLAIN":"plain-secret")") != std::string::npos);
    ECF_CHECK(log.contents().find("exited with status 3 [ echo Bearer *** plain-secret > ") != std::string::npos);
    ECF_CHECKM(log.contents().find("abc123") == std::string::npos, "Found 'abc123' in the log");

    t->aborted("submit failed: Authorization: Bearer abc123");
    ECF_CHECK_EQUAL(t->abortedReason(), "submit failed: Authorization: Bearer ***");
}

///
/// @brief Verifies that the password of a URL and the value of a token option are masked in an abort reason, while a
///        reason without credentials is kept.
///
ECF_TEST_CASE(test_submittable_masks_the_abort_reason_by_the_fixed_rules) {
    Defs defs;
    task_ptr t = defs.add_suite("s")->add_task("t");

    t->aborted("curl https://user:pw@host --token literal failed");
    ECF_CHECK_EQUAL(t->abortedReason(), "curl https://user:***@host --token *** failed");

    t->aborted("job killed by the batch system");
    ECF_CHECK_EQUAL(t->abortedReason(), "job killed by the batch system");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
