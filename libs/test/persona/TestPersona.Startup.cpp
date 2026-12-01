// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <cstdint>
    #include <sstream>
    #include <stdexcept>
    #include <string>
    #include <vector>

    #include <boost/test/unit_test.hpp>
    #include <sys/stat.h>

    #include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::persona;

namespace {

/// The helper running the start-up checks on its own process
fs::path startup_helper() {
    return fs::path(ECF_TEST_PERSONA_STARTUP_HELPER);
}

/// The capability field of a prefixed status line, e.g. capability(output, "popen", "CapInh")
std::uint64_t capability(const std::string& output, const std::string& prefix, const std::string& field) {
    std::istringstream lines(output);
    for (std::string line; std::getline(lines, line);) {
        const std::string start = prefix + " " + field + ":";
        if (line.rfind(start, 0) == 0) {
            return std::stoull(line.substr(start.size()), nullptr, 16);
        }
    }
    throw std::runtime_error("no " + prefix + " " + field + " in:\n" + output);
}

/// A private copy of the helper, owned by an account, with the given file capabilities and mode
struct Helper
{
    Helper(const std::string& account, const std::string& capabilities, mode_t mode)
        : copy(startup_helper(), account, capabilities) {
        if (::chmod(copy.path().c_str(), mode) != 0) {
            throw std::runtime_error("Unable to set the mode of " + copy.path().string());
        }
    }
    PrivateCopy copy;
};

} // namespace

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Startup)

///
/// @brief A private executable with CAP_SETUID and CAP_SETGID permitted only passes the checks as the server account:
///        it raises them to its effective set, its ambient and inheritable sets are empty, and a command it starts
///        through popen holds no capability (R-CFG-0420, R-CFG-0460, R-CFG-0470).
///
BOOST_AUTO_TEST_CASE(test_private_executable_with_permitted_capabilities_passes) {
    ECF_NAME_THIS_TEST();

    Helper helper(server_account, "cap_setuid,cap_setgid=p", 0700);
    const auto [status, output] = run_as(server_account, false, helper.copy.path(), {});
    BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << output);
    BOOST_CHECK_EQUAL(capability(output, "self", "CapPrm"), setid_capabilities);
    BOOST_CHECK_EQUAL(capability(output, "self", "CapEff"), setid_capabilities); // raised
    BOOST_CHECK_EQUAL(capability(output, "self", "CapInh"), 0U);
    BOOST_CHECK_EQUAL(capability(output, "self", "CapAmb"), 0U);
    for (const auto* field : {"CapInh", "CapPrm", "CapEff", "CapAmb"}) {
        BOOST_CHECK_MESSAGE(capability(output, "popen", field) == 0U, field << ":\n" << output);
    }
}

///
/// @brief Started with the capabilities as ambient ones, as the harness of the server runs it, the clearing empties the
///        ambient set: a command started through popen afterwards holds no capability (R-CFG-0460).
///
BOOST_AUTO_TEST_CASE(test_ambient_capabilities_are_cleared) {
    ECF_NAME_THIS_TEST();

    Helper helper(server_account, "", 0700);
    const auto [status, output] = run_as(server_account, true, helper.copy.path(), {});
    BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << output);
    BOOST_CHECK_EQUAL(capability(output, "self", "CapAmb"), 0U);
    BOOST_CHECK_EQUAL(capability(output, "self", "CapEff"), setid_capabilities);
    for (const auto* field : {"CapInh", "CapPrm", "CapEff", "CapAmb"}) {
        BOOST_CHECK_MESSAGE(capability(output, "popen", field) == 0U, field << ":\n" << output);
    }

    // The control: the same command, started with the ambient capabilities and without the checks, holds them
    const auto [plain_status, plain_output] =
        run_as(server_account, true, "/bin/grep", {"^CapAmb", "/proc/self/status"});
    BOOST_REQUIRE_EQUAL(plain_status, 0);
    BOOST_CHECK_EQUAL(capability("x " + plain_output, "x", "CapAmb"), setid_capabilities);
}

///
/// @brief Each refusal a real process can reach: as root (R-CFG-0400), without the capabilities (R-CFG-0410), an
///        executable with file capabilities that others can execute (R-CFG-0430), with the set-user-ID bit
///        (R-CFG-0440), and owned by another account (R-CFG-0450); each with its reason on the standard error and exit
///        status 1 (R-CFG-0480, R-CFG-0490).
///
BOOST_AUTO_TEST_CASE(test_refusals_of_a_real_process) {
    ECF_NAME_THIS_TEST();

    struct Case
    {
        std::string name;
        std::string owner;
        std::string capabilities;
        mode_t mode;
        std::string account;
        bool ambient;
        std::string reason;
    };
    const std::vector<Case> cases{
        {"as root", "root", "", 0700, "root", false, "real user id is 0"},
        {"no capabilities",
         server_account,
         "",
         0700,
         server_account,
         false,
         "not both in the permitted capability set"},
        {"executable by others",
         server_account,
         "cap_setuid,cap_setgid=p",
         0755,
         server_account,
         false,
         "can be executed by other accounts"},
        {"set-user-ID", server_account, "cap_setuid,cap_setgid=p", 04700, server_account, false, "set-user-ID"},
        {"foreign owner", bob, "", 0755, server_account, true, "belongs to another account"},
        // The early refusal itself, not the later failure of the raising
        {"only CAP_SETUID",
         server_account,
         "cap_setuid=p",
         0700,
         server_account,
         false,
         "not both in the permitted capability set"},
        {"only CAP_SETGID",
         server_account,
         "cap_setgid=p",
         0700,
         server_account,
         false,
         "not both in the permitted capability set"},
    };
    for (const auto& c : cases) {
        BOOST_TEST_CONTEXT(c.name) {
            Helper helper(c.owner == "root" ? server_account : c.owner, c.capabilities, c.mode);
            if (c.owner == "root" && ::chown(helper.copy.path().c_str(), 0, 0) != 0) {
                BOOST_FAIL("Unable to give the helper to root");
            }
            const auto [status, output] = c.account == "root" ? run(helper.copy.path(), {})
                                                              : run_as(c.account, c.ambient, helper.copy.path(), {});
            BOOST_CHECK_MESSAGE(status == 1, "status " << status << ": " << output);
            BOOST_CHECK_MESSAGE(output.find(c.reason) != std::string::npos, output);
            BOOST_CHECK_MESSAGE(output.find("Personas are enabled") != std::string::npos, output);
        }
    }
}

