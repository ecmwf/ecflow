// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include "AvailablePort.hpp"
#include "InvokeServer.hpp"
#include "LocalAvisoServer.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::AvailablePort;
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
    ECF_REQUIREM(client.load(defs) == 0, {"load failed: ", client.errorMsg()});
    ECF_REQUIREM(client.restartServer() == 0, {"restart failed: ", client.errorMsg()});
    ECF_REQUIREM(client.begin("s") == 0, {"begin failed: ", client.errorMsg()});
}

} // namespace

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE_WITH(T_AvisoAgainstServer, WithLocalAvisoServer)

///
/// @brief Verifies that a queued task is released only once a matching Aviso notification is published, and that
///        generated variables expose the content of the notification.
///
ECF_TEST_CASE(releases_task_when_notification_is_published) {
    InvokeServer invokeServer("Client:: ...releases_task_when_notification_is_published", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0));

    ECF_REQUIRE(server.wait_for_requests(1, 10s));
    ECF_CHECK(!wait_for_task(client, is_released, 1s));

    server.publish("test_event", R"({ "date": "20261006", "time": "1200" })", R"({ "location": "file:///x" })");

    ECF_CHECKM(wait_for_task(client, is_released), "Expected the task to be released by the notification");
    ECF_CHECK_EQUAL(revision_of(client), 1u);

    // The notification that released the task is available, as generated variables
    ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_type), "test_event");
    ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), "1");
    ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_data_identifier),
                    R"({"date":"20261006","time":"1200"})");
    ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_data_payload), R"({"location":"file:///x"})");

    System::destroy();
}

///
/// @brief Verifies that a requeued task is not released again by the Aviso notification already consumed, but by the
///        next one published.
///
ECF_TEST_CASE(waits_for_new_notification_after_requeue) {
    InvokeServer invokeServer("Client:: ...waits_for_new_notification_after_requeue", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0));

    ECF_REQUIRE(server.wait_for_requests(1, 10s));
    server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    ECF_REQUIRE(wait_for_task(client, is_released));

    // Once requeued, the task resumes after the notification already consumed, and waits for a new one
    ECF_REQUIREM(client.requeue("/s/t") == 0, {"requeue failed: ", client.errorMsg()});
    ECF_REQUIRE(server.wait_for_requests(2, 10s));
    ECF_CHECK(!wait_for_task(client, is_released, 1s));

    server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");
    ECF_CHECKM(wait_for_task(client, is_released), "Expected the task to be released by the new notification");
    ECF_CHECK_EQUAL(revision_of(client), 2u);

    System::destroy();
}

///
/// @brief Verifies that a task loaded with a stored Aviso revision ignores the notifications up to that revision, and
///        is released by the following one.
///
ECF_TEST_CASE(resumes_after_stored_revision) {
    // Notifications 1 and 2 were consumed before the definition was stored (e.g. in a checkpoint); 3 was not
    for (int i = 0; i < 3; ++i) {
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    }

    InvokeServer invokeServer("Client:: ...resumes_after_stored_revision", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 2));

    ECF_CHECKM(wait_for_task(client, is_released), "Expected the task to be released by notification 3");
    ECF_CHECK_EQUAL(revision_of(client), 3u);

    System::destroy();
}

///
/// @brief Verifies that a burst of three Aviso notifications releases a task three times, in order, when the task is
///        requeued after each release.
///
ECF_TEST_CASE(releases_task_once_per_notification) {
    InvokeServer invokeServer("Client:: ...releases_task_once_per_notification", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0));

    ECF_REQUIRE(server.wait_for_requests(1, 10s));
    for (int i = 0; i < 3; ++i) {
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    }

    // A burst of three notifications releases the task three times, once per notification, in order
    for (ecf::AvisoAttr::revision_t expected = 1; expected <= 3; ++expected) {
        ECF_REQUIREM(wait_for_task(client, is_released), {"Expected release by notification ", expected});
        ECF_CHECK_EQUAL(revision_of(client), expected);
        ECF_REQUIREM(client.requeue("/s/t") == 0, {"requeue failed: ", client.errorMsg()});
    }
    ECF_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

