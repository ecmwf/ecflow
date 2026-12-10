// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

BOOST_AUTO_TEST_SUITE(S_Client)

///
/// A request that the client refuses before sending it is diagnosed afresh: it reports no failure of the transport,
/// not even the failure of the previous request.
///
BOOST_AUTO_TEST_SUITE(T_ClientRefusedRequests)

BOOST_AUTO_TEST_CASE(test_requests_refused_by_the_client_report_no_transport_failure) {
    ECF_NAME_THIS_TEST();

    // Every ping goes to the port, over TCP, whatever the environment of the test: NO_ECF would make every request a
    // no-op, ECF_USER would refuse every request, and ECF_HOST_PROTOCOL would select another transport
    ecf::test::scaffold::WithoutTestEnvironmentVariable no_ecf("NO_ECF");
    ecf::test::scaffold::WithoutTestEnvironmentVariable user("ECF_USER");
    ecf::test::scaffold::WithoutTestEnvironmentVariable host_protocol("ECF_HOST_PROTOCOL");

    // Nothing listens on the port: each ping is refused
    auto port = ecf::test::scaffold::MakePort{}.with(ecf::test::scaffold::AutomaticPortValue{19000}).create();
    ClientInvoker client("127.0.0.1", ecf::convert_to<std::string>(port.value()));
    client.set_connection_attempts(1);
    client.set_retry_connection_period(std::chrono::milliseconds{100});

    // A child command finds no environment, even when the test itself runs as an ecFlow job
    client.set_child_path("");

    // Requests refused by the client, each for its arguments: most return 1, or throw when asked to; some always throw
    struct Refused
    {
        std::string name;
        std::function<int()> request;
        bool always_throws = false;
    };
    auto child = [](std::function<void()> f) {
        return [f = std::move(f)] {
            f();
            return 0;
        };
    };
    defs_ptr no_defs;
    const std::vector<Refused> refused{
        {"requeue", [&] { return client.requeue("/s", "bad_option"); }},
        {"requeue of paths", [&] { return client.requeue(std::vector<std::string>{"/s"}, "bad_option"); }},
        {"order", [&] { return client.order("/s", "bad_order"); }},
        {"file", [&] { return client.file("/s", "bad_file_type", "10"); }},
        {"alter", [&] { return client.alter("/s", "bad_change", "variable", "x", "y"); }},
        {"alter of paths",
         [&] { return client.alter(std::vector<std::string>{"/s"}, "bad_change", "variable", "x", "y"); }},
        {"news", [&] { return client.news(no_defs); }},
        {"load", [&] { return client.load(no_defs); }},
        {"replace", [&] { return client.replace("/s", "/no/such/file.def"); }},
        {"replace of definitions", [&] { return client.replace_1("/s", no_defs); }},
        {"command line", [&] { return client.invoke(std::vector<std::string>{"ecflow_client", "--no_such_option"}); }},
        {"load of a file", [&] { return client.loadDefs("/no/such/file.def"); }, true},
        {"group", [&] { return client.group(""); }, true},
        {"child command", child([&] { client.child_init(); }), true},
        {"child meter", child([&] { client.child_meter("", 1); }), true},
        {"child label", child([&] { client.child_label("", "x"); }), true},
        {"child queue", child([&] { client.child_queue("", "active", "", ""); }), true},
        {"child queue action", child([&] { client.child_queue("q", "", "", ""); }), true}};

    for (const bool throws : {false, true}) {
        for (const auto& [name, request, always_throws] : refused) {
            BOOST_TEST_CONTEXT(name << (throws ? ", with exceptions" : "")) {
                client.set_throw_on_error(false);
                BOOST_REQUIRE_EQUAL(client.pingServer(), 1);
                BOOST_REQUIRE(client.connection_diagnosis().failure == ecf::ConnectionFailure::ConnectionRefused);
                client.set_throw_on_error(throws);

                if (throws || always_throws) {
                    BOOST_CHECK_THROW(request(), std::exception);
                }
                else {
                    BOOST_CHECK_EQUAL(request(), 1);
                }
                BOOST_CHECK(client.connection_diagnosis().failure == ecf::ConnectionFailure::None);
                BOOST_CHECK(client.server_reply().diagnosis().failure == ecf::ConnectionFailure::None);
            }
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
