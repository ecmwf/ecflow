// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/task/CompleteCmd.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_ClientRetry)

const ClientToServerCmd& ping = CtsCmd(CtsCmd::Api::PING);
const ClientToServerCmd& task = CompleteCmd("/path/to/task", "password", "rid", 1);
const ClientToServerCmd& user = CtsCmd(CtsCmd::Api::RESTART_SERVER);

ECF_TEST_CASE(test_client_does_not_retry_ping_command) {
    ClientInvoker client;
    ECF_CHECK(client.is_not_retrying(ping));
}

ECF_TEST_CASE(test_client_does_not_retry_user_command_by_default) {
    ClientInvoker client;
    ECF_CHECK(client.is_not_retrying(user));
}

ECF_TEST_CASE(test_client_does_not_retry_when_denied_is_set) {
    using namespace ecf::test::scaffold;

    WithTestEnvironmentVariable env_var(ecf::environment::ECF_DENIED, "true");
    ClientInvoker client;
    ECF_CHECK(client.is_not_retrying(ping));
    ECF_CHECK(client.is_not_retrying(task));
    ECF_CHECK(client.is_not_retrying(user));
}

ECF_TEST_CASE(test_client_does_not_retry_when_testing_is_set) {
    ClientInvoker client;
    client.taskPath("/path/to/task"); // This effectively sets the testing mode
    ECF_CHECK(client.is_not_retrying(ping));
    ECF_CHECK(client.is_not_retrying(task));
    ECF_CHECK(client.is_not_retrying(user));
}

ECF_TEST_CASE(test_client_retries_task_command_by_default) {
    ClientInvoker client;
    ECF_CHECK(!client.is_not_retrying(task));
}

ECF_TEST_CASE(test_client_follows_host_file_policy) {
    using namespace ecf::test::scaffold;

    {
        WithTestEnvironmentVariable env_var(ecf::environment::ECF_HOSTFILE_POLICY, "task");

        ClientInvoker client;
        ECF_CHECK(client.is_not_retrying(ping));
        ECF_CHECK(client.is_not_retrying(user));
        ECF_CHECK(!client.is_not_retrying(task));
    }

    {
        WithTestEnvironmentVariable env_var(ecf::environment::ECF_HOSTFILE_POLICY, "all");

        ClientInvoker client;
        ECF_CHECK(!client.is_not_retrying(ping));
        ECF_CHECK(!client.is_not_retrying(user));
        ECF_CHECK(!client.is_not_retrying(task));
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
