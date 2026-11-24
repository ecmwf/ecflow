// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <optional>
#include <pwd.h>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/AccountLookup.hpp"
#include "ecflow/core/os/PersonaEligibility.hpp"
#include "ecflow/test/scaffold/FakeAccountDatabase.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::os;
using ecf::test::scaffold::FakeAccountDatabase;

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_AccountDatabase)

namespace {

/// The account running the tests, when it has an entry in the account database (containers may run under a numeric
/// user without one)
std::optional<Account> current_account() {
    const passwd* pw = getpwuid(getuid());
    if (pw == nullptr) {
        return std::nullopt;
    }
    return Account{pw->pw_name, pw->pw_uid, pw->pw_gid, pw->pw_dir, pw->pw_shell};
}

constexpr uid_t some_other_server_uid = 4000000001; // not an account on the test hosts

void check_refused(const PersonaEligibility& eligibility,
                   const std::string& user,
                   const std::string& expected_in_reason) {
    const auto result = eligibility.check(user);
    BOOST_CHECK_MESSAGE(!result.ok(), "Expected '" << user << "' to be refused");
    if (!result.ok()) {
        BOOST_CHECK_MESSAGE(result.reason().find(expected_in_reason) != std::string::npos,
                            "Unexpected reason: " << result.reason());
        BOOST_CHECK_MESSAGE(result.reason().find(user) != std::string::npos,
                            "The reason should name the user: " << result.reason());
    }
}

} // namespace

BOOST_AUTO_TEST_CASE(test_system_lookup_of_current_login) {
    ECF_NAME_THIS_TEST();

    auto expected = current_account();
    if (!expected) {
        BOOST_TEST_MESSAGE("Skipped: the current user has no entry in the account database");
        return;
    }

    SystemAccountDatabase db;
    const auto found = db.find_user(expected->name);
    BOOST_REQUIRE(found.has_value());
    const Account account = found.value_or(Account{});
    BOOST_CHECK_EQUAL(account.name, expected->name);
    BOOST_CHECK_EQUAL(account.uid, expected->uid);
    BOOST_CHECK_EQUAL(account.gid, expected->gid); // the recorded primary group, not the process group
    BOOST_CHECK_EQUAL(account.home, expected->home);

    auto groups = db.groups_of(account);
    BOOST_REQUIRE(!groups.empty());
    BOOST_CHECK_EQUAL(groups.front(), account.gid);
}

BOOST_AUTO_TEST_CASE(test_system_lookup_of_root_and_unknown) {
    ECF_NAME_THIS_TEST();

    SystemAccountDatabase db;
    const auto root = db.find_user("root");
    BOOST_CHECK(root.has_value() && root->uid == 0U);

    BOOST_CHECK(!db.find_user("ecflow-no-such-user-0815").has_value());
}

///
/// @brief A group id beyond the range of int (nobody, on macOS) is listed like any other.
///
BOOST_AUTO_TEST_CASE(test_system_groups_of_a_high_group_id) {
    ECF_NAME_THIS_TEST();

    // A group id beyond the range of int (nobody, on macOS: 4294967294) is listed like any other
    SystemAccountDatabase db;
    const auto nobody = db.find_user("nobody");
    if (!nobody || nobody->gid <= static_cast<gid_t>(INT_MAX)) {
        BOOST_TEST_MESSAGE("Skipped: no account nobody with a group id beyond the range of int");
        return;
    }
    const auto groups = db.groups_of(*nobody);
    BOOST_REQUIRE(!groups.empty());
    BOOST_CHECK_EQUAL(groups.front(), nobody->gid);
}

BOOST_AUTO_TEST_CASE(test_eligibility_with_system_accounts) {
    ECF_NAME_THIS_TEST();

    SystemAccountDatabase db;
    check_refused(PersonaEligibility(db, some_other_server_uid), "root", "superuser");
    check_refused(PersonaEligibility(db, some_other_server_uid), "ecflow-no-such-user-0815", "unknown");

    // The checks below use the current account, which must be an ordinary named account (not so in some containers)
    auto account = current_account();
    if (!account || account->uid == 0) {
        BOOST_TEST_MESSAGE("Skipped: the current user is the superuser, or has no entry in the account database");
        return;
    }
    {
        // The current account runs the server: it cannot be a Persona
        PersonaEligibility eligibility(db, account->uid);
        check_refused(eligibility, account->name, "server account");
    }
    {
        // With another server account, the current account is an eligible Persona
        PersonaEligibility eligibility(db, some_other_server_uid);
        const auto result = eligibility.check(account->name);
        BOOST_REQUIRE_MESSAGE(result.ok(), (result.ok() ? std::string() : result.reason()));
        BOOST_CHECK_EQUAL(result.value().user, account->name);
        BOOST_CHECK_EQUAL(result.value().uid, account->uid);
        BOOST_CHECK_EQUAL(result.value().gid, account->gid);
    }
}

