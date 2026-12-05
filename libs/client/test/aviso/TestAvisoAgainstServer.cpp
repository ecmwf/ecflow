// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include <boost/test/unit_test.hpp>

#include "InvokeServer.hpp"
#include "LocalAvisoServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using ecf::SCPort;
using ecf::System;
using ecf::test::LocalAvisoServer;

namespace {

using namespace std::chrono_literals;

///
/// @brief Starts a local Aviso server, on a port reserved from the base given by the test environment.
///
struct WithLocalAvisoServer
{
    WithLocalAvisoServer()
        : port{ecf::test::scaffold::MakePort{}
                   .with(ecf::test::scaffold::AutomaticPortValue{base_port()})
                   .create_owned()},
          server{static_cast<int>(port->value())},
          auth{ecf::test::scaffold::MakeTestFile{}
                   .with(ecf::test::scaffold::AutomaticFileLocation{std::string{"aviso_auth"}})
                   .with(R"({ "email": "user@host.int", "key": "abc" })")
                   .create()} {
        server.require_bearer_auth("abc");
    }

    static ecf::test::scaffold::Port::port_t base_port() {
        const char* base = std::getenv("ECF_TEST_AVISO_PORT_BASE");
        if (base == nullptr) {
            throw std::runtime_error(
                "ECF_TEST_AVISO_PORT_BASE is not defined (it is set by the CMake test definition)");
        }
        return static_cast<ecf::test::scaffold::Port::port_t>(std::stoul(base));
    }

    std::unique_ptr<ecf::test::scaffold::Port> port;
    LocalAvisoServer server;
    ecf::test::scaffold::File auth;
};

const std::string listener = R"({ "event": "test_event", "request": { "date": "20261006" } })";

defs_ptr make_defs(const std::string& url,
                   const fs::path& auth,
                   ecf::AvisoAttr::revision_t revision,
                   bool collapse = false,
                   bool repeat   = false) {
    defs_ptr defs   = Defs::create();
    suite_ptr suite = defs->add_suite("s");
    suite->addVariable(Variable("ECF_AVISO_URL", url));
    suite->addVariable(Variable("ECF_AVISO_AUTH", auth.string()));
    task_ptr task = suite->add_task("t");
    task->addAviso(
        ecf::AvisoAttr{nullptr, "A", listener, "%ECF_AVISO_URL%", revision, "%ECF_AVISO_AUTH%", "", collapse, repeat});
    return defs;
}

///
/// @brief Synchronises with the server until the predicate holds for the task, or the timeout expires.
///
bool wait_for_task(ClientInvoker& client,
                   const std::function<bool(const Task&)>& predicate,
                   std::chrono::milliseconds timeout = 10s) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (client.sync_local() == 0 && client.defs()) {
            if (auto node = client.defs()->findAbsNode("/s/t"); node && node->isTask()) {
                if (predicate(*node->isTask())) {
                    return true;
                }
            }
        }
        std::this_thread::sleep_for(100ms);
    }
    return false;
}

bool is_released(const Task& task) {
    return task.state() != NState::QUEUED;
}

///
/// @brief Waits for ecFlow to report the error sent by the local Aviso server at the end of the stream.
///
/// @param[in,out] client The client used to read the ecFlow server log.
/// @param[in] timeout The maximum time to wait for the error.
/// @return True if the error was logged before the timeout.
///
bool wait_for_stream_error(ClientInvoker& client, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (client.getLog() == 0 && client.get_string().find("stream failed (test server)") != std::string::npos) {
            return true;
        }
        std::this_thread::sleep_for(100ms);
    }
    return false;
}

std::string genvar_of(ClientInvoker& client, const std::string& name) {
    client.sync_local();
    return client.defs()->findAbsNode("/s/t")->findGenVariable(name).value();
}

ecf::AvisoAttr::revision_t revision_of(ClientInvoker& client) {
    client.sync_local();
    return client.defs()->findAbsNode("/s/t")->avisos().front().revision();
}

void start(ClientInvoker& client, const defs_ptr& defs) {
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, "load failed: " << client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, "restart failed: " << client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.begin("s") == 0, "begin failed: " << client.errorMsg());
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_FIXTURE_TEST_SUITE(T_AvisoAgainstServer, WithLocalAvisoServer)

BOOST_AUTO_TEST_CASE(releases_task_when_notification_is_published) {
    ECF_NAME_THIS_TEST();

    InvokeServer invokeServer("Client:: ...releases_task_when_notification_is_published", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0));

    BOOST_REQUIRE(server.wait_for_requests(1, 10s));
    BOOST_CHECK(!wait_for_task(client, is_released, 1s));

    server.publish("test_event", R"({ "date": "20261006", "time": "1200" })", R"({ "location": "file:///x" })");

    BOOST_CHECK_MESSAGE(wait_for_task(client, is_released), "Expected the task to be released by the notification");
    BOOST_CHECK_EQUAL(revision_of(client), 1u);

    // The notification that released the task is available, as generated variables
    BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_type), "test_event");
    BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), "1");
    BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_data_identifier),
                      R"({"date":"20261006","time":"1200"})");
    BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_data_payload), R"({"location":"file:///x"})");

    System::destroy();
}

