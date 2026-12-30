// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>
#include <vector>

#include "MockServer.hpp"
#include "ecflow/base/ClientToServerRequest.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/stc/ServerToClientCmd.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/InLimit.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

///
/// Provides the log for each test case in the suite, since the command under test reports its activity to it.
///
struct CheckCmdLogFixture
{
    ecf::test::scaffold::TestLog test_log{"test_check_cmd.log"};
};

///
/// @brief Builds the definitions: suite s, with the tasks a and b, whose triggers reference nodes that do not exist.
///
/// @return The definitions.
///
defs_ptr make_defs() {
    auto defs  = Defs::create();
    auto suite = defs->add_suite("s");
    suite->add_task("a")->add_trigger("/s/missing_a == complete");
    suite->add_task("b")->add_trigger("/s/missing_b == complete");
    return defs;
}

///
/// @brief Checks the given paths on a mock server.
///
/// @param[in,out] server The server handling the request
/// @param[in] paths The paths to check
/// @param[out] failure The message of the error, when the request fails
/// @return The text of the reply; empty when the request fails.
///
std::string check(MockServer& server, const std::vector<std::string>& paths, std::string& failure) {
    ClientToServerRequest request;
    request.set_cmd(std::make_shared<PathsCmd>(PathsCmd::CHECK, paths));
    try {
        return request.handleRequest(&server)->get_string();
    }
    catch (const std::runtime_error& e) {
        failure = e.what();
    }
    return {};
}

} // namespace

ECF_TEST_SUITE(U_Base)

///
/// The command --check of a list of paths: every path is checked, whatever the result of the others.
///
ECF_TEST_SUITE_WITH(T_CheckCmd, CheckCmdLogFixture)

///
/// @brief Verifies that --check of several paths reports the errors of every node, and not only of the first.
///
ECF_TEST_CASE(test_check_reports_every_node_in_error) {
    auto defs = make_defs();
    MockServer server(defs);
    std::string failure;
    const auto reply = check(server, {"/s/a", "/s/b"}, failure);

    ECF_CHECKM(failure.empty(), failure);
    ECF_CHECKM(reply.find("missing_a") != std::string::npos, reply);
    ECF_CHECKM(reply.find("missing_b") != std::string::npos, reply);
}

///
/// @brief Verifies that --check with a path that does not exist fails, with an error that also holds the results of the
///        other nodes.
///
ECF_TEST_CASE(test_check_reports_a_missing_path_after_a_node_in_error) {
    auto defs = make_defs();
    MockServer server(defs);
    std::string failure;
    (void)check(server, {"/s/a", "/s/missing", "/s/b"}, failure);

    // The missing path fails the request, whose error also holds the results of the nodes checked
    ECF_CHECKM(failure.find("Could not find node at path '/s/missing'") != std::string::npos, failure);
    ECF_CHECKM(failure.find("missing_a") != std::string::npos, failure);
    ECF_CHECKM(failure.find("missing_b") != std::string::npos, failure);
}

///
/// @brief Verifies that --check gives the warnings after the errors, alone when there is no error, and also in the
///        failure for a missing path.
///
ECF_TEST_CASE(test_check_reports_the_warnings_of_every_node_after_the_errors) {
    // Task w refers to a limit that cannot be found, a warning; task a is in error
    auto defs = make_defs();
    defs->findSuite("s")->add_task("w")->addInLimit(InLimit("no_such_limit"));
    MockServer server(defs);

    {
        std::string failure;
        const auto reply = check(server, {"/s/w", "/s/a"}, failure);
        ECF_CHECKM(failure.empty(), failure);
        const auto error   = reply.find("missing_a");
        const auto warning = reply.find("no_such_limit");
        ECF_CHECKM(error != std::string::npos && warning != std::string::npos && error < warning, reply);
    }
    {
        // Warnings alone are the reply, as they are
        std::string failure;
        const auto reply = check(server, {"/s/w"}, failure);
        ECF_CHECKM(failure.empty(), failure);
        ECF_CHECKM(reply.rfind("Warning:", 0) == 0 && reply.find("no_such_limit") != std::string::npos, reply);
    }
    {
        // A missing path keeps the warnings of the others in its error
        std::string failure;
        (void)check(server, {"/s/w", "/s/missing"}, failure);
        ECF_CHECKM(failure.find("Could not find node at path '/s/missing'") != std::string::npos, failure);
        ECF_CHECKM(failure.find("no_such_limit") != std::string::npos, failure);
    }
}

///
/// @brief Verifies that --check of nodes without problems gives an empty reply.
///
ECF_TEST_CASE(test_check_of_valid_nodes_reports_nothing) {
    auto defs = Defs::create();
    defs->add_suite("s")->add_task("a");
    MockServer server(defs);
    std::string failure;
    const auto reply = check(server, {"/s", "/s/a"}, failure);

    ECF_CHECKM(failure.empty(), failure);
    ECF_CHECKM(reply.empty(), reply);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