///
/// @brief A private executable with file capabilities and an extended access control list (one that grants no
///        execution, so that the mode bits pass) is refused for its access control list (R-CFG-0430).
///
BOOST_AUTO_TEST_CASE(test_extended_access_control_list_is_refused) {
    ECF_NAME_THIS_TEST();

    Helper helper(server_account, "cap_setuid,cap_setgid=p", 0700);
    const auto [acl_status, acl_output] =
        run(required_executable("setfacl"), {"-m", "u:" + alice + ":r", helper.copy.path().string()});
    BOOST_REQUIRE_MESSAGE(acl_status == 0, acl_output);
    struct stat info{};
    BOOST_REQUIRE_EQUAL(::stat(helper.copy.path().c_str(), &info), 0);
    BOOST_REQUIRE_EQUAL(static_cast<unsigned>(info.st_mode) & static_cast<unsigned>(S_IXGRP | S_IXOTH), 0U);

    const auto [status, output] = run_as(server_account, false, helper.copy.path(), {});
    BOOST_CHECK_MESSAGE(status == 1, "status " << status << ": " << output);
    BOOST_CHECK_MESSAGE(output.find("extended access control list") != std::string::npos, output);
}

///
/// @brief A process whose saved user id is 0, its real and effective ones not, is refused: the saved user id is read
///        from the system, not taken as the effective one (R-CFG-0400).
///
BOOST_AUTO_TEST_CASE(test_saved_root_user_id_is_refused) {
    ECF_NAME_THIS_TEST();

    Helper helper(server_account, "", 0700);
    const auto [status, output] = run_as(server_account, true, helper.copy.path(), {"--saved-uid=0"});
    BOOST_CHECK_MESSAGE(status == 1, "status " << status << ": " << output);
    BOOST_CHECK_MESSAGE(output.find("saved user id is 0") != std::string::npos, output);
}

///
/// @brief A process whose saved user id is another account than its real and effective ones is refused: the server
///        must run as one account (CP2).
///
BOOST_AUTO_TEST_CASE(test_mixed_user_ids_are_refused) {
    ECF_NAME_THIS_TEST();

    Helper helper(server_account, "", 0700);
    const auto other            = std::to_string(ids_of(alice).first);
    const auto [status, output] = run_as(server_account, true, helper.copy.path(), {"--saved-uid=" + other});
    BOOST_CHECK_MESSAGE(status == 1, "status " << status << ": " << output);
    BOOST_CHECK_MESSAGE(output.find("user ids differ") != std::string::npos, output);
}

///
/// @brief After the checks, no_new_privs is set: a helper the process runs through popen cannot regain CAP_SETUID and
///        CAP_SETGID by executing a program carrying them as file capabilities, as it can without the checks (CP2).
///
BOOST_AUTO_TEST_CASE(test_popen_helper_cannot_regain_capabilities) {
    ECF_NAME_THIS_TEST();

    // A program executable by the server account, carrying the two capabilities as file capabilities
    PrivateCopy granting("/bin/grep", server_account, "cap_setuid,cap_setgid=p");
    const std::string report = granting.path().string() + " -E '^(Cap|NoNewPrivs)' /proc/self/status";

    // The control: run by the server account without the checks, it gains them
    const auto [control_status, control_output] =
        run_as(server_account, false, "/bin/sh", {"-c", "sed 's/^/popen /' <<EOF\n$(" + report + ")\nEOF"});
    BOOST_REQUIRE_MESSAGE(control_status == 0, control_output);
    BOOST_REQUIRE_EQUAL(capability(control_output, "popen", "CapPrm"), setid_capabilities);

    Helper helper(server_account, "cap_setuid,cap_setgid=p", 0700);
    const auto [status, output] = run_as(server_account, false, helper.copy.path(), {"--popen=" + report});
    BOOST_REQUIRE_MESSAGE(status == 0, "status " << status << ": " << output);
    BOOST_CHECK_EQUAL(capability(output, "self", "CapEff"), setid_capabilities); // the process keeps its own
    for (const auto* field : {"CapInh", "CapPrm", "CapEff", "CapAmb"}) {
        BOOST_CHECK_MESSAGE(capability(output, "popen", field) == 0U, field << ":\n" << output);
    }
    BOOST_CHECK_MESSAGE(output.find("self NoNewPrivs:\t1") != std::string::npos, output);
    BOOST_CHECK_MESSAGE(output.find("popen NoNewPrivs:\t1") != std::string::npos, output);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
