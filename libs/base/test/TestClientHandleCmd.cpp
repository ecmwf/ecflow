// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "TestHelper.hpp"
#include "ecflow/base/cts/user/ClientHandleCmd.hpp"
#include "ecflow/base/cts/user/OrderNodeCmd.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

// The client handle commands do not change state & modify change number, hence need to bypass these checks
static bool bypass_state_modify_change_check = false;

namespace {

///
/// Provides the log for each test case in the suite, since the commands under test report their activity to it.
///
struct LogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_client_handle_cmd.log"};
};

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE_WITH(T_ClientHandleCmd, LogFixture)

///
/// @brief Verifies that handles can be registered on a server without suites, and that dropping, auto-adding, adding to
///        or removing from an unknown handle fails.
///
ECF_TEST_CASE(is_able_to_handle_cmd_empty_server) {
    std::vector<std::string> suite_names;
    suite_names.reserve(5);
    for (int i = 0; i < 5; i++) {
        suite_names.push_back("s" + ecf::convert_to<std::string>(i));
    }

    defs_ptr new_defs = Defs::create();

    // Register new handle on an EMPTY server. register the suite
    for (const auto& suite_name : suite_names) {
        std::vector<std::string> names;
        names.push_back(suite_name);
        TestHelper::invokeRequest(
            new_defs.get(), Cmd_ptr(new ClientHandleCmd(0, names, false)), bypass_state_modify_change_check);
    }

    // We should have 5 handle, 1,2,3,4,5

    // std::cout << "   expect failure when dropping(DROP_USER) on handle that does not exist, handle 6" << endl;
    TestHelper::invokeFailureRequest(new_defs.get(), Cmd_ptr(new ClientHandleCmd(6)));

    // std::cout << "   expect failure for auto add,on handle that does not exist, handle 6" << endl;
    TestHelper::invokeFailureRequest(new_defs.get(), Cmd_ptr(new ClientHandleCmd(6, true /* auto add */)));

    // std::cout << "   expect failure for ADD,on handle that does not exist, handle 6" << endl;
    TestHelper::invokeFailureRequest(new_defs.get(),
                                     Cmd_ptr(new ClientHandleCmd(6, suite_names, ClientHandleCmd::ADD)));

    // std::cout << "   expect failure for REMOVE, on handle that does not exist, handle 6" << endl;
    TestHelper::invokeFailureRequest(new_defs.get(),
                                     Cmd_ptr(new ClientHandleCmd(6, suite_names, ClientHandleCmd::REMOVE)));

    for (int handle = 1; handle < 6; handle++) {

        // std::cout << "   expect success for dropping handle " << handle << endl;
        TestHelper::invokeRequest(
            new_defs.get(), Cmd_ptr(new ClientHandleCmd(handle)), bypass_state_modify_change_check);

        // std::cout << "   expect failure for auto add,on handle that does not exist, handle " << handle << endl;
        TestHelper::invokeFailureRequest(new_defs.get(), Cmd_ptr(new ClientHandleCmd(6, true /* auto add */)));

        // std::cout << "   expect failure for ADD,on handle that does not exist, handle " << handle <<endl;
        TestHelper::invokeFailureRequest(new_defs.get(),
                                         Cmd_ptr(new ClientHandleCmd(6, suite_names, ClientHandleCmd::ADD)));

        // std::cout << "   expect failure for REMOVE, on handle that does not exist, handle " << handle << "\n" <<
        // endl;
        TestHelper::invokeFailureRequest(new_defs.get(),
                                         Cmd_ptr(new ClientHandleCmd(6, suite_names, ClientHandleCmd::REMOVE)));
    }
}

