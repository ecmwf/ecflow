// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <sstream>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <sys/stat.h>

#include "ecflow/core/os/Privileges.hpp"
#include "ecflow/test/scaffold/FakePrivileges.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::os;
using ecf::test::scaffold::FakePrivileges;

namespace {

/// The reason of the first failure of the start-up checks, or "" when they pass
std::string failure_of(FakePrivileges& privileges) {
    return check_startup_privileges(privileges).value_or("");
}

/// Whether a text holds a fragment
bool holds(const std::string& text, const std::string& fragment) {
    return text.find(fragment) != std::string::npos;
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_Privileges)

///
/// @brief The privileges of an acceptable server pass every check: the identity capabilities are raised, then the
///        inherited sets cleared and found empty, then no_new_privs set, in this order (R-CFG-0420, R-CFG-0460,
///        R-CFG-0470, CP2).
///
BOOST_AUTO_TEST_CASE(test_acceptable_server_passes) {
    ECF_NAME_THIS_TEST();

    FakePrivileges privileges;
    BOOST_CHECK_EQUAL(failure_of(privileges), "");
    BOOST_CHECK(privileges.calls == (std::vector<std::string>{"raise", "clear", "forbid"}));

    // A private executable without file capabilities, owned by root, passes too
    FakePrivileges root_owned;
    root_owned.attributes.owner             = 0;
    root_owned.attributes.mode              = 0100755;
    root_owned.attributes.file_capabilities = false;
    BOOST_CHECK_EQUAL(failure_of(root_owned), "");
}

///
/// @brief Each refusal names its check, stops the checks before any change of the privileges, and is reported on
///        the stream given (R-CFG-0390 to R-CFG-0450, R-CFG-0480).
///
BOOST_AUTO_TEST_CASE(test_each_refusal_names_its_check) {
    ECF_NAME_THIS_TEST();

    struct Case
    {
        std::string name;
        void (*set)(FakePrivileges&);
        std::string reason;
    };
    const std::vector<Case> cases{
        {"platform", [](FakePrivileges& p) { p.on_linux = false; }, "Linux"},
        {"real uid 0", [](FakePrivileges& p) { p.ids.real = 0; }, "real user id is 0"},
        {"effective uid 0", [](FakePrivileges& p) { p.ids.effective = 0; }, "effective user id is 0"},
        {"saved uid 0", [](FakePrivileges& p) { p.ids.saved = 0; }, "saved user id is 0"},
        {"ids unreadable", [](FakePrivileges& p) { p.ids_fail = true; }, "user ids cannot be read"},
        {"real and effective uids differ", [](FakePrivileges& p) { p.ids.effective = 1001; }, "user ids differ"},
        {"saved uid differs", [](FakePrivileges& p) { p.ids.saved = 1001; }, "user ids differ"},
        {"gids differ", [](FakePrivileges& p) { p.gids.saved = 1001; }, "group ids differ"},
        {"gid 0", [](FakePrivileges& p) { p.gids = {0, 0, 0}; }, "group id is 0"},
        {"gids unreadable", [](FakePrivileges& p) { p.gids_fail = true; }, "group ids cannot be read"},
        {"not permitted", [](FakePrivileges& p) { p.permitted = false; }, "CAP_SETUID and CAP_SETGID"},
        {"not inspectable", [](FakePrivileges& p) { p.inspection_fails = true; }, "cannot be inspected"},
        {"executable by the group",
         [](FakePrivileges& p) { p.attributes.mode = 0100710; },
         "file capabilities and can be executed by other accounts"},
        {"executable by others",
         [](FakePrivileges& p) { p.attributes.mode = 0100701; },
         "file capabilities and can be executed by other accounts"},
        {"extended ACL",
         [](FakePrivileges& p) { p.attributes.extended_acl = true; },
         "file capabilities and an extended access control list"},
        {"set-user-ID",
         [](FakePrivileges& p) {
             p.attributes.mode              = 0104700;
             p.attributes.file_capabilities = false;
         },
         "set-user-ID or set-group-ID"},
        {"set-group-ID",
         [](FakePrivileges& p) {
             p.attributes.mode              = 0102700;
             p.attributes.file_capabilities = false;
         },
         "set-user-ID or set-group-ID"},
        {"foreign owner",
         [](FakePrivileges& p) {
             p.attributes.owner             = 1234;
             p.attributes.mode              = 0100755;
             p.attributes.file_capabilities = false;
         },
         "belongs to another account than root and the server account"},
    };
    for (const auto& c : cases) {
        BOOST_TEST_CONTEXT(c.name) {
            FakePrivileges privileges;
            c.set(privileges);
            const auto reason = failure_of(privileges);
            BOOST_CHECK_MESSAGE(holds(reason, c.reason), reason);
            BOOST_CHECK(privileges.calls.empty()); // nothing changed before a refusal

            FakePrivileges reported;
            c.set(reported);
            std::ostringstream error;
            BOOST_CHECK(!run_startup_checks(reported, error));
            BOOST_CHECK_MESSAGE(holds(error.str(), c.reason), error.str());
            BOOST_CHECK_MESSAGE(holds(error.str(), "Personas"), error.str());
        }
    }
}

///
/// @brief A failure to raise the capabilities, a failure to clear the inherited sets, inherited sets left non-empty,
///        and inherited sets that cannot be read are refusals, reported with their reason (R-CFG-0420, R-CFG-0470,
///        R-CFG-0480).
///
BOOST_AUTO_TEST_CASE(test_failed_changes_are_refusals) {
    ECF_NAME_THIS_TEST();

    FakePrivileges raising;
    raising.raising_fails = true;
    BOOST_CHECK_MESSAGE(holds(failure_of(raising), "the raising failed"), failure_of(raising));

    FakePrivileges clearing;
    clearing.clearing_fails    = true;
    const auto clearing_reason = failure_of(clearing);
    BOOST_CHECK_MESSAGE(holds(clearing_reason, "the clearing failed"), clearing_reason);

    FakePrivileges leaving;
    leaving.clearing_leaves_some = true;
    const auto leaving_reason    = failure_of(leaving);
    BOOST_CHECK_MESSAGE(holds(leaving_reason, "ambient and inheritable capability sets are not empty"), leaving_reason);
    BOOST_CHECK(leaving.calls == (std::vector<std::string>{"raise", "clear"}));

    FakePrivileges forbidding;
    forbidding.forbidding_fails  = true;
    const auto forbidding_reason = failure_of(forbidding);
    BOOST_CHECK_MESSAGE(holds(forbidding_reason, "setting no_new_privs failed"), forbidding_reason);

    FakePrivileges ignoring;
    ignoring.forbidding_ignored = true;
    const auto ignoring_reason  = failure_of(ignoring);
    BOOST_CHECK_MESSAGE(holds(ignoring_reason, "no_new_privs is not set"), ignoring_reason);
    BOOST_CHECK(ignoring.calls == (std::vector<std::string>{"raise", "clear", "forbid"}));

    FakePrivileges unreadable;
    unreadable.sets_unreadable   = true;
    const auto unreadable_reason = failure_of(unreadable);
    BOOST_CHECK_MESSAGE(holds(unreadable_reason, "cannot be read"), unreadable_reason);

    std::ostringstream error;
    FakePrivileges reported;
    reported.clearing_leaves_some = true;
    BOOST_CHECK(!run_startup_checks(reported, error));
    BOOST_CHECK_MESSAGE(holds(error.str(), "not empty"), error.str());

    std::ostringstream none;
    FakePrivileges passing;
    BOOST_CHECK(run_startup_checks(passing, none));
    BOOST_CHECK_EQUAL(none.str(), "");
}

///
/// @brief The predicates on the executable, alone: file capabilities with private mode bits and no extended ACL are
///        accepted; group or other execution, an extended ACL, a set-ID bit and a foreign owner are refused, whatever
///        the other attributes (R-CFG-0430, R-CFG-0440, R-CFG-0450).
///
BOOST_AUTO_TEST_CASE(test_executable_predicates) {
    ECF_NAME_THIS_TEST();

    const uid_t server = 1000;
    auto with          = [](uid_t owner, mode_t mode, bool caps, bool acl) {
        return ExecutableAttributes{"/x/ecflow_server", owner, mode, caps, acl};
    };
    BOOST_CHECK(!check_executable(with(server, 0100700, true, false), server));
    BOOST_CHECK(!check_executable(with(0, 0100700, true, false), server));
    BOOST_CHECK(!check_executable(with(server, 0100755, false, false), server)); // nothing to give
    BOOST_CHECK(!check_executable(with(server, 0100755, false, true), server));  // an ACL without capabilities
    BOOST_CHECK(check_executable(with(server, 0100750, true, false), server));   // group execution
    BOOST_CHECK(check_executable(with(server, 0100701, true, false), server));   // other execution
    BOOST_CHECK(check_executable(with(server, 0100700, true, true), server));    // extended ACL
    BOOST_CHECK(check_executable(with(server, 0106700, false, false), server));  // set-ID bits
    BOOST_CHECK(check_executable(with(0, 0104755, false, false), server));       // set-ID, even owned by root
    BOOST_CHECK(check_executable(with(4321, 0100700, false, false), server));    // foreign owner, nothing else
    const auto reason = check_executable(with(4321, 0100700, false, false), server);
    BOOST_CHECK_MESSAGE(reason && holds(*reason, "/x/ecflow_server"), reason.value_or(""));
}

///
/// @brief The privileges of the current process can be read on every platform, and the executable inspected.
///
BOOST_AUTO_TEST_CASE(test_system_privileges_can_be_read) {
    ECF_NAME_THIS_TEST();

    SystemPrivileges privileges;
    const auto ids = privileges.user_ids();
    BOOST_CHECK_EQUAL(ids.effective, ::geteuid());
    BOOST_CHECK_EQUAL(ids.real, ::getuid());
#if defined(__linux__)
    BOOST_CHECK(privileges.is_linux());
#else
    BOOST_CHECK(!privileges.is_linux());
    BOOST_CHECK(!privileges.identity_capabilities_permitted());
    BOOST_CHECK(holds(check_startup_privileges(privileges).value_or(""), "Linux"));
#endif
    // The supplementary groups, as getgroups() lists them
    const auto groups = privileges.supplementary_groups();
    BOOST_CHECK_EQUAL(static_cast<int>(groups.size()), ::getgroups(0, nullptr));
    const auto executable = privileges.executable();
    BOOST_CHECK(!executable.path.empty());
    BOOST_CHECK(S_ISREG(executable.mode));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
