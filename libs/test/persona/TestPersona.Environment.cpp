// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <algorithm>
    #include <cerrno>
    #include <fcntl.h>
    #include <fstream>
    #include <grp.h>
    #include <pwd.h>
    #include <set>
    #include <sstream>
    #include <string>
    #include <vector>

    #include <boost/test/unit_test.hpp>
    #include <sys/stat.h>

    #include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::persona;

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Environment)

///
/// @brief The three accounts of the image exist, are not root, and have distinct user and group ids.
///
BOOST_AUTO_TEST_CASE(test_accounts_are_distinct_and_unprivileged) {
    ECF_NAME_THIS_TEST();

    const auto [server_uid, server_gid] = ids_of(server_account);
    const auto [alice_uid, alice_gid]   = ids_of(alice);
    const auto [bob_uid, bob_gid]       = ids_of(bob);
    BOOST_CHECK(server_uid != 0 && alice_uid != 0 && bob_uid != 0);
    BOOST_CHECK(server_uid != alice_uid && server_uid != bob_uid && alice_uid != bob_uid);
    BOOST_CHECK(server_gid != alice_gid && server_gid != bob_gid && alice_gid != bob_gid);
}

///
/// @brief The default Persona of the tests has no login and a group of its own, outside the groups of the server
///        account; the account refused as a default is in the group of the server account.
///
BOOST_AUTO_TEST_CASE(test_default_accounts_of_the_image) {
    ECF_NAME_THIS_TEST();

    const auto [server_uid, server_gid] = ids_of(server_account);
    const passwd* entry                 = ::getpwnam(default_account.c_str());
    BOOST_REQUIRE_MESSAGE(entry != nullptr, default_account << " does not exist");
    BOOST_CHECK_EQUAL(std::string(entry->pw_shell), "/usr/sbin/nologin");
    BOOST_CHECK(entry->pw_uid != 0 && entry->pw_uid != server_uid && entry->pw_gid != server_gid);
    const group* server_group = ::getgrgid(server_gid);
    BOOST_REQUIRE(server_group != nullptr);
    std::set<std::string> members;
    for (char** member = server_group->gr_mem; member && *member; ++member) {
        members.insert(*member);
    }
    BOOST_CHECK(members.count(default_account) == 0);
    BOOST_CHECK(members.count(sharing_account) == 1);
}

///
/// @brief A command run as the server account keeps CAP_SETUID and CAP_SETGID as ambient capabilities, and only those;
///        without them, it has no capability.
///
BOOST_AUTO_TEST_CASE(test_capabilities_granted_as_ambient) {
    ECF_NAME_THIS_TEST();

    // A command run as the server account with the two capabilities, as the server-level harness runs a server
    const auto [status, output] = run_as(server_account, true, "/bin/cat", {"/proc/self/status"});
    BOOST_REQUIRE_MESSAGE(status == 0, output);
    const auto process = ProcessStatus::parse(output);
    BOOST_CHECK_EQUAL(process.uids[0], ids_of(server_account).first);
    BOOST_CHECK_EQUAL(process.permitted, setid_capabilities);
    BOOST_CHECK_EQUAL(process.effective, setid_capabilities);
    BOOST_CHECK_EQUAL(process.ambient, setid_capabilities);

    // ... and without them
    const auto [plain_status, plain_output] = run_as(server_account, false, "/bin/cat", {"/proc/self/status"});
    BOOST_REQUIRE_MESSAGE(plain_status == 0, plain_output);
    BOOST_CHECK_EQUAL(ProcessStatus::parse(plain_output).permitted, 0U);
}

///
/// @brief A private copy of an executable, with file capabilities, gives the two capabilities as permitted to the
///        server account, and cannot be executed by another account.
///
BOOST_AUTO_TEST_CASE(test_capabilities_granted_by_file_capabilities) {
    ECF_NAME_THIS_TEST();

    // A private copy of an executable, executable by the server account only, with the two capabilities permitted
    PrivateCopy copy("/bin/cat", server_account, "cap_setuid,cap_setgid=p");
    const auto [getcap_status, getcap_output] = run(required_executable("getcap"), {copy.path().string()});
    BOOST_CHECK_MESSAGE(getcap_output.find("cap_setgid,cap_setuid=p") != std::string::npos, getcap_output);

    const auto [status, output] = run_as(server_account, false, copy.path(), {"/proc/self/status"});
    BOOST_REQUIRE_MESSAGE(status == 0, output);
    const auto process = ProcessStatus::parse(output);
    BOOST_CHECK_EQUAL(process.permitted, setid_capabilities);
    BOOST_CHECK_EQUAL(process.effective, 0U); // permitted only

    // Another account cannot even run it
    const auto [other_status, other_output] = run_as(alice, false, copy.path(), {"/proc/self/status"});
    BOOST_CHECK_MESSAGE(other_status != 0, other_output);
}

