// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>
#include <vector>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_AlterRepeat)

namespace {

///
/// @brief Runs a command line against the server, as ecflow_client does.
///
int alter(ClientInvoker& client, const std::string& value, const std::string& path) {
    std::vector<std::string> args = {"ClientInvoker", "--alter=change", "repeat", value, path};
    return client.invoke(args);
}

Repeat repeat_of(ClientInvoker& client, const std::string& path) {
    ECF_REQUIREM(client.sync_local() == 0, {"sync failed\n", client.errorMsg()});
    auto node = client.defs()->findAbsNode(path);
    ECF_REQUIRE(node);
    return node->repeat();
}

} // namespace

///
/// @brief Verifies that --alter=change repeat accepts the options --begin, --end, --step and --current as in the help
///        examples, and that a refused zero step changes nothing.
///
ECF_TEST_CASE(help_examples_of_change_repeat) {
    InvokeServer server("Client:: ...help_examples_of_change_repeat:", AvailablePort{});
    ECF_REQUIREM(server.server_started(), {"Server failed to start on ", server.host(), ":", server.port()});

    ClientInvoker client(server.host(), server.port());
    auto defs = Defs::create();
    defs->add_suite("s")->add_family("f")->addRepeat(RepeatDate("YMD", 20250101, 20251231, 1));
    ECF_REQUIREM(client.load(defs) == 0, {"load failed\n", client.errorMsg()});

    // The examples of --help alter, in an order valid for the same Repeat
    ECF_REQUIREM(alter(client, "--begin 20260101 --end 20261231", "/s/f") == 0, client.errorMsg());
    {
        const auto rep = repeat_of(client, "/s/f");
        ECF_CHECK_EQUAL(rep.start(), 20260101);
        ECF_CHECK_EQUAL(rep.end(), 20261231);
        ECF_CHECK_EQUAL(rep.value(), 20260101); // clamped into the new range
    }

    ECF_REQUIREM(alter(client, "20260115", "/s/f") == 0, client.errorMsg());
    ECF_CHECK_EQUAL(repeat_of(client, "/s/f").value(), 20260115);

    ECF_REQUIREM(alter(client, "--begin 20260101 --end 20261231 --current 20260115", "/s/f") == 0, client.errorMsg());
    ECF_CHECK_EQUAL(repeat_of(client, "/s/f").value(), 20260115);

    ECF_REQUIREM(alter(client, "--step 7", "/s/f") == 0, client.errorMsg());
    {
        const auto rep = repeat_of(client, "/s/f");
        ECF_CHECK_EQUAL(rep.step(), 7);
        ECF_CHECK_EQUAL(rep.value(), 20260115); // 14 days after the begin, on the new grid
    }

    // A refused change leaves the Repeat unchanged
    client.set_throw_on_error(false);
    ECF_CHECK(alter(client, "--step 0", "/s/f") != 0);
    ECF_CHECKM(client.errorMsg().find("the delta cannot be zero") != std::string::npos, client.errorMsg());
    client.set_throw_on_error(true);
    ECF_CHECK_EQUAL(repeat_of(client, "/s/f").step(), 7);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
