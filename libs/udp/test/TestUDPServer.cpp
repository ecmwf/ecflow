// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <signal.h>
#include <thread>

#include "TestSupport.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

///
/// @brief Pauses a process, and resumes it after a delay, or at the latest on destruction.
///
class PausedProcess {
public:
    PausedProcess(int pid, std::chrono::milliseconds delay)
        : pid_{pid} {
        ECF_REQUIREM(::kill(pid_, SIGSTOP) == 0, {"pause process ", pid_});
        resume_ = std::thread([this, delay] {
            std::this_thread::sleep_for(delay);
            ::kill(pid_, SIGCONT);
        });
    }

    PausedProcess(const PausedProcess&)            = delete;
    PausedProcess& operator=(const PausedProcess&) = delete;

    ~PausedProcess() { resume_.join(); }

private:
    int pid_;
    std::thread resume_;
};

} // namespace

ECF_TEST_SUITE_WITH(S_UDP, ecf::test::EnableServersFixture)

ECF_TEST_SUITE(T_UDPServer)

///
/// @brief Verifies that UDP requests set and clear the events of families and tasks on the ecFlow server.
///
ECF_TEST_CASE(can_update_events) {
    // Family f2
    {
        auto event = ecflow_server.get_event("/s1/f2", "event_at_f2");
        ECF_CHECK(!event.value());

        ecflow_udp.set_event("/s1/f2", "event_at_f2");
        event = ecflow_server.get_event("/s1/f2", "event_at_f2");
        ECF_CHECK(event.value());

        ecflow_udp.clear_event("/s1/f2", "event_at_f2");
        event = ecflow_server.get_event("/s1/f2", "event_at_f2");
        ECF_CHECK(!event.value());
    }
    // Family f3
    {
        auto event = ecflow_server.get_event("/s1/f2/f3", "event_at_f3");
        ECF_CHECK(!event.value());

        ecflow_udp.set_event("/s1/f2/f3", "event_at_f3");
        event = ecflow_server.get_event("/s1/f2/f3", "event_at_f3");
        ECF_CHECK(event.value());

        ecflow_udp.clear_event("/s1/f2/f3", "event_at_f3");
        event = ecflow_server.get_event("/s1/f2/f3", "event_at_f3");
        ECF_CHECK(!event.value());
    }
    // Task t4
    {
        auto event = ecflow_server.get_event("/s1/f2/f3/t4", "event_at_t4");
        ECF_CHECK(!event.value());

        ecflow_udp.set_event("/s1/f2/f3/t4", "event_at_t4");
        event = ecflow_server.get_event("/s1/f2/f3/t4", "event_at_t4");
        ECF_CHECK(event.value());

        ecflow_udp.clear_event("/s1/f2/f3/t4", "event_at_t4");
        event = ecflow_server.get_event("/s1/f2/f3/t4", "event_at_t4");
        ECF_CHECK(!event.value());
    }
}

///
/// @brief Verifies that an event is still updated when the ecFlow UDP server is paused while the request arrives.
///
ECF_TEST_CASE(can_update_events_when_request_is_handled_late) {
    // The request waits in the socket buffer of the paused ecFlow UDP server
    PausedProcess paused(ecflow_udp.pid(), std::chrono::seconds(2));

    ecflow_udp.set_event("/s1/f2", "event_at_f2");
    auto event = ecflow_server.get_event("/s1/f2", "event_at_f2");
    ECF_CHECK(event.value());
}

///
/// @brief Verifies that both servers still apply a label update after hundreds of requests that make them write more
///        output than a pipe holds.
///
ECF_TEST_CASE(servers_keep_answering_after_much_output) {
    // Every request makes the servers write output (ecflow_server -d, ecflow_udp --verbose), about 200 bytes each:
    // the requests below produce several times what a pipe holds, so a server whose output is not consumed while
    // it runs stops answering
    for (int i = 0; i < 400; ++i) {
        auto label = ecflow_server.get_label("/s1/f2", "label_at_f2");
        ECF_REQUIRE_EQUAL(label.new_value(), "");
    }
    for (int batch = 0; batch < 8; ++batch) {
        for (int i = 0; i < 50; ++i) {
            ecflow_udp.submit_label_update("/s1/f2", "label_at_f2", "value_" + std::to_string(batch * 50 + i));
        }
        ecflow_udp.synchronise();
    }

    ecflow_udp.update_label("/s1/f2", "label_at_f2", "final");
    auto label = ecflow_server.get_label("/s1/f2", "label_at_f2");
    ECF_CHECK(label.new_value() == "final");
}

