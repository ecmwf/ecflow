// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Foolproof)

ECF_TEST_SUITE(T_InLimit)

namespace {

// Suite definition used by tests that reference a limit in a dedicated family (/s/limits).
// The task under test lives at /s/f/t.
constexpr std::string_view k_suite_with_external_limit = R"--(
suite s
  family limits
    limit cpu 10
  endfamily
  family f
    task t
  endfamily
endsuite
)--";

// Suite definition for the test that references a limit local to the task's own family.
// Both the limit and the task live inside /s/f.
constexpr std::string_view k_suite_with_local_limit = R"--(
suite s
  family f
    limit cpu 10
    task t
  endfamily
endsuite
)--";

/// Assert that the server definition contains the expected node structure and that
/// no inlimit attribute is present on any node.
void check_initial_state(const ecf::test::scaffold::Host& host,
                         const ecf::test::scaffold::Port& port,
                         const ecf::test::scaffold::Directory& cwd) {
    using namespace ecf::test::scaffold;

    auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
    ECF_REQUIRE(client.ok());
    const auto& c = client.value();

    ECF_TEST_DBG("Output of --get (initial state):\n" << c.stdout_buffer);

    ECF_CHECK(c.stdout_contains("suite s"));
    ECF_CHECK(c.stdout_contains("limit cpu 10"));
    ECF_CHECK(c.stdout_contains("task t"));
    ECF_CHECK(!c.stdout_contains("inlimit"));
}

} // namespace

///
/// @brief Verifies that --alter add inlimit with a plain token count adds to a task an inlimit that references a limit
///        of another family.
///
ECF_TEST_CASE(test_alter_add_inlimit_normal) {
    using namespace ecf::test::scaffold;

    auto cwd  = MakeDirectory{}.create();
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIRE(server.ok());

    auto defs =
        MakeTestFile{}.with(SpecificFileLocation{"suite.inlimits.def", cwd}).with(k_suite_with_external_limit).create();
    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --load:\n" << client.value().stdout_buffer);
    }
    check_initial_state(host, port, cwd);

    { // Add the inlimit: ecflow_client --alter add inlimit /s/limits:cpu "1" /s/f/t
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandAlterAddInlimit{"/s/limits:cpu", "1", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter add inlimit:\n" << client.value().stdout_buffer);
    }
    { // Verify the inlimit is present
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("inlimit /s/limits:cpu"));
    }
}

///
/// @brief Verifies that --alter add inlimit with the value "2 -s" adds an inlimit of two tokens that applies to the
///        submission only.
///
ECF_TEST_CASE(test_alter_add_inlimit_submission) {
    using namespace ecf::test::scaffold;

    auto cwd  = MakeDirectory{}.create();
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIRE(server.ok());

    auto defs =
        MakeTestFile{}.with(SpecificFileLocation{"suite.inlimits.def", cwd}).with(k_suite_with_external_limit).create();
    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --load:\n" << client.value().stdout_buffer);
    }
    check_initial_state(host, port, cwd);

    { // Add the submission-limited inlimit: ecflow_client --alter add inlimit /s/limits:cpu "2 -s" /s/f/t
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandAlterAddInlimit{"/s/limits:cpu", "2 -s", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter add inlimit (submission):\n" << client.value().stdout_buffer);
    }
    { // Verify the submission-limited inlimit is present
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("inlimit -s /s/limits:cpu 2"));
    }
}

///
/// @brief Verifies that --alter add inlimit with the value "2 -n" adds an inlimit of two tokens that applies to the
///        node only.
///
ECF_TEST_CASE(test_alter_add_inlimit_node_only) {
    using namespace ecf::test::scaffold;

    auto cwd  = MakeDirectory{}.create();
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIRE(server.ok());

    auto defs =
        MakeTestFile{}.with(SpecificFileLocation{"suite.inlimits.def", cwd}).with(k_suite_with_external_limit).create();
    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --load:\n" << client.value().stdout_buffer);
    }
    check_initial_state(host, port, cwd);

    { // Add the node-only inlimit: ecflow_client --alter add inlimit /s/limits:cpu "2 -n" /s/f/t
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandAlterAddInlimit{"/s/limits:cpu", "2 -n", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter add inlimit (node only):\n" << client.value().stdout_buffer);
    }
    { // Verify the node-only inlimit is present
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get:\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("inlimit -n /s/limits:cpu 2"));
    }
}