///
/// @brief The in-process harness runs its function as the server account, with exactly the two capabilities, in the
///        directory of the observations, and the function can take the identity of a test account in a child.
///
BOOST_AUTO_TEST_CASE(test_in_process_harness_runs_as_the_server_account) {
    ECF_NAME_THIS_TEST();

    // The function runs as the server account with the two capabilities, and can take the identity of a test account
    // in a child of its own
    InProcess harness;
    const int status = harness.run([](const fs::path& observations) {
        std::ofstream(observations / "status") << read_file("/proc/self/status");
        std::ofstream(observations / "cwd") << fs::current_path().string();
        const pid_t child = ::fork();
        if (child == 0) {
            // The observation is opened before the change of identity: the account of alice cannot write there
            std::ofstream report(observations / "child");
            const auto [u, g] = ids_of(alice);
            const bool ok     = ::setgroups(0, nullptr) == 0 && ::setresgid(g, g, g) == 0 && ::setresuid(u, u, u) == 0;
            report << (ok ? read_file("/proc/self/status") : std::string("failed"));
            report.close();
            ::_exit(ok && report ? 0 : 1);
        }
        int child_status = 0;
        if (::waitpid(child, &child_status, 0) != child) {
            return 3; // not collected: the status is unknown
        }
        return WIFEXITED(child_status) ? WEXITSTATUS(child_status) : 2;
    });
    BOOST_REQUIRE_MESSAGE(status == 0,
                          "status " << status << ": " << harness.observation("harness.error")
                                    << harness.observation("child"));

    const auto self = ProcessStatus::parse(harness.observation("status"));
    BOOST_CHECK_EQUAL(self.uids[0], ids_of(server_account).first);
    BOOST_CHECK_EQUAL(self.uids[1], ids_of(server_account).first);
    BOOST_CHECK_EQUAL(self.permitted, setid_capabilities);
    BOOST_CHECK_EQUAL(self.effective, setid_capabilities);
    BOOST_CHECK_EQUAL(self.inheritable, 0U);
    BOOST_CHECK_EQUAL(self.ambient, 0U);

    BOOST_CHECK_EQUAL(harness.observation("cwd"), harness.observations().string());

    const auto child = ProcessStatus::parse(harness.observation("child"));
    BOOST_CHECK_EQUAL(child.uids[0], ids_of(alice).first);
    BOOST_CHECK_EQUAL(child.gids[0], ids_of(alice).second);
}

///
/// @brief The working directories of the tests, on the file system of the container, enforce the modes of files.
///
BOOST_AUTO_TEST_CASE(test_working_directories_enforce_modes) {
    ECF_NAME_THIS_TEST();

    // A directory of alice, mode 0700, on the file system of the container: bob cannot read it
    AccountDirectory directory(alice);
    write_file_of(directory.path() / "secret", "x", alice, 0600);
    const auto [alice_status, alice_output] =
        run_as(alice, false, "/bin/cat", {(directory.path() / "secret").string()});
    BOOST_CHECK_MESSAGE(alice_status == 0, alice_output);
    const auto [bob_status, bob_output] = run_as(bob, false, "/bin/cat", {(directory.path() / "secret").string()});
    BOOST_CHECK_MESSAGE(bob_status != 0, "bob read a file of alice: " << bob_output);
}

///
/// @brief The inherited settings of ecFlow are all found, consecutive ones included, but for the settings of the tests.
///
BOOST_AUTO_TEST_CASE(test_inherited_settings_are_all_found) {
    ECF_NAME_THIS_TEST();

    // Set consecutively, they are adjacent in environ; removing one while traversing environ would skip the next
    ecf::test::scaffold::WithTestEnvironmentVariable port("ECF_PORT", "1");
    ecf::test::scaffold::WithTestEnvironmentVariable ssl("ECF_SSL", "1");
    ecf::test::scaffold::WithTestEnvironmentVariable home("ECF_HOME", "/nowhere");
    ecf::test::scaffold::WithTestEnvironmentVariable lock("ECF_PORT_LOCK_DIR", "/var/tmp");
    ecf::test::scaffold::WithTestEnvironmentVariable own("ECF_TEST_PERSONA_EXAMPLE", "1");

    const auto names = inherited_ecflow_settings();
    auto has = [&names](const std::string& name) { return std::find(names.begin(), names.end(), name) != names.end(); };
    BOOST_CHECK(has("ECF_PORT") && has("ECF_SSL") && has("ECF_HOME"));
    BOOST_CHECK(!has("ECF_PORT_LOCK_DIR"));
    BOOST_CHECK(!has("ECF_TEST_PERSONA_EXAMPLE"));
}

///
/// @brief A wait for a child already collected is reported as a failure, not as a status.
///
BOOST_AUTO_TEST_CASE(test_failed_wait_is_reported) {
    ECF_NAME_THIS_TEST();

    const pid_t child = ::fork();
    BOOST_REQUIRE(child >= 0);
    if (child == 0) {
        ::_exit(42);
    }
    BOOST_CHECK_EQUAL(wait_for(child), 42);
    BOOST_CHECK_THROW(wait_for(child), std::runtime_error);
}

///
/// @brief A command run by the harness receives no descriptor of the harness but its standard ones: beyond 0, 1 and 2,
///        only the descriptors that the test process itself passes on (those without close-on-exec, inherited from
///        the runner of the tests) reach it.
///
BOOST_AUTO_TEST_CASE(test_commands_receive_the_standard_descriptors_only) {
    ECF_NAME_THIS_TEST();

    std::set<int> passed_on;
    for (const auto& entry : fs::directory_iterator("/proc/self/fd")) {
        const int fd    = std::stoi(entry.path().filename().string());
        const int flags = ::fcntl(fd, F_GETFD);
        if (fd > 2 && flags >= 0 && (static_cast<unsigned>(flags) & static_cast<unsigned>(FD_CLOEXEC)) == 0) {
            passed_on.insert(fd);
        }
    }

    const auto [status, output] = run_as(alice, false, "/bin/sh", {"-c", "ls /proc/self/fd"});
    BOOST_REQUIRE_MESSAGE(status == 0, output);
    std::istringstream lines(output);
    std::vector<int> extra;
    for (std::string line; std::getline(lines, line);) {
        const int fd = std::stoi(line);
        if (fd > 2 && passed_on.count(fd) == 0) {
            extra.push_back(fd);
        }
    }
    // At most one more: the descriptor ls opens to read the directory
    BOOST_CHECK_MESSAGE(extra.size() <= 1, "Descriptors received by the command:\n" << output);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