BOOST_AUTO_TEST_CASE(test_eligibility_resolves_the_identity) {
    ECF_NAME_THIS_TEST();

    // R-EXE-0570: the identity holds the primary group and the supplementary groups of the account
    FakeAccountDatabase db;
    db.add_user("alice", 1001, 2001, {3000, 2001, 3001});
    PersonaEligibility eligibility(db, 999);

    const auto resolved = eligibility.check("alice");
    BOOST_REQUIRE(resolved.ok());
    BOOST_CHECK_EQUAL(resolved.value().user, "alice");
    BOOST_CHECK_EQUAL(resolved.value().uid, 1001u);
    BOOST_CHECK_EQUAL(resolved.value().gid, 2001u);
    BOOST_CHECK(resolved.value().groups == (std::vector<gid_t>{2001, 3000, 3001})); // primary first, no duplicate
    BOOST_CHECK_EQUAL(resolved.value().home, "/home/alice");
    BOOST_CHECK_EQUAL(resolved.value().shell, "/bin/sh");

    // R-EXE-0590: an account that does not exist
    check_refused(eligibility, "bob", "unknown");
}

BOOST_AUTO_TEST_CASE(test_eligibility_refuses_superuser_and_server_account) {
    ECF_NAME_THIS_TEST();

    // R-EXE-0600 and R-EXE-0610
    FakeAccountDatabase db;
    db.add_user("root", 0, 0).add_user("ecflow", 500, 500).add_user("toor", 0, 500).add_user("alias", 500, 501);
    PersonaEligibility eligibility(db, 500);

    check_refused(eligibility, "root", "superuser");
    check_refused(eligibility, "toor", "superuser"); // any name with uid 0
    check_refused(eligibility, "ecflow", "server account");
    check_refused(eligibility, "alias", "server account"); // any name with the uid of the server
}

BOOST_AUTO_TEST_CASE(test_lookup_grows_the_buffer) {
    ECF_NAME_THIS_TEST();

    // A lookup reporting ERANGE until the buffer holds 4096 bytes
    std::vector<std::size_t> sizes;
    auto function = [&sizes](const char*, int* entry, char*, std::size_t size, int** result) {
        sizes.push_back(size);
        if (size < 4096) {
            return ERANGE;
        }
        *entry  = 42;
        *result = entry;
        return 0;
    };
    int entry   = 0;
    int* result = nullptr;
    std::vector<char> buffer(1024);
    BOOST_CHECK_EQUAL(detail::lookup_with_growing_buffer(function, "alice", entry, result, buffer), 0);
    BOOST_CHECK(result == &entry);
    BOOST_CHECK(sizes == (std::vector<std::size_t>{1024, 2048, 4096}));
}

BOOST_AUTO_TEST_CASE(test_lookup_buffer_is_bounded) {
    ECF_NAME_THIS_TEST();

    // A lookup always reporting ERANGE fails once the largest buffer was tried
    std::size_t largest = 0;
    auto function       = [&largest](const char*, int*, char*, std::size_t size, int**) {
        largest = std::max(largest, size);
        return ERANGE;
    };
    int entry   = 0;
    int* result = nullptr;
    std::vector<char> buffer(1024);
    BOOST_CHECK_THROW(detail::lookup_with_growing_buffer(function, "alice", entry, result, buffer), std::runtime_error);
    BOOST_CHECK_EQUAL(largest, detail::max_lookup_buffer_size);
}

BOOST_AUTO_TEST_CASE(test_lookup_errors_are_classified) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK(detail::is_not_found(0));
    BOOST_CHECK(detail::is_not_found(ENOENT));
    BOOST_CHECK(!detail::is_not_found(EIO));
    BOOST_CHECK(!detail::is_not_found(EMFILE));
    BOOST_CHECK(!detail::is_not_found(ENOMEM));

    // A failure of the lookup itself is returned as it is, not taken for a missing name
    auto failing = [](const char*, int*, char*, std::size_t, int** result) {
        *result = nullptr;
        return EIO;
    };
    int entry   = 0;
    int* result = nullptr;
    std::vector<char> buffer(64);
    BOOST_CHECK_EQUAL(detail::lookup_with_growing_buffer(failing, "alice", entry, result, buffer), EIO);
    BOOST_CHECK(result == nullptr);
}

///
/// @brief An unavailable database is an error, not an unknown account: a failed lookup of the user and a failed listing
///        of its groups both reach the caller of the eligibility.
///
BOOST_AUTO_TEST_CASE(test_unavailable_database_is_an_error) {
    ECF_NAME_THIS_TEST();

    FakeAccountDatabase db;
    db.add_user("alice", 1001, 2001, {3000});
    PersonaEligibility eligibility(db, 999);
    BOOST_REQUIRE(eligibility.check("alice").ok());

    db.fail_lookups(true, false);
    BOOST_CHECK_THROW(static_cast<void>(eligibility.check("alice")), std::runtime_error);
    BOOST_CHECK_THROW(static_cast<void>(eligibility.check("bob")), std::runtime_error);

    db.fail_lookups(false, true); // the user is found, the listing of its groups fails
    BOOST_CHECK_THROW(static_cast<void>(eligibility.check("alice")), std::runtime_error);
}

