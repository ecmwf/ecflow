// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>
#include <string>

#include "ecflow/core/File.hpp"
#include "ecflow/node/ClientSuiteMgr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

namespace {

defs_ptr load_defs(const std::string& path) {
    defs_ptr defs = std::make_shared<Defs>();
    std::string errorMsg, warningMsg;
    bool parse = defs->restore(path, errorMsg, warningMsg);
    ECF_CHECK(parse);
    return defs;
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_ClientSuiteMgr)

///
/// @brief Verifies that removing the client suites of a user drops all the handles of that user only, and throws when
///        the user has none.
///
ECF_TEST_CASE(test_client_suite_mgr_remove_user) {
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_client_suite_mgr_remove_user");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
    }

    std::vector<std::string> suites  = {"s1", "s2", "s3"};
    std::vector<std::string> suites1 = {"s1", "s2", "s3", "s4"};
    std::vector<std::string> names;

    ClientSuiteMgr mgr(&theDefs);

    unsigned int handle = mgr.create_client_suite(true, suites, "avi");
    ECF_CHECKM(mgr.valid_handle(handle), "Expected valid handle");
    ECF_CHECKM(handle == 1, {"Expected handle 1 but found ", handle});
    mgr.suites(handle, names);
    ECF_CHECKM(names == suites, "suite not as expected");
    ECF_CHECKM(mgr.clientSuites().size() == 1,
               {"Expected client suite of size 1 but found ", mgr.clientSuites().size()});

    names.clear();
    handle = mgr.create_client_suite(true, suites1, "avi");
    ECF_CHECKM(mgr.valid_handle(handle), "Expected valid handle");
    ECF_CHECKM(handle == 2, {"Expected handle 2 but found ", handle});
    mgr.suites(handle, names);
    ECF_CHECKM(names == suites1, "suite not as expected for handle_fred");
    ECF_CHECKM(mgr.clientSuites().size() == 2,
               {"Expected client suite of size 2 but found ", mgr.clientSuites().size()});

    names.clear();
    handle = mgr.create_client_suite(true, suites, "fred");
    ECF_CHECKM(mgr.valid_handle(handle), "Expected valid handle");
    ECF_CHECKM(handle == 3, {"Expected handle 3 but found ", handle});
    mgr.suites(handle, names);
    ECF_CHECKM(names == suites, "suite not as expected for handle_fred");
    ECF_CHECKM(mgr.clientSuites().size() == 3,
               {"Expected client suite of size 3 but found ", mgr.clientSuites().size()});

    mgr.remove_client_suites("avi"); // should remove two handles
    ECF_CHECKM(mgr.clientSuites().size() == 1,
               {"Expected client suite of size 1 but found ", mgr.clientSuites().size()});
    ECF_CHECK_THROW(mgr.remove_client_suites("avi"), std::runtime_error);

    mgr.remove_client_suites("fred");
    ECF_CHECKM(mgr.clientSuites().size() == 0,
               {"Expected client suite of size 0 but found ", mgr.clientSuites().size()});
    ECF_CHECK_THROW(mgr.remove_client_suites("fred"), std::runtime_error);
}

///
/// @brief Verifies that removing a client suite by handle drops only that handle, and throws when the handle no longer
///        exists.
///
ECF_TEST_CASE(test_client_suite_mgr_remove_handle) {
    Defs theDefs;
    {
        suite_ptr suite = theDefs.add_suite("test_client_suite_mgr_remove_handle");
        family_ptr fam  = suite->add_family("family");
        fam->add_task("t1");
    }

    std::vector<std::string> suites  = {"s1", "s2", "s3"};
    std::vector<std::string> suites1 = {"s1", "s2", "s3", "s4"};
    std::vector<std::string> names;

    ClientSuiteMgr mgr(&theDefs);

    unsigned int handle1 = mgr.create_client_suite(true, suites, "avi");
    ECF_CHECKM(mgr.valid_handle(handle1), "Expected valid handle");
    ECF_CHECKM(handle1 == 1, {"Expected handle 1 but found ", handle1});
    mgr.suites(handle1, names);
    ECF_CHECKM(names == suites, "suite not as expected");
    ECF_CHECKM(mgr.clientSuites().size() == 1,
               {"Expected client suite of size 1 but found ", mgr.clientSuites().size()});

    names.clear();
    unsigned int handle2 = mgr.create_client_suite(true, suites1, "avi");
    ECF_CHECKM(mgr.valid_handle(handle2), "Expected valid handle");
    ECF_CHECKM(handle2 == 2, {"Expected handle 2 but found ", handle2});
    mgr.suites(handle2, names);
    ECF_CHECKM(names == suites1, "suite not as expected for handle_fred");
    ECF_CHECKM(mgr.clientSuites().size() == 2,
               {"Expected client suite of size 2 but found ", mgr.clientSuites().size()});

    names.clear();
    unsigned int handle3 = mgr.create_client_suite(true, suites, "fred");
    ECF_CHECKM(mgr.valid_handle(handle3), "Expected valid handle");
    ECF_CHECKM(handle3 == 3, {"Expected handle 3 but found ", handle3});
    mgr.suites(handle3, names);
    ECF_CHECKM(names == suites, "suite not as expected for handle_fred");
    ECF_CHECKM(mgr.clientSuites().size() == 3,
               {"Expected client suite of size 3 but found ", mgr.clientSuites().size()});

    mgr.remove_client_suite(handle1);
    ECF_CHECKM(mgr.clientSuites().size() == 2,
               {"Expected client suite of size 2 but found ", mgr.clientSuites().size()});
    ECF_CHECK_THROW(mgr.remove_client_suite(handle1), std::runtime_error);

    mgr.remove_client_suite(handle2);
    ECF_CHECKM(mgr.clientSuites().size() == 1,
               {"Expected client suite of size 1 but found ", mgr.clientSuites().size()});
    ECF_CHECK_THROW(mgr.remove_client_suite(handle2), std::runtime_error);

    mgr.remove_client_suite(handle3);
    ECF_CHECKM(mgr.clientSuites().size() == 0,
               {"Expected client suite of size 0 but found ", mgr.clientSuites().size()});
    ECF_CHECK_THROW(mgr.remove_client_suite(handle3), std::runtime_error);
}