///
/// @brief Verifies that --alter delete inlimit without a name removes the inlimit of a task that references a limit by
///        path, and keeps the limit itself.
///
ECF_TEST_CASE(test_alter_add_then_delete_inlimit) {
    using namespace ecf::test::scaffold;

    auto cwd  = MakeDirectory{}.create();
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIRE(server.ok());

    auto defs =
        MakeTestFile{}.with(SpecificFileLocation{"suite.inlimits.def", cwd}).with(k_suite_with_external_limit).create();
    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --load:\n" << client.value().stdout_buffer);
    }
    check_initial_state(host, port, cwd);

    { // Add the inlimit: ecflow_client --alter add inlimit /s/limits:cpu "5" /s/f/t
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandAlterAddInlimit{"/s/limits:cpu", "5", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter add inlimit:\n" << client.value().stdout_buffer);
    }
    { // Verify the inlimit is present
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get (after add):\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("inlimit /s/limits:cpu 5"));
    }
    { // Remove the inlimit: ecflow_client --alter delete inlimit /s/f/t
        auto client =
            RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandAlterDeleteInlimit{"/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter delete inlimit:\n" << client.value().stdout_buffer);
    }
    { // Verify the inlimit has been removed
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get (after delete):\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("suite s"));
        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("task t"));
        ECF_CHECK(!c.stdout_contains("inlimit"));
    }
}

///
/// @brief Verifies that an inlimit referencing a limit by name only, added with the option -s before the tokens, can be
///        added and then deleted without giving a name.
///
ECF_TEST_CASE(test_alter_add_then_delete_inlimit_without_path_to_associated_limit) {
    using namespace ecf::test::scaffold;

    auto cwd  = MakeDirectory{}.create();
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIRE(server.ok());

    auto defs =
        MakeTestFile{}.with(SpecificFileLocation{"suite.inlimits.def", cwd}).with(k_suite_with_local_limit).create();
    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --load:\n" << client.value().stdout_buffer);
    }
    check_initial_state(host, port, cwd);

    { // Add the inlimit: ecflow_client --alter add inlimit cpu "-s 5" /s/f/t
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandAlterAddInlimit{"cpu", "-s 5", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter add inlimit:\n" << client.value().stdout_buffer);
    }
    { // Verify the inlimit is present
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get (after add):\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("inlimit -s cpu 5"));
    }
    { // Remove the inlimit: ecflow_client --alter delete inlimit /s/f/t
        auto client =
            RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandAlterDeleteInlimit{"/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter delete inlimit:\n" << client.value().stdout_buffer);
    }
    { // Verify the inlimit has been removed
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get (after delete):\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("suite s"));
        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("task t"));
        ECF_CHECK(!c.stdout_contains("inlimit"));
    }
}

///
/// @brief Verifies that --alter delete inlimit with the name of the limit removes the matching inlimit from the task,
///        and keeps the limit itself.
///
ECF_TEST_CASE(test_alter_delete_inlimit_by_name_removes_inlimit) {
    using namespace ecf::test::scaffold;

    auto cwd  = MakeDirectory{}.create();
    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    ECF_REQUIRE(server.ok());

    auto defs =
        MakeTestFile{}.with(SpecificFileLocation{"suite.inlimits.def", cwd}).with(k_suite_with_local_limit).create();
    {
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{defs.path()});
        ECF_REQUIRE(client.ok());
    }
    check_initial_state(host, port, cwd);

    { // Add the inlimit (no path prefix — limit lives in the same family)
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandAlterAddInlimit{"cpu", "3", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter add inlimit:\n" << client.value().stdout_buffer);
    }
    { // Verify add worked
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        ECF_REQUIRE(client.value().stdout_contains("inlimit cpu 3"));

        ECF_TEST_DBG("Output of --get (after add):\n" << client.value().stdout_buffer);
    }
    { // Delete by name: ecflow_client --alter delete inlimit cpu /s/f/t
        auto client =
            RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandAlterDeleteInlimit{"cpu", "/s/f/t"});
        ECF_REQUIRE(client.ok());

        ECF_TEST_DBG("Output of --alter delete inlimit cpu:\n" << client.value().stdout_buffer);
    }
    { // Verify the inlimit has been removed
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandGet{});
        ECF_REQUIRE(client.ok());
        const auto& c = client.value();

        ECF_TEST_DBG("Output of --get (after delete):\n" << c.stdout_buffer);

        ECF_CHECK(c.stdout_contains("suite s"));
        ECF_CHECK(c.stdout_contains("limit cpu 10"));
        ECF_CHECK(c.stdout_contains("task t"));
        ECF_CHECK(!c.stdout_contains("inlimit"));
    }
}

ECF_TEST_SUITE_END() // T_InLimit

ECF_TEST_SUITE_END() // S_Foolproof