BOOST_AUTO_TEST_CASE(waits_for_new_notification_after_requeue) {
    ECF_NAME_THIS_TEST();

    InvokeServer invokeServer("Client:: ...waits_for_new_notification_after_requeue", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0));

    BOOST_REQUIRE(server.wait_for_requests(1, 10s));
    server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    BOOST_REQUIRE(wait_for_task(client, is_released));

    // Once requeued, the task resumes after the notification already consumed, and waits for a new one
    BOOST_REQUIRE_MESSAGE(client.requeue("/s/t") == 0, "requeue failed: " << client.errorMsg());
    BOOST_REQUIRE(server.wait_for_requests(2, 10s));
    BOOST_CHECK(!wait_for_task(client, is_released, 1s));

    server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");
    BOOST_CHECK_MESSAGE(wait_for_task(client, is_released), "Expected the task to be released by the new notification");
    BOOST_CHECK_EQUAL(revision_of(client), 2u);

    System::destroy();
}

BOOST_AUTO_TEST_CASE(resumes_after_stored_revision) {
    ECF_NAME_THIS_TEST();

    // Notifications 1 and 2 were consumed before the definition was stored (e.g. in a checkpoint); 3 was not
    for (int i = 0; i < 3; ++i) {
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    }

    InvokeServer invokeServer("Client:: ...resumes_after_stored_revision", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 2));

    BOOST_CHECK_MESSAGE(wait_for_task(client, is_released), "Expected the task to be released by notification 3");
    BOOST_CHECK_EQUAL(revision_of(client), 3u);

    System::destroy();
}

BOOST_AUTO_TEST_CASE(releases_task_once_per_notification) {
    ECF_NAME_THIS_TEST();

    InvokeServer invokeServer("Client:: ...releases_task_once_per_notification", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0));

    BOOST_REQUIRE(server.wait_for_requests(1, 10s));
    for (int i = 0; i < 3; ++i) {
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    }

    // A burst of three notifications releases the task three times, once per notification, in order
    for (ecf::AvisoAttr::revision_t expected = 1; expected <= 3; ++expected) {
        BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released), "Expected release by notification " << expected);
        BOOST_CHECK_EQUAL(revision_of(client), expected);
        BOOST_REQUIRE_MESSAGE(client.requeue("/s/t") == 0, "requeue failed: " << client.errorMsg());
    }
    BOOST_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

BOOST_AUTO_TEST_CASE(releases_task_once_for_all_notifications_when_collapsing) {
    ECF_NAME_THIS_TEST();

    InvokeServer invokeServer("Client:: ...releases_task_once_for_all_notifications_when_collapsing", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);

    start(client, make_defs(server.url(), auth.path(), 0, true));
    BOOST_REQUIRE(server.wait_for_requests(1, 10s));

    // Keep the task suspended until its Aviso backend has queued the entire burst.
    BOOST_REQUIRE_MESSAGE(client.suspend("/s/t") == 0, "suspend failed: " << client.errorMsg());
    for (int i = 0; i < 3; ++i) {
        server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");
    }
    BOOST_REQUIRE(server.wait_for_streamed(3, 10s));
    // A stream write can finish before the backend queues the notifications. The terminal error is
    // reported by that backend only after the preceding notification callbacks have finished.
    server.fail_streams_after(0ms);
    BOOST_REQUIRE_MESSAGE(wait_for_stream_error(client, 10s), "Expected ecFlow to report the end of the Aviso stream");
    BOOST_REQUIRE_MESSAGE(client.resume("/s/t") == 0, "resume failed: " << client.errorMsg());

    BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released), "Expected the task to be released by the burst");
    BOOST_CHECK_EQUAL(revision_of(client), 3u);

    BOOST_REQUIRE_MESSAGE(client.requeue("/s/t") == 0, "requeue failed: " << client.errorMsg());
    BOOST_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