///
/// @brief The database of the system reports a failure of its lookups as an error, and a missing user as none.
///
BOOST_AUTO_TEST_CASE(test_system_database_reports_failed_lookups) {
    ECF_NAME_THIS_TEST();

    SystemAccountDatabase::Functions failing;
    failing.getpwnam_r = [](const char*, passwd*, char*, std::size_t, passwd** result) {
        *result = nullptr;
        return EIO;
    };
    failing.getgrouplist =
        [](const char*, SystemAccountDatabase::group_id_t, SystemAccountDatabase::group_id_t*, int*) { return -1; };
    const SystemAccountDatabase db(failing);
    BOOST_CHECK_EXCEPTION(
        static_cast<void>(db.find_user("alice")), std::runtime_error, [](const std::runtime_error& e) {
            return std::string(e.what()).find("Could not look up the user 'alice'") != std::string::npos;
        });
    BOOST_CHECK_THROW(static_cast<void>(db.groups_of(Account{"alice", 1001, 2001, "/home/alice", "/bin/sh"})),
                      std::runtime_error);

    SystemAccountDatabase::Functions missing;
    missing.getpwnam_r = [](const char*, passwd*, char*, std::size_t, passwd** result) {
        *result = nullptr;
        return 0;
    };
    BOOST_CHECK(!SystemAccountDatabase(missing).find_user("alice").has_value());
}

BOOST_AUTO_TEST_CASE(test_group_list_grows) {
    ECF_NAME_THIS_TEST();

    // A listing that fails until it can hold 100 groups, without reporting the size needed; it lists the primary group
    // among the others, and a supplementary group twice
    std::vector<unsigned> all(100);
    for (unsigned i = 0; i < all.size(); ++i) {
        all.at(i) = 1000 + i;
    }
    all.at(50)    = 7;
    all.at(99)    = 1000;
    int calls     = 0;
    auto function = [&](const char*, unsigned, unsigned* ids, int* count) {
        ++calls;
        if (*count < static_cast<int>(all.size())) {
            return -1;
        }
        std::copy(all.begin(), all.end(), ids);
        *count = static_cast<int>(all.size());
        return static_cast<int>(all.size());
    };
    auto groups = detail::list_groups<unsigned>(function, "alice", 7u);
    BOOST_CHECK_EQUAL(calls, 2); // 64, then 128
    // The primary group first, then each supplementary group once, in the order listed
    std::vector<unsigned> expected{7u};
    for (unsigned id : all) {
        if (std::find(expected.begin(), expected.end(), id) == expected.end()) {
            expected.push_back(id);
        }
    }
    BOOST_CHECK_EQUAL(expected.size(), 99U); // the primary group, and 1000 to 1098 but 1050
    BOOST_CHECK(groups == expected);
}

///
/// @brief The listing of groups follows the size reported by the system, saturated at the bound.
///
BOOST_AUTO_TEST_CASE(test_group_list_honours_the_size_reported) {
    ECF_NAME_THIS_TEST();

    // A listing that reports the size it needs, which grows by one at each call
    int needed = 40000;
    std::vector<int> capacities;
    auto function = [&](const char*, unsigned, unsigned* ids, int* count) {
        capacities.push_back(*count);
        if (*count < needed) {
            *count = needed++;
            return -1;
        }
        for (int i = 0; i < needed; ++i) {
            ids[i] = static_cast<unsigned>(5000 + i);
        }
        *count = needed;
        return needed;
    };
    auto groups = detail::list_groups<unsigned>(function, "alice", 7u);
    BOOST_CHECK(capacities == (std::vector<int>{64, 40000, 65536})); // the size reported, then saturated at the bound
    std::vector<unsigned> expected{7u}; // the primary group, then the 40002 listed: 5000 to 45001
    for (unsigned id = 5000; id <= 45001; ++id) {
        expected.push_back(id);
    }
    BOOST_CHECK(groups == expected);
}

BOOST_AUTO_TEST_CASE(test_group_list_is_bounded) {
    ECF_NAME_THIS_TEST();

    // A listing that always fails stops at the bound
    std::vector<int> capacities;
    auto function = [&](const char*, unsigned, unsigned*, int* count) {
        capacities.push_back(*count);
        return -1;
    };
    BOOST_CHECK_THROW(detail::list_groups<unsigned>(function, "alice", 7u), std::runtime_error);
    BOOST_REQUIRE(!capacities.empty());
    BOOST_CHECK_EQUAL(capacities.back(), 65536);

    // A listing reporting a size beyond the bound stops at once
    int calls      = 0;
    auto excessive = [&](const char*, unsigned, unsigned*, int* count) {
        ++calls;
        *count = 70000;
        return -1;
    };
    BOOST_CHECK_THROW(detail::list_groups<unsigned>(excessive, "alice", 7u), std::runtime_error);
    BOOST_CHECK_EQUAL(calls, 1);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