///
/// @brief Verifies that a collapsing Aviso attribute releases the task once for a burst of three notifications,
///        consuming all of them.
///
ECF_TEST_CASE(releases_task_once_for_all_notifications_when_collapsing) {
    InvokeServer invokeServer("Client:: ...releases_task_once_for_all_notifications_when_collapsing", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);

    start(client, make_defs(server.url(), auth.path(), 0, true));
    ECF_REQUIRE(server.wait_for_requests(1, 10s));

    // Keep the task suspended until its Aviso backend has queued the entire burst.
    ECF_REQUIREM(client.suspend("/s/t") == 0, {"suspend failed: ", client.errorMsg()});
    for (int i = 0; i < 3; ++i) {
        server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");
    }
    ECF_REQUIRE(server.wait_for_streamed(3, 10s));
    // A stream write can finish before the backend queues the notifications. The terminal error is
    // reported by that backend only after the preceding notification callbacks have finished.
    server.fail_streams_after(0ms);
    ECF_REQUIREM(wait_for_stream_error(client, 10s), "Expected ecFlow to report the end of the Aviso stream");
    ECF_REQUIREM(client.resume("/s/t") == 0, {"resume failed: ", client.errorMsg()});

    ECF_REQUIREM(wait_for_task(client, is_released), "Expected the task to be released by the burst");
    ECF_CHECK_EQUAL(revision_of(client), 3u);

    ECF_REQUIREM(client.requeue("/s/t") == 0, {"requeue failed: ", client.errorMsg()});
    ECF_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

///
/// @brief Verifies that a repeating Aviso task forced complete is released again by a second notification, and that no
///        further release is observed for one second after another forced completion.
///
ECF_TEST_CASE(requeues_task_on_completion_when_repeating) {
    InvokeServer invokeServer("Client:: ...requeues_task_on_completion_when_repeating", AvailablePort{});
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0, false, true));

    ECF_REQUIRE(server.wait_for_requests(1, 10s));
    server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
    ECF_REQUIREM(wait_for_task(client, is_released), "Expected the task to be released by notification 1");
    ECF_CHECK_EQUAL(revision_of(client), 1u);

    // A notification published while the task runs releases the task again, once it completes and is re-queued
    server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");
    ECF_REQUIREM(client.force("/s/t", "complete") == 0, {"force failed: ", client.errorMsg()});

    ECF_REQUIRE(server.wait_for_requests(2, 10s));
    ECF_CHECKM(wait_for_task(
                   client, [](const Task& task) { return is_released(task) && task.avisos().front().revision() == 2; }),
               "Expected the re-queued task to be released by notification 2");

    // Once completed again, the task waits for a new notification
    ECF_REQUIREM(client.force("/s/t", "complete") == 0, {"force failed: ", client.errorMsg()});
    ECF_REQUIRE(server.wait_for_requests(3, 10s));
    ECF_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

///
/// @brief Verifies that a task with a repeating Aviso attribute is queued again each time its job reports completion,
///        and is not released without a new notification.
///
ECF_TEST_CASE(requeues_task_when_its_job_completes_when_repeating) {
    InvokeServer invokeServer("Client:: ...requeues_task_when_its_job_completes_when_repeating",
                              AvailablePort{},
                              true /* disable_job_generation */);
    ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", invokeServer.port()});

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    start(client, make_defs(server.url(), auth.path(), 0, false, true));

    // The job reports to the server through the child commands
    ClientInvoker job(invokeServer.host(), invokeServer.port());
    job.set_throw_on_error(false);
    job.taskPath("/s/t");
    job.set_jobs_password(Submittable::DUMMY_JOBS_PASSWORD());

    for (ecf::AvisoAttr::revision_t expected = 1; expected <= 2; ++expected) {
        ECF_REQUIRE(server.wait_for_requests(expected, 10s));
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
        ECF_REQUIREM(wait_for_task(client, is_released),
                     {"Expected the task to be released by notification ", expected});
        ECF_CHECK_EQUAL(revision_of(client), expected);
        ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), std::to_string(expected));

        ECF_REQUIREM(job.initTask(Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) == 0, {"--init failed: ", job.errorMsg()});
        ECF_REQUIREM(job.completeTask() == 0, {"--complete failed: ", job.errorMsg()});

        // The task is queued again, keeping the consumed notification
        ECF_REQUIREM(wait_for_task(client, [](const Task& task) { return task.state() == NState::QUEUED; }),
                     {"Expected the task to be queued again after notification ", expected});
        ECF_CHECK_EQUAL(revision_of(client), expected);
    }

    // Without a new notification, the task is not released
    ECF_REQUIRE(server.wait_for_requests(3, 10s));
    ECF_CHECK(!wait_for_task(client, is_released, 1s));

    System::destroy();
}