///
/// @brief Verifies that UDP requests update the labels of families and tasks, including successive values of the same
///        label.
///
ECF_TEST_CASE(can_update_labels) {
    // Family f2
    {
        auto label = ecflow_server.get_label("/s1/f2", "label_at_f2");
        ECF_CHECK(label.new_value() == "");
    }
    {
        ecflow_udp.update_label("/s1/f2", "label_at_f2", "some_value");
        auto label = ecflow_server.get_label("/s1/f2", "label_at_f2");
        ECF_CHECK(label.new_value() == "some_value");
    }
    // Family f3
    {
        auto label = ecflow_server.get_label("/s1/f2/f3", "label_at_f3");
        ECF_CHECK(label.new_value() == "");
    }
    {
        ecflow_udp.update_label("/s1/f2/f3", "label_at_f3", "another_value");
        auto label = ecflow_server.get_label("/s1/f2/f3", "label_at_f3");
        ECF_CHECK(label.new_value() == "another_value");
    }
    // Task t4
    {
        auto label = ecflow_server.get_label("/s1/f2/f3/t4", "label_at_t4");
        ECF_CHECK(label.new_value() == "");
    }
    std::array<std::string, 4> values = {"a", "b", "c", "d"};
    for (auto value : values) {
        ecflow_udp.update_label("/s1/f2/f3/t4", "label_at_t4", value);
        auto label = ecflow_server.get_label("/s1/f2/f3/t4", "label_at_t4");
        ECF_CHECK(label.new_value() == value);
    }
}

///
/// @brief Verifies that UDP requests update the meters of families and tasks, including both limits of the valid range.
///
ECF_TEST_CASE(can_update_meters) {
    // Family f2
    {
        auto meter = ecflow_server.get_meter("/s1/f2", "meter_at_f2");
        ECF_CHECK(meter.value() == 0);
    }
    {
        ecflow_udp.update_meter("/s1/f2", "meter_at_f2", 49);
        auto meter = ecflow_server.get_meter("/s1/f2", "meter_at_f2");
        ECF_CHECK(meter.value() == 49);
    }
    // Family f3
    {
        auto meter = ecflow_server.get_meter("/s1/f2/f3", "meter_at_f3");
        ECF_CHECK(meter.value() == 0);
    }
    {
        ecflow_udp.update_meter("/s1/f2/f3", "meter_at_f3", 50);
        auto meter = ecflow_server.get_meter("/s1/f2/f3", "meter_at_f3");
        ECF_CHECK(meter.value() == 50);
    }
    // Task t4
    {
        auto meter = ecflow_server.get_meter("/s1/f2/f3/t4", "meter_at_t4");
        ECF_CHECK(meter.value() == 0);
    }
    std::array values = {0, 10, 25, 50, 75, 100};
    for (auto value : values) {
        ecflow_udp.update_meter("/s1/f2/f3/t4", "meter_at_t4", value);
        auto meter = ecflow_server.get_meter("/s1/f2/f3/t4", "meter_at_t4");
        ECF_CHECK(meter.value() == value);
    }
}

///
/// @brief Verifies that a meter keeps its value when a UDP request holds a value below the minimum or above the
///        maximum.
///
ECF_TEST_CASE(can_update_meter_outside_valid_range) {
    {
        ecflow_udp.update_meter("/s1/f2/f3/t4", "meter_at_t4", 50);
        auto meter = ecflow_server.get_meter("/s1/f2/f3/t4", "meter_at_t4");
        ECF_CHECK(meter.value() == 50);
    }
    {
        ecflow_udp.update_meter("/s1/f2/f3/t4", "meter_at_t4", -1);
        auto meter = ecflow_server.get_meter("/s1/f2/f3/t4", "meter_at_t4");
        ECF_CHECK(meter.value() == 50);
    }
    {
        ecflow_udp.update_meter("/s1/f2/f3/t4", "meter_at_t4", 101);
        auto meter = ecflow_server.get_meter("/s1/f2/f3/t4", "meter_at_t4");
        ECF_CHECK(meter.value() == 50);
    }
}

///
/// @brief Verifies that the ecFlow UDP server keeps handling valid requests after each malformed or incomplete JSON
///        request.
///
ECF_TEST_CASE(can_handle_invalid_json_request) {
    ecflow_udp.send(R"()");
    ecflow_udp.send(R"({})");
    ecflow_udp.send(R"({"method": "invalid", "data": {}})");
    ecflow_udp.send(R"({"method": "put", "data": {}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "invalid"}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "label"}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "label", "name": "a_name"}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "label", "name": "a_name", "path": "a_path}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "meter"}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "meter", "name": "a_name"}})");
    ecflow_udp.send(R"({"method": "put", "data": {"type": "meter", "name": "a_name", "path": "a_path}})");
}

///
/// @brief Verifies that the ecFlow UDP server keeps handling valid requests after an empty one; no authentication is
///        involved.
///
ECF_TEST_CASE(can_authenticate_requests) {
    ecflow_udp.send(R"()");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
