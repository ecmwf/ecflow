// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Foolproof)

ECF_TEST_SUITE(T_NodeExtern)

///
/// @brief Verifies that a family can be replaced from a partial suite, when its trigger refers to an extern node that
///        exists on the server.
///
ECF_TEST_CASE(test_e2e_use_extern_to_local_node_in_partial_suite) {
    /*
     * Description
     *
     * This test case verifies the declaration of extern 'local' nodes,
     * and ensure the correct handling of these extern objects belonging to partial suite definitions.
     *
     *
     * Requirements
     *
     * - ecFlow allows to replace a family from a partial suite definition, with triggers to an extern local node.
     *
     */

    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    {
        ECF_REQUIRE(server.ok());
        auto& s = server.value();
        ECF_CHECK(s.pid() > 0);
        ECF_CHECK(s.port().value() == port.value());
        ECF_CHECK(s.host().is_valid());
    }

    auto full_defs = MakeTestFile{}
                         .with(SpecificFileLocation{"suite.full.def", cwd})
                         .with(R"--(
suite user
  family experiment1
    task task
  endfamily
  family experiment2
    task task
  endfamily
endsuite;
)--"

                               )
                         .create();

    { // load the full suite definition
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{full_defs.path()});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --load:\n" << c.stdout_buffer);
    }

    auto partial_defs = MakeTestFile{}
                            .with(SpecificFileLocation{"suite.partial.def", cwd})
                            .with(R"--(
extern /user/experiment1/task
suite user
  family experiment2
    task task
      trigger /user/experiment1/task == complete
  endfamily
endsuite;
)--"

                                  )
                            .create();

    { // replace a specific family, from a partial suite definition using extern to refer to local node
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandReplace{partial_defs.path(), "/user/experiment2"});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --load:\n" << c.stdout_buffer);
    }
}

///
/// @brief Verifies that a family can be replaced from a partial suite, when its trigger refers to an extern variable of
///        a node that exists on the server.
///
ECF_TEST_CASE(test_e2e_use_extern_to_local_attribute_in_partial_suite) {
    /*
     * Description
     *
     * This test case verifies the declaration of extern attributes (e.g. variable) attached to 'local' nodes,
     * and ensure the correct handling of these extern objects belonging to partial suite definitions.
     *
     *
     * Requirements
     *
     * - ecFlow allows to replace a family from a partial suite definition, with triggers to an extern local node.
     *
     */

    using namespace ecf::test::scaffold;

    auto cwd = MakeDirectory{}.create();

    auto host = MakeHost{}.create();
    auto port = MakePort{}.with(AutomaticPortValue{}).create();

    const auto server = MakeServer{}.with(host).with(port).with(cwd).launch();
    {
        ECF_REQUIRE(server.ok());
        auto& s = server.value();
        ECF_CHECK(s.pid() > 0);
        ECF_CHECK(s.port().value() == port.value());
        ECF_CHECK(s.host().is_valid());
    }

    auto full_defs = MakeTestFile{}
                         .with(SpecificFileLocation{"suite.full.def", cwd})
                         .with(R"--(
suite user
  family experiment1
    task task
      edit VARIABLE 3145
  endfamily
  family experiment2
    task task
  endfamily
endsuite;
)--"

                               )
                         .create();

    { // load the full suite definition
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(RunClient::CommandLoad{full_defs.path()});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --load:\n" << c.stdout_buffer);
    }

    auto partial_defs = MakeTestFile{}
                            .with(SpecificFileLocation{"suite.partial.def", cwd})
                            .with(R"--(
extern /user/experiment1/task:VARIABLE
suite user
  family experiment2
    task task
      trigger /user/experiment1/task:VARIABLE == 3145
  endfamily
endsuite;
)--"

                                  )
                            .create();

    { // replace a specific family, from a partial suite definition using extern to refer to local node
        auto client = RunClient{}.with(host).with(port).with(cwd).execute(
            RunClient::CommandReplace{partial_defs.path(), "/user/experiment2"});
        ECF_REQUIRE(client.ok());
        auto& c = client.value();

        ECF_TEST_DBG("Output of --load:\n" << c.stdout_buffer);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
