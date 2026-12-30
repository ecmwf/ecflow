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
#include <utility>
#include <vector>

#include "ecflow/core/os/AccountDatabase.hpp"
#include "ecflow/core/os/AccountLookup.hpp"
#include "ecflow/core/os/PersonaEligibility.hpp"
#include "ecflow/test/scaffold/FakeAccountDatabase.hpp"
#include "ecflow/test/scaffold/FakePrivileges.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf::os;
using ecf::test::scaffold::FakeAccountDatabase;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_AccountDatabase)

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
    ECF_CHECKM(!result.ok(), {"Expected '", user, "' to be refused"});
    if (!result.ok()) {
        ECF_CHECKM(result.reason().find(expected_in_reason) != std::string::npos,
                   {"Unexpected reason: ", result.reason()});
        ECF_CHECKM(result.reason().find(user) != std::string::npos,
                   {"The reason should name the user: ", result.reason()});
    }
}

} // namespace

///
/// @brief Verifies that the system account database finds the account running the tests with its identifiers and home
///        directory, and lists its primary group first.
///
ECF_TEST_CASE(test_system_lookup_of_current_login) {
    auto expected = current_account();
    if (!expected) {
        ECF_TEST_MESSAGE("Skipped: the current user has no entry in the account database");
        return;
    }

    SystemAccountDatabase db;
    const auto found = db.find_user(expected->name);
    ECF_REQUIRE(found.has_value());
    const Account account = found.value_or(Account{});
    ECF_CHECK_EQUAL(account.name, expected->name);
    ECF_CHECK_EQUAL(account.uid, expected->uid);
    ECF_CHECK_EQUAL(account.gid, expected->gid); // the recorded primary group, not the process group
    ECF_CHECK_EQUAL(account.home, expected->home);

    auto groups = db.groups_of(account);
    ECF_REQUIRE(!groups.empty());
    ECF_CHECK_EQUAL(groups.front(), account.gid);
}

///
/// @brief Verifies that the system account database finds root with the user identifier 0, and finds nothing for a user
///        that does not exist.
///
ECF_TEST_CASE(test_system_lookup_of_root_and_unknown) {
    SystemAccountDatabase db;
    const auto root = db.find_user("root");
    ECF_CHECK(root.has_value() && root->uid == 0U);

    ECF_CHECK(!db.find_user("ecflow-no-such-user-0815").has_value());
}

///
/// @brief A group id beyond the range of int (nobody, on macOS) is listed like any other.
///
ECF_TEST_CASE(test_system_groups_of_a_high_group_id) {
    // A group id beyond the range of int (nobody, on macOS: 4294967294) is listed like any other
    SystemAccountDatabase db;
    const auto nobody = db.find_user("nobody");
    if (!nobody || nobody->gid <= static_cast<gid_t>(INT_MAX)) {
        ECF_TEST_MESSAGE("Skipped: no account nobody with a group id beyond the range of int");
        return;
    }
    const auto groups = db.groups_of(*nobody);
    ECF_REQUIRE(!groups.empty());
    ECF_CHECK_EQUAL(groups.front(), nobody->gid);
}

///
/// @brief Verifies that root, an unknown user and the account of the server are refused as a Persona, while the current
///        account is accepted when the server runs under another account.
///
ECF_TEST_CASE(test_eligibility_with_system_accounts) {
    SystemAccountDatabase db;
    check_refused(PersonaEligibility(db, some_other_server_uid), "root", "superuser");
    check_refused(PersonaEligibility(db, some_other_server_uid), "ecflow-no-such-user-0815", "unknown");

    // The checks below use the current account, which must be an ordinary named account (not so in some containers)
    auto account = current_account();
    if (!account || account->uid == 0) {
        ECF_TEST_MESSAGE("Skipped: the current user is the superuser, or has no entry in the account database");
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
        ECF_REQUIREM(result.ok(), (result.ok() ? std::string() : result.reason()));
        ECF_CHECK_EQUAL(result.value().user, account->name);
        ECF_CHECK_EQUAL(result.value().uid, account->uid);
        ECF_CHECK_EQUAL(result.value().gid, account->gid);
    }
}

///
/// @brief Verifies that an eligible user resolves to its identifiers, home, shell and groups, with the primary group
///        first and no duplicates, and that an unknown user is refused.
///
ECF_TEST_CASE(test_eligibility_resolves_the_identity) {
    // R-EXE-0570: the identity holds the primary group and the supplementary groups of the account
    FakeAccountDatabase db;
    db.add_user("alice", 1001, 2001, {3000, 2001, 3001});
    PersonaEligibility eligibility(db, 999);

    const auto resolved = eligibility.check("alice");
    ECF_REQUIRE(resolved.ok());
    ECF_CHECK_EQUAL(resolved.value().user, "alice");
    ECF_CHECK_EQUAL(resolved.value().uid, 1001u);
    ECF_CHECK_EQUAL(resolved.value().gid, 2001u);
    ECF_CHECK(resolved.value().groups == (std::vector<gid_t>{2001, 3000, 3001})); // primary first, no duplicate
    ECF_CHECK_EQUAL(resolved.value().home, "/home/alice");
    ECF_CHECK_EQUAL(resolved.value().shell, "/bin/sh");

    // R-EXE-0590: an account that does not exist
    check_refused(eligibility, "bob", "unknown");
}