BOOST_AUTO_TEST_CASE(requeues_task_on_completion_when_repeating) {
    ECF_NAME_THIS_TEST();

    InvokeServer invokeServer("Client:: ...requeues_task_on_completion_when_repeating", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0, false, true));

    BOOST_REQUIRE(server.wait_for_requests(1, 10s));
    server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released), "Expected the task to be released by notification 1");
    BOOST_CHECK_EQUAL(revision_of(client), 1u);

    // A notification published while the task runs releases the task again, once it completes and is re-queued
    server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");
    BOOST_REQUIRE_MESSAGE(client.force("/s/t", "complete") == 0, "force failed: " << client.errorMsg());

    BOOST_REQUIRE(server.wait_for_requests(2, 10s));
    BOOST_CHECK_MESSAGE(
        wait_for_task(client,
                      [](const Task& task) { return is_released(task) && task.avisos().front().revision() == 2; }),
        "Expected the re-queued task to be released by notification 2");

    // Once completed again, the task waits for a new notification
    BOOST_REQUIRE_MESSAGE(client.force("/s/t", "complete") == 0, "force failed: " << client.errorMsg());
    BOOST_REQUIRE(server.wait_for_requests(3, 10s));
    BOOST_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

BOOST_AUTO_TEST_CASE(requeues_task_when_its_job_completes_when_repeating) {
    ECF_NAME_THIS_TEST();

    InvokeServer invokeServer("Client:: ...requeues_task_when_its_job_completes_when_repeating",
                              SCPort::next(),
                              true /* disable_job_generation */);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0, false, true));

    // The job reports to the server through the child commands
    ClientInvoker job(invokeServer.host(), invokeServer.port());
    job.set_throw_on_error(false);
    job.taskPath("/s/t");
    job.set_jobs_password(Submittable::DUMMY_JOBS_PASSWORD());

    for (ecf::AvisoAttr::revision_t expected = 1; expected <= 2; ++expected) {
        BOOST_REQUIRE(server.wait_for_requests(expected, 10s));
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
        BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released),
                              "Expected the task to be released by notification " << expected);
        BOOST_CHECK_EQUAL(revision_of(client), expected);
        BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), std::to_string(expected));

        BOOST_REQUIRE_MESSAGE(job.initTask(Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) == 0,
                              "--init failed: " << job.errorMsg());
        BOOST_REQUIRE_MESSAGE(job.completeTask() == 0, "--complete failed: " << job.errorMsg());

        // The task is queued again, keeping the consumed notification
        BOOST_REQUIRE_MESSAGE(wait_for_task(client, [](const Task& task) { return task.state() == NState::QUEUED; }),
                              "Expected the task to be queued again after notification " << expected);
        BOOST_CHECK_EQUAL(revision_of(client), expected);
    }

    // Without a new notification, the task is not released
    BOOST_REQUIRE(server.wait_for_requests(3, 10s));
    BOOST_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

BOOST_AUTO_TEST_CASE(continues_releasing_once_per_notification_after_server_restart) {
    ECF_NAME_THIS_TEST();

    const std::string port = SCPort::next();

    {
        // The first server is released by notification 1, and checkpoints with notifications 2 and 3 not consumed
        InvokeServer invokeServer("Client:: ...continues_releasing_once_per_notification_after_server_restart",
                                  port,
                                  false /* disable_job_generation */,
                                  true /* remove_checkpt_file_before_server_start */,
                                  false /* remove_checkpt_file_after_server_exit */);
        BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << port);

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        start(client, make_defs(server.url(), auth.path(), 0));

        BOOST_REQUIRE(server.wait_for_requests(1, 10s));
        for (int i = 0; i < 3; ++i) {
            server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
        }

        BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released), "Expected release by notification 1");
        BOOST_CHECK_EQUAL(revision_of(client), 1u);

        BOOST_REQUIRE_MESSAGE(client.haltServer() == 0, "halt failed: " << client.errorMsg());
        BOOST_REQUIRE_MESSAGE(client.requeue("/s/t") == 0, "requeue failed: " << client.errorMsg());
        BOOST_REQUIRE_MESSAGE(client.checkPtDefs() == 0, "checkpoint failed: " << client.errorMsg());
    }

    {
        // The second server loads the checkpoint, and is released by notifications 2 and 3, in turn
        InvokeServer invokeServer("Client:: ...continues_releasing_once_per_notification_after_server_restart (2)",
                                  port,
                                  false /* disable_job_generation */,
                                  false /* remove_checkpt_file_before_server_start */,
                                  true /* remove_checkpt_file_after_server_exit */);
        BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to restart on port " << port);

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, "restart failed: " << client.errorMsg());

        BOOST_CHECK_EQUAL(revision_of(client), 1u);
        // The notification that released the task before the restart is still available
        BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), "1");
        for (ecf::AvisoAttr::revision_t expected = 2; expected <= 3; ++expected) {
            BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released),
                                  "Expected release by notification " << expected << " after the restart");
            BOOST_CHECK_EQUAL(revision_of(client), expected);
            BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), std::to_string(expected));
            BOOST_REQUIRE_MESSAGE(client.requeue("/s/t") == 0, "requeue failed: " << client.errorMsg());
        }
        BOOST_CHECK(!wait_for_task(client, is_released, 1s));
    }

    System::destroy();
}

