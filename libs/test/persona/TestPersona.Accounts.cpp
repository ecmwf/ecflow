// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <initializer_list>

#include "PersonaEnvironment.hpp"

#if defined(__linux__)

    #include <algorithm>
    #include <grp.h>
    #include <pwd.h>
    #include <string>
    #include <vector>

    #include <boost/test/unit_test.hpp>

    #include "ecflow/core/os/AccountDatabase.hpp"
    #include "ecflow/core/os/PersonaEligibility.hpp"
    #include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::persona;

BOOST_AUTO_TEST_SUITE(S_Persona)

BOOST_AUTO_TEST_SUITE(T_Accounts)

///
/// @brief The test accounts are resolved from the account database of the system with their real groups, home and
///        shell (R-EXE-0570), and the eligibility refuses the superuser and the server account (R-EXE-0600,
///        R-EXE-0610) and an unknown account (R-EXE-0590).
///
BOOST_AUTO_TEST_CASE(test_accounts_resolved_from_the_system) {
    ECF_NAME_THIS_TEST();

    const ecf::os::SystemAccountDatabase db;
    const auto server_uid = ids_of(server_account).first;
    const ecf::os::PersonaEligibility eligibility(db, server_uid);
    // The ids copied at once: getgrnam returns static storage, overwritten by the next call
    const group* personas = ::getgrnam(supplementary_group.c_str());
    BOOST_REQUIRE(personas);
    const gid_t personas_gid = personas->gr_gid;
    const group* low         = ::getgrnam(low_group.c_str());
    BOOST_REQUIRE(low);
    const gid_t low_gid = low->gr_gid;

    for (const auto& account : {alice, bob}) {
        const passwd* expected = ::getpwnam(account.c_str());
        BOOST_REQUIRE(expected);
        const auto resolved = eligibility.check(account);
        BOOST_REQUIRE_MESSAGE(resolved.ok(), account);
        const auto& identity = resolved.value();
        BOOST_CHECK_EQUAL(identity.user, account);
        BOOST_CHECK_EQUAL(identity.uid, expected->pw_uid);
        BOOST_CHECK_EQUAL(identity.gid, expected->pw_gid);
        BOOST_CHECK_EQUAL(identity.home, std::string(expected->pw_dir));
        BOOST_CHECK_EQUAL(identity.shell, std::string(expected->pw_shell));
        // Exactly the memberships of the image, the primary group first: alice in her own group, in personas and in
        // users, bob in his own group only
        std::vector<gid_t> expected_groups{expected->pw_gid};
        if (account == alice) {
            expected_groups.push_back(personas_gid);
            expected_groups.push_back(low_gid);
        }
        BOOST_REQUIRE(!identity.groups.empty());
        BOOST_CHECK_EQUAL(identity.groups.front(), expected->pw_gid);
        auto groups = identity.groups;
        std::sort(groups.begin(), groups.end());
        std::sort(expected_groups.begin(), expected_groups.end());
        BOOST_CHECK_MESSAGE(groups == expected_groups, account << ": unexpected groups");
    }

    for (const auto& [account, reason] : std::initializer_list<std::pair<std::string, std::string>>{
             {server_account, "server account"}, {"root", "superuser"}, {"ecfnosuchaccount1958", "unknown"}}) {
        const auto refused = eligibility.check(account);
        BOOST_REQUIRE_MESSAGE(!refused.ok(), account);
        BOOST_CHECK_MESSAGE(refused.reason().find(reason) != std::string::npos, refused.reason());
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif // defined(__linux__)