///
/// @brief Verifies that every account with the user identifier 0, or with the one of the server, is refused as a
///        Persona whatever its name.
///
ECF_TEST_CASE(test_eligibility_refuses_superuser_and_server_account) {
    // R-EXE-0600 and R-EXE-0610
    FakeAccountDatabase db;
    db.add_user("root", 0, 0).add_user("ecflow", 500, 500).add_user("toor", 0, 500).add_user("alias", 500, 501);
    PersonaEligibility eligibility(db, 500);

    check_refused(eligibility, "root", "superuser");
    check_refused(eligibility, "toor", "superuser"); // any name with uid 0
    check_refused(eligibility, "ecflow", "server account");
    check_refused(eligibility, "alias", "server account"); // any name with the uid of the server
}

///
/// @brief The default Persona must be eligible as any Persona, and share no group with the server: neither its real or
///        effective group id nor a supplementary group, through the primary or a supplementary group of the account
///        (R-CFG-1140, R-CFG-1150).
///
ECF_TEST_CASE(test_default_persona_is_checked_with_the_groups_of_the_server) {
    FakeAccountDatabase db;
    db.add_user("ecflow-default", 2000, 2000)
        .add_user("in-primary", 2001, 1000)               // the real and effective group of the server
        .add_user("in-effective", 2002, 2002, {1001})     // the effective group of the server, below
        .add_user("in-supplementary", 2003, 2003, {1500}) // a supplementary group of the server
        .add_user("elsewhere", 2004, 2004, {3000, 3001})
        .add_user("root", 0, 0)
        .add_user("ecflow", 1000, 1000);
    ecf::test::scaffold::FakePrivileges privileges;
    privileges.ids           = {1000, 1000, 1000};
    privileges.gids          = {1000, 1001, 1001};
    privileges.supplementary = {1500};

    ECF_CHECK(!check_default_persona("ecflow-default", db, privileges).has_value());
    ECF_CHECK(!check_default_persona("elsewhere", db, privileges).has_value());
    for (const auto& [user, expected] :
         std::vector<std::pair<std::string, std::string>>{{"in-primary", "in the group 1000 of the server"},
                                                          {"in-effective", "in the group 1001 of the server"},
                                                          {"in-supplementary", "in the group 1500 of the server"},
                                                          {"root", "superuser"},
                                                          {"ecflow", "server account"},
                                                          {"nosuchaccount", "unknown account"}}) {
        const auto reason = check_default_persona(user, db, privileges);
        ECF_REQUIREM(reason.has_value(), user);
        const std::string text = reason.value_or("");
        ECF_CHECKM(text.find(expected) != std::string::npos, text);
        ECF_CHECKM(text.find("The default Persona cannot be used") == 0, text);
    }

    // The account database, or the groups, cannot be read: an error, not an acceptance
    db.fail_lookups(true, false);
    ECF_CHECK_THROW(check_default_persona("ecflow-default", db, privileges), std::runtime_error);
}

///
/// @brief Verifies that an account lookup doubles its buffer after each ERANGE until the entry fits, and then returns
///        the entry.
///
ECF_TEST_CASE(test_lookup_grows_the_buffer) {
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
    ECF_CHECK_EQUAL(detail::lookup_with_growing_buffer(function, "alice", entry, result, buffer), 0);
    ECF_CHECK(result == &entry);
    ECF_CHECK(sizes == (std::vector<std::size_t>{1024, 2048, 4096}));
}

///
/// @brief Verifies that an account lookup always reporting ERANGE throws once the largest permitted buffer has been
///        tried.
///
ECF_TEST_CASE(test_lookup_buffer_is_bounded) {
    // A lookup always reporting ERANGE fails once the largest buffer was tried
    std::size_t largest = 0;
    auto function       = [&largest](const char*, int*, char*, std::size_t size, int**) {
        largest = std::max(largest, size);
        return ERANGE;
    };
    int entry   = 0;
    int* result = nullptr;
    std::vector<char> buffer(1024);
    ECF_CHECK_THROW(detail::lookup_with_growing_buffer(function, "alice", entry, result, buffer), std::runtime_error);
    ECF_CHECK_EQUAL(largest, detail::max_lookup_buffer_size);
}

