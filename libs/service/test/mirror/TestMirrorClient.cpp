// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/service/mirror/MirrorClient.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Mirror)

ECF_TEST_SUITE(T_MirrorClient)

///
/// @brief Verifies that a default-constructed mirror client can be created and destroyed without throwing.
///
ECF_TEST_CASE(can_create_default_mirror_client) {
    using namespace ecf::service::mirror;
    MirrorClient client;
    ECF_CHECK(true);
}

///
/// @brief Verifies that requesting a node status from an unreachable host throws an error reporting the failure to sync
///        the remote definition.
///
ECF_TEST_CASE(can_handle_getting_status_with_invalid_credentials) {
    using namespace ecf::service::mirror;
    MirrorClient client;

    ECF_CHECK_EXCEPTION(client.get_node_status("invalid_host", "1234", "/s1/f1/p1", true, "username", "password"),
                        std::runtime_error,
                        [](const std::runtime_error& e) {
                            return std::string(e.what()).find("failure to sync remote defs") != std::string::npos;
                        });
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