///
/// @brief Verifies that a server restarted from a checkpoint keeps the consumed Aviso revision, and releases the task
///        once for each notification that was still pending.
///
ECF_TEST_CASE(continues_releasing_once_per_notification_after_server_restart) {
    std::string port; // that of the first server, used by the next ones

    {
        // The first server is released by notification 1, and checkpoints with notifications 2 and 3 not consumed
        InvokeServer invokeServer("Client:: ...continues_releasing_once_per_notification_after_server_restart",
                                  AvailablePort{},
                                  false /* disable_job_generation */,
                                  true /* remove_checkpt_file_before_server_start */,
                                  false /* remove_checkpt_file_after_server_exit */);
        port = invokeServer.port();
        ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", port});

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        start(client, make_defs(server.url(), auth.path(), 0));

        ECF_REQUIRE(server.wait_for_requests(1, 10s));
        for (int i = 0; i < 3; ++i) {
            server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
        }

        ECF_REQUIREM(wait_for_task(client, is_released), "Expected release by notification 1");
        ECF_CHECK_EQUAL(revision_of(client), 1u);

        ECF_REQUIREM(client.haltServer() == 0, {"halt failed: ", client.errorMsg()});
        ECF_REQUIREM(client.requeue("/s/t") == 0, {"requeue failed: ", client.errorMsg()});
        ECF_REQUIREM(client.checkPtDefs() == 0, {"checkpoint failed: ", client.errorMsg()});
    }

    {
        // The second server loads the checkpoint, and is released by notifications 2 and 3, in turn
        InvokeServer invokeServer("Client:: ...continues_releasing_once_per_notification_after_server_restart (2)",
                                  port,
                                  false /* disable_job_generation */,
                                  false /* remove_checkpt_file_before_server_start */,
                                  true /* remove_checkpt_file_after_server_exit */);
        ECF_REQUIREM(invokeServer.server_started(), {"Server failed to restart on port ", port});

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        ECF_REQUIREM(client.restartServer() == 0, {"restart failed: ", client.errorMsg()});

        ECF_CHECK_EQUAL(revision_of(client), 1u);
        // The notification that released the task before the restart is still available
        ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), "1");
        for (ecf::AvisoAttr::revision_t expected = 2; expected <= 3; ++expected) {
            ECF_REQUIREM(wait_for_task(client, is_released),
                         {"Expected release by notification ", expected, " after the restart"});
            ECF_CHECK_EQUAL(revision_of(client), expected);
            ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), std::to_string(expected));
            ECF_REQUIREM(client.requeue("/s/t") == 0, {"requeue failed: ", client.errorMsg()});
        }
        ECF_CHECK(!wait_for_task(client, is_released, 1s));
    }

    System::destroy();
}