///
/// @brief Verifies that 0 and ENOENT indicate a missing account, that EIO, EMFILE and ENOMEM do not, and that a failed
///        lookup returns EIO unchanged.
///
ECF_TEST_CASE(test_lookup_errors_are_classified) {
    ECF_CHECK(detail::is_not_found(0));
    ECF_CHECK(detail::is_not_found(ENOENT));
    ECF_CHECK(!detail::is_not_found(EIO));
    ECF_CHECK(!detail::is_not_found(EMFILE));
    ECF_CHECK(!detail::is_not_found(ENOMEM));

    // A failure of the lookup itself is returned as it is, not taken for a missing name
    auto failing = [](const char*, int*, char*, std::size_t, int** result) {
        *result = nullptr;
        return EIO;
    };
    int entry   = 0;
    int* result = nullptr;
    std::vector<char> buffer(64);
    ECF_CHECK_EQUAL(detail::lookup_with_growing_buffer(failing, "alice", entry, result, buffer), EIO);
    ECF_CHECK(result == nullptr);
}

///
/// @brief An unavailable database is an error, not an unknown account: a failed lookup of the user and a failed listing
///        of its groups both reach the caller of the eligibility.
///
ECF_TEST_CASE(test_unavailable_database_is_an_error) {
    FakeAccountDatabase db;
    db.add_user("alice", 1001, 2001, {3000});
    PersonaEligibility eligibility(db, 999);
    ECF_REQUIRE(eligibility.check("alice").ok());

    db.fail_lookups(true, false);
    ECF_CHECK_THROW(static_cast<void>(eligibility.check("alice")), std::runtime_error);
    ECF_CHECK_THROW(static_cast<void>(eligibility.check("bob")), std::runtime_error);

    db.fail_lookups(false, true); // the user is found, the listing of its groups fails
    ECF_CHECK_THROW(static_cast<void>(eligibility.check("alice")), std::runtime_error);
}

///
/// @brief The database of the system reports a failure of its lookups as an error, and a missing user as none.
///
ECF_TEST_CASE(test_system_database_reports_failed_lookups) {
    SystemAccountDatabase::Functions failing;
    failing.getpwnam_r = [](const char*, passwd*, char*, std::size_t, passwd** result) {
        *result = nullptr;
        return EIO;
    };
    failing.getgrouplist =
        [](const char*, SystemAccountDatabase::group_id_t, SystemAccountDatabase::group_id_t*, int*) { return -1; };
    const SystemAccountDatabase db(failing);
    ECF_CHECK_EXCEPTION(static_cast<void>(db.find_user("alice")), std::runtime_error, [](const std::runtime_error& e) {
        return std::string(e.what()).find("Could not look up the user 'alice'") != std::string::npos;
    });
    ECF_CHECK_THROW(static_cast<void>(db.groups_of(Account{"alice", 1001, 2001, "/home/alice", "/bin/sh"})),
                    std::runtime_error);

    SystemAccountDatabase::Functions missing;
    missing.getpwnam_r = [](const char*, passwd*, char*, std::size_t, passwd** result) {
        *result = nullptr;
        return 0;
    };
    ECF_CHECK(!SystemAccountDatabase(missing).find_user("alice").has_value());
}

///
/// @brief Verifies that the listing of groups is retried with a larger capacity until it fits, and gives the primary
///        group first and each other group once.
///
ECF_TEST_CASE(test_group_list_grows) {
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
    ECF_CHECK_EQUAL(calls, 2); // 64, then 128
    // The primary group first, then each supplementary group once, in the order listed
    std::vector<unsigned> expected{7u};
    for (unsigned id : all) {
        if (std::find(expected.begin(), expected.end(), id) == expected.end()) {
            expected.push_back(id);
        }
    }
    ECF_CHECK_EQUAL(expected.size(), 99U); // the primary group, and 1000 to 1098 but 1050
    ECF_CHECK(groups == expected);
}

///
/// @brief The listing of groups follows the size reported by the system, saturated at the bound.
///
ECF_TEST_CASE(test_group_list_honours_the_size_reported) {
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
    ECF_CHECK(capacities == (std::vector<int>{64, 40000, 65536})); // the size reported, then saturated at the bound
    std::vector<unsigned> expected{7u}; // the primary group, then the 40002 listed: 5000 to 45001
    for (unsigned id = 5000; id <= 45001; ++id) {
        expected.push_back(id);
    }
    ECF_CHECK(groups == expected);
}

///
/// @brief Verifies that the listing of groups throws when it still fails at the largest capacity, and at once when the
///        size reported exceeds that capacity.
///
ECF_TEST_CASE(test_group_list_is_bounded) {
    // A listing that always fails stops at the bound
    std::vector<int> capacities;
    auto function = [&](const char*, unsigned, unsigned*, int* count) {
        capacities.push_back(*count);
        return -1;
    };
    ECF_CHECK_THROW(detail::list_groups<unsigned>(function, "alice", 7u), std::runtime_error);
    ECF_REQUIRE(!capacities.empty());
    ECF_CHECK_EQUAL(capacities.back(), 65536);

    // A listing reporting a size beyond the bound stops at once
    int calls      = 0;
    auto excessive = [&](const char*, unsigned, unsigned*, int* count) {
        ++calls;
        *count = 70000;
        return -1;
    };
    ECF_CHECK_THROW(detail::list_groups<unsigned>(excessive, "alice", 7u), std::runtime_error);
    ECF_CHECK_EQUAL(calls, 1);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