///
/// @brief Verifies that building definitions for a dropped handle reports a recoverable error.
///
ECF_TEST_CASE(test_create_defs_rejects_dropped_handle) {
    auto defs = Defs::create();
    defs->add_suite("s1");
    auto& mgr         = defs->client_suite_mgr();
    const auto handle = mgr.create_client_suite(false, {"s1"}, "reader");
    ECF_REQUIRE(mgr.create_defs(handle, defs));

    mgr.remove_client_suite(handle);
    const auto reports_missing_handle = [handle](const std::runtime_error& error) {
        const std::string message = error.what();
        return message.find("handle(" + std::to_string(handle) + ") does not exist in server") != std::string::npos &&
               message.find("re-register suites") != std::string::npos;
    };
    ECF_CHECK_EXCEPTION(mgr.create_defs(handle, defs), std::runtime_error, reports_missing_handle);

    unsigned int state_change_no  = 0;
    unsigned int modify_change_no = 0;
    ECF_CHECK_EXCEPTION(
        mgr.max_change_no(handle, state_change_no, modify_change_no), std::runtime_error, reports_missing_handle);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(T_ClientSuiteMgr_SuiteReplacement)

auto path   = File::test_data("libs/node/test/data/replace.txt", "libs/node");
auto user   = std::string("someuser");
auto suites = std::vector<std::string>{"aa", "bb"};

std::string errormsg;

///
/// @brief Verifies that, with auto-add, replacing a suite that is not registered leaves two suites visible to the
///        client.
///
ECF_TEST_CASE(test_suite_filter_replace_filtered_suite_with_auto_add) {
    auto defs = load_defs(path);
    ECF_CHECK_EQUAL(defs->suites().size(), std::size_t{3});

    auto handle = defs->client_suite_mgr().create_client_suite(true, suites, user);

    { // access filtered suites, before replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }

    { // replace suite
        auto another = load_defs(path);
        defs->replaceChild("/xx", another, true, false, errormsg);
    }

    { // access filtered suites, after replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }
}

///
/// @brief Verifies that, with auto-add, replacing a registered suite leaves two suites visible to the client.
///
ECF_TEST_CASE(test_suite_filter_replace_selected_suite_with_auto_add) {
    auto defs = load_defs(path);
    ECF_CHECK_EQUAL(defs->suites().size(), std::size_t{3});

    auto handle = defs->client_suite_mgr().create_client_suite(true, suites, user);

    { // access filtered suites, before replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }

    { // replace suite
        auto another = load_defs(path);
        defs->replaceChild("/aa", another, true, false, errormsg);
    }

    { // access filtered suites, after replace
        auto& mng     = defs->client_suite_mgr();
        auto filtered = mng.create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }
}

///
/// @brief Verifies that, without auto-add, replacing a suite that is not registered leaves two suites visible to the
///        client.
///
ECF_TEST_CASE(test_suite_filter_replace_filtered_suite_without_auto_add) {
    auto defs = load_defs(path);
    ECF_CHECK_EQUAL(defs->suites().size(), std::size_t{3});

    auto handle = defs->client_suite_mgr().create_client_suite(false, suites, user);

    { // access filtered suites, before replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }

    { // replace suite
        auto another = load_defs(path);
        defs->replaceChild("/xx", another, true, false, errormsg);
    }

    { // access filtered suites, after replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }
}

///
/// @brief Verifies that, without auto-add, replacing a registered suite leaves two suites visible to the client.
///
ECF_TEST_CASE(test_suite_filter_replace_selected_suite_without_auto_add) {
    auto defs = load_defs(path);
    ECF_CHECK_EQUAL(defs->suites().size(), std::size_t{3});

    auto handle = defs->client_suite_mgr().create_client_suite(false, suites, user);

    { // access filtered suites, before replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }

    { // replace suite
        auto another = load_defs(path);
        defs->replaceChild("/aa", another, true, false, errormsg);
    }

    { // access filtered suites, after replace
        auto& mng     = defs->client_suite_mgr();
        auto filtered = mng.create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }
}

///
/// @brief Verifies that, with auto-add, a suite that is deleted and added again becomes visible to the client, although
///        it was not registered.
///
ECF_TEST_CASE(test_suite_filter_delete_and_add_filtered_suite_with_auto_add) {
    auto defs = load_defs(path);
    ECF_CHECK_EQUAL(defs->suites().size(), std::size_t{3});

    auto handle = defs->client_suite_mgr().create_client_suite(true, suites, user);

    { // access filtered suites, before replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{2});
    }

    { // delete suite
        auto deleting = defs->findAbsNode("/xx");
        defs->deleteChild(deleting.get());
    }

    { // add suite
        auto local  = load_defs(path);
        auto adding = local->findSuite("xx");
        adding->set_defs(nullptr); // detach suite from 'local' defs, so it can be added to 'defs'
        defs->addSuite(adding, 0);
    }

    { // access filtered suites, after replace
        auto filtered = defs->client_suite_mgr().create_defs(handle, defs);
        ECF_CHECK_EQUAL(filtered->suites().size(), std::size_t{3});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