///
/// @brief Verifies that each registration of a suite creates one more client handle, and that dropping every handle
///        leaves none registered.
///
ECF_TEST_CASE(is_able_to_handle_cmd_register_and_drop) {
    std::vector<std::string> suite_names;
    suite_names.reserve(6);
    for (int i = 0; i < 5; i++) {
        suite_names.push_back("s" + ecf::convert_to<std::string>(i));
    }

    Defs defs;
    for (const auto& suite_name : suite_names) {
        defs.addSuite(Suite::create(suite_name));
    }

    // Register new handle
    for (size_t j = 0; j < suite_names.size(); j++) {
        std::vector<std::string> names;
        names.push_back(suite_names[j]);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new ClientHandleCmd(0, names, false)), bypass_state_modify_change_check);
        ECF_CHECKM(defs.client_suite_mgr().clientSuites().size() == j + 1,
                   {"Expected ", j + 1, " Client suites but found ", defs.client_suite_mgr().clientSuites().size()});
    }

    // Drop the handles. take a copy, since we about to delete clientSuites
    std::vector<ecf::ClientSuites> clientSuites = defs.client_suite_mgr().clientSuites();
    for (auto& clientSuite : clientSuites) {
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new ClientHandleCmd(clientSuite.handle())), bypass_state_modify_change_check);
    }
    ECF_CHECKM(defs.client_suite_mgr().clientSuites().empty(),
               {"Expected  no client handles, but found ", defs.client_suite_mgr().clientSuites().size()});
}

///
/// @brief Verifies that registering a new handle while dropping an existing one leaves the number of client handles
///        unchanged.
///
ECF_TEST_CASE(is_able_to_handle_cmd_register_with_drop) {
    std::vector<std::string> suite_names;
    suite_names.reserve(6);
    for (int i = 0; i < 5; i++) {
        suite_names.push_back("s" + ecf::convert_to<std::string>(i));
    }

    Defs defs;
    for (const auto& suite_name : suite_names) {
        defs.addSuite(Suite::create(suite_name));
    }

    // Register new handle
    for (size_t j = 0; j < suite_names.size(); j++) {
        std::vector<std::string> names;
        names.push_back(suite_names[j]);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new ClientHandleCmd(0, names, false)), bypass_state_modify_change_check);
        ECF_CHECKM(defs.client_suite_mgr().clientSuites().size() == j + 1,
                   {"Expected ", j + 1, " Client suites but found ", defs.client_suite_mgr().clientSuites().size()});
    }

    // Register new handle and drop existing handle at the same time. The number of registered should stay the same
    for (size_t j = 0; j < suite_names.size(); j++) {
        std::vector<std::string> names;
        names.push_back(suite_names[j]);
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new ClientHandleCmd(j + 1, names, false)), bypass_state_modify_change_check);
        ECF_CHECKM(defs.client_suite_mgr().clientSuites().size() == suite_names.size(),
                   {"Expected ",
                    suite_names.size(),
                    " Client suites but found ",
                    defs.client_suite_mgr().clientSuites().size()});
    }

    // Drop the handles. take a copy, since we about to delete clientSuites
    std::vector<ecf::ClientSuites> clientSuites = defs.client_suite_mgr().clientSuites();
    for (auto& clientSuite : clientSuites) {
        TestHelper::invokeRequest(
            &defs, Cmd_ptr(new ClientHandleCmd(clientSuite.handle())), bypass_state_modify_change_check);
    }
    ECF_CHECKM(defs.client_suite_mgr().clientSuites().empty(),
               {"Expected  no client handles, but found ", defs.client_suite_mgr().clientSuites().size()});
}