BOOST_AUTO_TEST_CASE(continues_repeating_after_server_restart) {
    ECF_NAME_THIS_TEST();

    const std::string port = SCPort::next();

    // Each server runs with job generation disabled; the job reports through the child commands
    auto make_job = [](const InvokeServer& invokeServer) {
        auto job = std::make_unique<ClientInvoker>(invokeServer.host(), invokeServer.port());
        job->set_throw_on_error(false);
        job->taskPath("/s/t");
        job->set_jobs_password(Submittable::DUMMY_JOBS_PASSWORD());
        return job;
    };
    auto is_queued = [](const Task& task) { return task.state() == NState::QUEUED; };

    {
        // The first server is released by notification 1, and checkpoints with the task active
        InvokeServer invokeServer("Client:: ...continues_repeating_after_server_restart",
                                  port,
                                  true /* disable_job_generation */,
                                  true /* remove_checkpt_file_before_server_start */,
                                  false /* remove_checkpt_file_after_server_exit */);
        BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to start on port " << port);

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        start(client, make_defs(server.url(), auth.path(), 0, false, true));

        BOOST_REQUIRE(server.wait_for_requests(1, 10s));
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
        server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");

        BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_released), "Expected release by notification 1");
        auto job = make_job(invokeServer);
        BOOST_REQUIRE_MESSAGE(job->initTask(Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) == 0,
                              "--init failed: " << job->errorMsg());

        BOOST_REQUIRE_MESSAGE(client.haltServer() == 0, "halt failed: " << client.errorMsg());
        BOOST_REQUIRE_MESSAGE(client.checkPtDefs() == 0, "checkpoint failed: " << client.errorMsg());
    }

    {
        // The second server restores the active task, which is queued again on completion, and then released by
        // notification 2; it checkpoints with the task queued, after a second completion
        InvokeServer invokeServer("Client:: ...continues_repeating_after_server_restart (2)",
                                  port,
                                  true /* disable_job_generation */,
                                  false /* remove_checkpt_file_before_server_start */,
                                  false /* remove_checkpt_file_after_server_exit */);
        BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to restart on port " << port);

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, "restart failed: " << client.errorMsg());

        BOOST_REQUIRE_MESSAGE(wait_for_task(client, [](const Task& task) { return task.state() == NState::ACTIVE; }),
                              "Expected the task to be restored active");
        BOOST_CHECK(client.defs()->findAbsNode("/s/t")->avisos().front().repeat());
        BOOST_CHECK_EQUAL(revision_of(client), 1u);

        auto job = make_job(invokeServer);
        BOOST_REQUIRE_MESSAGE(job->completeTask() == 0, "--complete failed: " << job->errorMsg());
        BOOST_REQUIRE_MESSAGE(
            wait_for_task(client,
                          [](const Task& task) { return is_released(task) && task.avisos().front().revision() == 2; }),
            "Expected the re-queued task to be released by notification 2");
        BOOST_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), "2");

        BOOST_REQUIRE_MESSAGE(job->initTask(Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) == 0,
                              "--init failed: " << job->errorMsg());
        BOOST_REQUIRE_MESSAGE(job->completeTask() == 0, "--complete failed: " << job->errorMsg());
        BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_queued), "Expected the task to be queued again");
        BOOST_CHECK(!wait_for_task(client, is_released, 1s));

        BOOST_REQUIRE_MESSAGE(client.haltServer() == 0, "halt failed: " << client.errorMsg());
        BOOST_REQUIRE_MESSAGE(client.checkPtDefs() == 0, "checkpoint failed: " << client.errorMsg());
    }

    {
        // The third server restores the queued task, which is released by a new notification only
        InvokeServer invokeServer("Client:: ...continues_repeating_after_server_restart (3)",
                                  port,
                                  true /* disable_job_generation */,
                                  false /* remove_checkpt_file_before_server_start */,
                                  true /* remove_checkpt_file_after_server_exit */);
        BOOST_REQUIRE_MESSAGE(invokeServer.server_started(), "Server failed to restart on port " << port);

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, "restart failed: " << client.errorMsg());

        BOOST_REQUIRE_MESSAGE(wait_for_task(client, is_queued), "Expected the task to be restored queued");
        BOOST_CHECK(client.defs()->findAbsNode("/s/t")->avisos().front().repeat());
        BOOST_CHECK_EQUAL(revision_of(client), 2u);
        BOOST_CHECK(!wait_for_task(client, is_released, 1s));

        server.publish("test_event", R"({ "date": "20261006", "time": "2359" })");
        BOOST_REQUIRE_MESSAGE(
            wait_for_task(client,
                          [](const Task& task) { return is_released(task) && task.avisos().front().revision() == 3; }),
            "Expected the restored task to be released by notification 3");
    }

    System::destroy();
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