///
/// @brief Verifies that a task with a repeating Aviso attribute keeps repeating across two server restarts from
///        checkpoints, restored first as active and then as queued.
///
ECF_TEST_CASE(continues_repeating_after_server_restart) {
    std::string port; // that of the first server, used by the next ones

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
                                  AvailablePort{},
                                  true /* disable_job_generation */,
                                  true /* remove_checkpt_file_before_server_start */,
                                  false /* remove_checkpt_file_after_server_exit */);
        port = invokeServer.port();
        ECF_REQUIREM(invokeServer.server_started(), {"Server failed to start on port ", port});

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        start(client, make_defs(server.url(), auth.path(), 0, false, true));

        ECF_REQUIRE(server.wait_for_requests(1, 10s));
        server.publish("test_event", R"({ "date": "20261006", "time": "1200" })");
        server.publish("test_event", R"({ "date": "20261006", "time": "1800" })");

        ECF_REQUIREM(wait_for_task(client, is_released), "Expected release by notification 1");
        auto job = make_job(invokeServer);
        ECF_REQUIREM(job->initTask(Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) == 0,
                     {"--init failed: ", job->errorMsg()});

        ECF_REQUIREM(client.haltServer() == 0, {"halt failed: ", client.errorMsg()});
        ECF_REQUIREM(client.checkPtDefs() == 0, {"checkpoint failed: ", client.errorMsg()});
    }

    {
        // The second server restores the active task, which is queued again on completion, and then released by
        // notification 2; it checkpoints with the task queued, after a second completion
        InvokeServer invokeServer("Client:: ...continues_repeating_after_server_restart (2)",
                                  port,
                                  true /* disable_job_generation */,
                                  false /* remove_checkpt_file_before_server_start */,
                                  false /* remove_checkpt_file_after_server_exit */);
        ECF_REQUIREM(invokeServer.server_started(), {"Server failed to restart on port ", port});

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        ECF_REQUIREM(client.restartServer() == 0, {"restart failed: ", client.errorMsg()});

        ECF_REQUIREM(wait_for_task(client, [](const Task& task) { return task.state() == NState::ACTIVE; }),
                     "Expected the task to be restored active");
        ECF_CHECK(client.defs()->findAbsNode("/s/t")->avisos().front().repeat());
        ECF_CHECK_EQUAL(revision_of(client), 1u);

        auto job = make_job(invokeServer);
        ECF_REQUIREM(job->completeTask() == 0, {"--complete failed: ", job->errorMsg()});
        ECF_REQUIREM(
            wait_for_task(client,
                          [](const Task& task) { return is_released(task) && task.avisos().front().revision() == 2; }),
            "Expected the re-queued task to be released by notification 2");
        ECF_CHECK_EQUAL(genvar_of(client, ecf::AvisoAttr::genvar_event_sequence), "2");

        ECF_REQUIREM(job->initTask(Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) == 0,
                     {"--init failed: ", job->errorMsg()});
        ECF_REQUIREM(job->completeTask() == 0, {"--complete failed: ", job->errorMsg()});
        ECF_REQUIREM(wait_for_task(client, is_queued), "Expected the task to be queued again");
        ECF_CHECK(!wait_for_task(client, is_released, 1s));

        ECF_REQUIREM(client.haltServer() == 0, {"halt failed: ", client.errorMsg()});
        ECF_REQUIREM(client.checkPtDefs() == 0, {"checkpoint failed: ", client.errorMsg()});
    }

    {
        // The third server restores the queued task, which is released by a new notification only
        InvokeServer invokeServer("Client:: ...continues_repeating_after_server_restart (3)",
                                  port,
                                  true /* disable_job_generation */,
                                  false /* remove_checkpt_file_before_server_start */,
                                  true /* remove_checkpt_file_after_server_exit */);
        ECF_REQUIREM(invokeServer.server_started(), {"Server failed to restart on port ", port});

        ClientInvoker client(invokeServer.host(), invokeServer.port());
        client.set_throw_on_error(false);
        ECF_REQUIREM(client.restartServer() == 0, {"restart failed: ", client.errorMsg()});

        ECF_REQUIREM(wait_for_task(client, is_queued), "Expected the task to be restored queued");
        ECF_CHECK(client.defs()->findAbsNode("/s/t")->avisos().front().repeat());
        ECF_CHECK_EQUAL(revision_of(client), 2u);
        ECF_CHECK(!wait_for_task(client, is_released, 1s));

        server.publish("test_event", R"({ "date": "20261006", "time": "2359" })");
        ECF_REQUIREM(
            wait_for_task(client,
                          [](const Task& task) { return is_released(task) && task.avisos().front().revision() == 3; }),
            "Expected the restored task to be released by notification 3");
    }

    System::destroy();
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