///
/// @brief Verifies that a handle with auto-add enabled receives the suites added later, and still lists them after they
///        are removed from the definition.
///
ECF_TEST_CASE(is_able_to_handle_cmd_auto_add) {
    std::vector<std::string> suite_names;
    suite_names.reserve(6);
    for (int i = 0; i < 5; i++) {
        suite_names.push_back("s" + std::to_string(i));
    }

    Defs defs;
    for (const auto& suite_name : suite_names) {
        defs.addSuite(Suite::create(suite_name));
    }

    // Register new handle, with no suites, but with auto add new suites
    std::vector<std::string> names;
    TestHelper::invokeRequest(
        &defs, Cmd_ptr(new ClientHandleCmd(0, names, false /* auto_add */)), bypass_state_modify_change_check);
    ECF_CHECKM(defs.client_suite_mgr().clientSuites().size() == 1,
               {"Expected 1 Client suites but found ", defs.client_suite_mgr().clientSuites().size()});
    ECF_CHECKM(defs.client_suite_mgr().clientSuites().front().auto_add_new_suites() == false,
               "Expected auto add to be disabled");

    // Now enable auto add
    TestHelper::invokeRequest(
        &defs,
        Cmd_ptr(new ClientHandleCmd(defs.client_suite_mgr().clientSuites().front().handle(), true /* auto add */)),
        bypass_state_modify_change_check);
    ECF_CHECKM(defs.client_suite_mgr().clientSuites().front().auto_add_new_suites(), "Expected auto add to be enabled");

    // now add new suite, they should get added to the new client handles
    names.clear();
    for (int i = 5; i < 10; i++) {
        names.push_back("s" + std::to_string(i));
    }
    for (const auto& name : names) {
        defs.addSuite(Suite::create(name));
    }

    std::vector<ecf::ClientSuites> clientSuites = defs.client_suite_mgr().clientSuites();
    std::vector<std::string> handle_suites;
    clientSuites[0].suites(handle_suites);
    ECF_CHECKM(handle_suites == names, "Expected suites to be automatically added to our handle");

    // Delete the suite s5,s6,s7,s8,s9
    for (int i = 5; i < 10; i++) {
        suite_ptr suite = defs.findSuite("s" + std::to_string(i));
        ECF_CHECKM(suite.get(), {"Failed to find suite s", i});
        suite->remove();
    }

    { // Even when suites have been removed, we still keep registered suite
      // These have to be explicitly deleted by the user
        std::vector<ecf::ClientSuites> clientSuites = defs.client_suite_mgr().clientSuites();
        std::vector<std::string> handle_suites;
        clientSuites[0].suites(handle_suites);
        ECF_CHECKM(handle_suites.size() == 5, {"Expected handle to have 5 suites but found", handle_suites.size()});
    }
}

///
/// @brief Verifies that adding suites to a handle and removing them updates its suites and flags it as changed, until
///        its definition is created.
///
ECF_TEST_CASE(is_able_to_handle_cmd_add_remove) {
    std::vector<std::string> suite_names;
    suite_names.reserve(6);
    for (int i = 0; i < 5; i++) {
        suite_names.push_back("s" + std::to_string(i));
    }

    defs_ptr defs = Defs::create();
    for (const auto& suite_name : suite_names) {
        defs->addSuite(Suite::create(suite_name));
    }
    std::vector<std::string> empty_vec;

    // Register new handle, with no suites,
    {
        TestHelper::invokeRequest(
            defs.get(), Cmd_ptr(new ClientHandleCmd(0, empty_vec, false)), bypass_state_modify_change_check);
        ECF_CHECKM(defs->client_suite_mgr().clientSuites().size() == 1,
                   {"Expected 1 Client suites but found ", defs->client_suite_mgr().clientSuites().size()});
        ECF_CHECKM(!defs->client_suite_mgr().handle_changed(1), "Expected No handle change, when no real suites added");

        defs_ptr created_defs = defs->client_suite_mgr().create_defs(1, defs); // clear the handle change
        ECF_CHECKM(created_defs, "Expected defs to be created");
        ECF_CHECKM(created_defs->suites().empty(), "Expected no suites");
        ECF_CHECKM(!defs->client_suite_mgr().handle_changed(1),
                   "Expected handle changed to be cleared after create_defs()");
    }

    // Now add suites to the existing handle, then check they match.
    std::vector<std::string> handle_suites;
    {
        TestHelper::invokeRequest(defs.get(),
                                  Cmd_ptr(new ClientHandleCmd(defs->client_suite_mgr().clientSuites().front().handle(),
                                                              suite_names,
                                                              ClientHandleCmd::ADD)),
                                  bypass_state_modify_change_check);
        defs->client_suite_mgr().clientSuites().front().suites(handle_suites);
        ECF_CHECKM(handle_suites == suite_names, "Expected suites to be added to our handle");
        ECF_CHECKM(defs->client_suite_mgr().handle_changed(1),
                   "Expected handle changed when adding new suites to our handle");

        defs_ptr created_defs = defs->client_suite_mgr().create_defs(1, defs); // clear the handle change
        ECF_CHECKM(created_defs, "Expected defs to be created");
        ECF_CHECKM(created_defs.get() == defs.get(),
                   "When *ALL* suites registered, the returned defs should be the same");
        ECF_CHECKM(created_defs->suites().size() == suite_names.size(), "Not all suites created");
    }

    // Now remove the suites from the handle
    {
        TestHelper::invokeRequest(defs.get(),
                                  Cmd_ptr(new ClientHandleCmd(defs->client_suite_mgr().clientSuites().front().handle(),
                                                              suite_names,
                                                              ClientHandleCmd::REMOVE)),
                                  bypass_state_modify_change_check);
        handle_suites.clear();
        defs->client_suite_mgr().clientSuites().front().suites(handle_suites);
        ECF_CHECKM(handle_suites == empty_vec, {"Expected no suites in our handle but found ", handle_suites.size()});
        ECF_CHECKM(defs->client_suite_mgr().handle_changed(1),
                   "Expected handle changed when adding new removing suites");

        defs_ptr created_defs = defs->client_suite_mgr().create_defs(1, defs); // clear the handle change
        ECF_CHECKM(created_defs, "Expected defs to be created");
        ECF_CHECKM(created_defs->suites().empty(), "Expected no suites");
        ECF_CHECKM(!defs->client_suite_mgr().handle_changed(1),
                   "Expected handle changed to be cleared after create_defs()");
    }
}

static bool check_ordering(Defs& defs) {
    // make sure order of suites in handles is the same as server order
    const auto& suites = defs.suites();
    std::vector<std::string> suite_names;
    for (const auto& i : suites) {
        suite_names.push_back(i->name());
    }

    // Drop the handles. take a copy, since we about to delete clientSuites
    std::vector<ecf::ClientSuites> clientSuites = defs.client_suite_mgr().clientSuites();
    for (auto& clientSuite : clientSuites) {
        std::vector<std::string> names;
        names.reserve(6);
        clientSuite.suites(names);
        if (names != suite_names) {
            return false;
        }
    }
    return true;
}

///
/// @brief Verifies that the suites of every handle follow the order of the server, after registration, each
///        OrderNodeCmd on a suite and the addition of a suite.
///
ECF_TEST_CASE(is_able_to_handle_suite_ordering) {
    // ensure order of suites in a handle is the same as server suites

    std::vector<std::string> suite_names;
    suite_names.reserve(6);
    for (int i = 0; i < 5; i++) {
        suite_names.push_back("s" + ecf::convert_to<std::string>(i));
    }

    Defs defs;
    for (const auto& suite_name : suite_names) {
        defs.addSuite(Suite::create(suite_name));
    }

    // Register 3 new handle
    TestHelper::invokeRequest(
        &defs, Cmd_ptr(new ClientHandleCmd(0, suite_names, true)), bypass_state_modify_change_check);
    TestHelper::invokeRequest(
        &defs, Cmd_ptr(new ClientHandleCmd(0, suite_names, true)), bypass_state_modify_change_check);
    TestHelper::invokeRequest(
        &defs, Cmd_ptr(new ClientHandleCmd(0, suite_names, true)), bypass_state_modify_change_check);
    ECF_CHECKM(defs.client_suite_mgr().clientSuites().size() == 3,
               {"Expected 3 Client suites but found ", defs.client_suite_mgr().clientSuites().size()});

    // After registration make sure ordering is the same
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after registration of handles");

    // Check ordering after OrderNodeCmd
    TestHelper::invokeRequest(&defs, Cmd_ptr(new OrderNodeCmd("/s0", NOrder::DOWN)));
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after NOrder::DOWN");

    TestHelper::invokeRequest(&defs, Cmd_ptr(new OrderNodeCmd("/s0", NOrder::UP)));
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after NOrder::UP");

    TestHelper::invokeRequest(&defs, Cmd_ptr(new OrderNodeCmd("/s0", NOrder::BOTTOM)));
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after NOrder::BOTTOM");

    TestHelper::invokeRequest(&defs, Cmd_ptr(new OrderNodeCmd("/s0", NOrder::TOP)));
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after NOrder::TOP");

    TestHelper::invokeRequest(&defs, Cmd_ptr(new OrderNodeCmd("/s0", NOrder::ALPHA)));
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after NOrder::ALPHA");

    // check ordering after adding new suites, notice we auto add new suites to all our handles
    defs.add_suite("sxx");
    ECF_CHECKM(check_ordering(defs), "Ordering not preserved after adding a new suite");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
