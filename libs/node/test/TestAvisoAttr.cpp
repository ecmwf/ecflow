// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/core/CalendarUpdateParams.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/CmdContext.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Jobs.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/Operations.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

///
/// @brief Holds what the fake backend received, and what it is to deliver.
///
struct FakeBackendState
{
    std::optional<ecf::service::aviso::AvisoSubscribe> subscribed;
    int subscriptions = 0;
    std::vector<ecf::service::aviso::AvisoResponse> pending;
};

class FakeBackend : public ecf::service::aviso::BaseAvisoBackend {
public:
    explicit FakeBackend(std::shared_ptr<FakeBackendState> state)
        : state_{std::move(state)} {}

    void subscribe(const ecf::service::aviso::AvisoSubscribe& request) override {
        state_->subscribed = request;
        ++state_->subscriptions;
    }

    std::vector<ecf::service::aviso::AvisoResponse> drain() override {
        auto drained = std::move(state_->pending);
        state_->pending.clear();
        return drained;
    }

private:
    std::shared_ptr<FakeBackendState> state_;
};

///
/// @brief Registers a fake backend for the duration of a test case.
///
struct WithFakeBackend
{
    WithFakeBackend() {
        ecf::service::aviso::register_backend([s = state]() { return std::make_unique<FakeBackend>(s); });
    }
    ~WithFakeBackend() { ecf::service::aviso::register_backend({}); }

    std::shared_ptr<FakeBackendState> state = std::make_shared<FakeBackendState>();
};

const std::string definition = R"(
    suite s1
      family f1
        edit CLASS 'od'
        edit ECF_AVISO_URL 'https://example.com/aviso'
        edit ECF_AVISO_AUTH '/path/to/auth'
        task t1
          aviso --name A --listener '{ "event": "mars", "request": { "class": "%CLASS%" } }'
      endfamily
    endsuite
)";

std::shared_ptr<Task> load_task(Defs& defs) {
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_REQUIREM(parsedOK, {"Failed to parse definition: ", errorMsg});

    return defs.suites()[0]->familyVec()[0]->taskVec()[0];
}

///
/// @brief Loads a suite with an Aviso task `t` and an unrelated task `other`, with the given Aviso variables.
///
defs_ptr load_suite_with_aviso(const std::string& aviso_variables, const std::string& aviso_options = "") {
    std::string definition = "suite s\n" + aviso_variables +
                             "  task other\n"
                             "  task t\n"
                             "    aviso --name A --listener '{ \"event\": \"mars\" }'" +
                             aviso_options +
                             "\n"
                             "endsuite\n";

    defs_ptr defs = Defs::create();
    DefsStructureParser parser(defs.get(), definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_REQUIREM(parsedOK, {"Failed to parse definition: ", errorMsg});
    return defs;
}

const std::string aviso_variables = "  edit ECF_AVISO_URL 'http://aviso:8000'\n  edit ECF_AVISO_AUTH '/path/to/auth'\n";

ecf::service::aviso::AvisoNotification notification(std::uint64_t sequence) {
    return ecf::service::aviso::AvisoNotification{"mars", sequence, R"({"class": "od"})", "null"};
}

///
/// @brief Simulates the release of the node (the node leaves the queued state), and its later requeue.
///
void release_and_requeue(const ecf::AvisoAttr& aviso) {
    aviso.commit();
    aviso.start();
}

///
/// @brief Returns whether a job generation submits the given task.
///
bool submits(const defs_ptr& defs, const std::string& path) {
    Jobs jobs(defs.get());
    JobsParam jobsParam;
    jobs.generate(jobsParam);
    const auto& submitted = jobsParam.submitted();
    return std::any_of(
        submitted.begin(), submitted.end(), [&path](const auto& task) { return task->absNodePath() == path; });
}

node_ptr find(const defs_ptr& defs, const std::string& path) {
    auto node = defs->findAbsNode(path);
    ECF_REQUIREM(node, {"Node not found: ", path});
    return node;
}

///
/// @brief Loads a suite with a task `t`, whose clock starts at the given time.
///
defs_ptr load_suite_with_clock(const boost::posix_time::ptime& start) {
    defs_ptr defs = Defs::create();
    auto suite    = defs->add_suite("s");
    suite->addClock(ClockAttr(start));
    suite->addVariable(Variable("ECF_AVISO_URL", "http://aviso:8000"));
    suite->addVariable(Variable("ECF_AVISO_AUTH", "/path/to/auth"));
    suite->add_task("t");
    return defs;
}

boost::posix_time::time_duration hours(int h) {
    return boost::posix_time::hours(h);
}

///
/// @brief Simulates the job of the task, which starts and completes (i.e. the child commands, in a command context).
///
void run_job(Submittable& task) {
    ecf::CmdContext context;
    task.init("1234");
    task.complete();
}

///
/// @brief Advances the calendar, hour by hour, until the given time, and returns whether the task was submitted.
///
bool submits_before(const defs_ptr& defs, const std::string& path, const boost::posix_time::ptime& until) {
    while (defs->suites()[0]->calendar().suiteTime() < until) {
        if (submits(defs, path)) {
            return true;
        }
        defs->updateCalendar(ecf::CalendarUpdateParams(boost::posix_time::hours(1)));
    }
    return false;
}

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_AvisoAttr)

///
/// @brief Verifies that starting an Aviso attribute subscribes with the variables of its node substituted, and that
///        finishing it clears the active listener.
///
ECF_TEST_CASE(can_start_aviso_attribute_with_variable_substitution) {
    using namespace ecf;

    WithFakeBackend backend;

    Defs defs;
    auto task = load_task(defs);

    const auto& avisos = task->avisos();
    ECF_REQUIRE_EQUAL(avisos.size(), static_cast<size_t>(1));

    const auto& aviso = avisos[0];
    ECF_CHECK_EQUAL(aviso.name(), "A");
    ECF_CHECK_EQUAL(aviso.listener(), R"('{ "event": "mars", "request": { "class": "%CLASS%" } }')");
    ECF_CHECK_EQUAL(aviso.url(), "%ECF_AVISO_URL%");
    ECF_CHECK_EQUAL(aviso.auth(), "%ECF_AVISO_AUTH%");
    ECF_CHECK_EQUAL(aviso.active(), "");
    ECF_CHECK_EQUAL(aviso.reason(), "''");

    aviso.start();

    // Ensure that the variable substitution is done correctly
    ECF_CHECK_EQUAL(aviso.active(), R"({ "event": "mars", "request": { "class": "od" } })");
    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->path(), "/s1/f1/t1:A");
    ECF_CHECK_EQUAL(backend.state->subscribed->listener(), R"({ "event": "mars", "request": { "class": "od" } })");
    ECF_CHECK_EQUAL(backend.state->subscribed->url(), "https://example.com/aviso");
    ECF_CHECK_EQUAL(backend.state->subscribed->revision(), 0u);
    ECF_CHECK_EQUAL(backend.state->subscribed->auth(), "/path/to/auth");

    aviso.finish();

    // Ensure that, after finishing, the active listener is cleared
    ECF_CHECK_EQUAL(aviso.active(), R"()");
}

///
/// @brief Verifies that an Aviso attribute is free once notifications arrive, and that the release advances the
///        revision to the oldest one.
///
ECF_TEST_CASE(is_free_once_a_notification_is_received) {
    using namespace ecf;
    using namespace ecf::service::aviso;

    WithFakeBackend backend;

    Defs defs;
    auto task         = load_task(defs);
    const auto& aviso = task->avisos()[0];

    aviso.start();
    ECF_CHECK(!aviso.isFree());

    backend.state->pending.emplace_back(AvisoNotification{"mars", 5, R"({"class": "od"})", "null"});
    backend.state->pending.emplace_back(AvisoNotification{"mars", 9, R"({"class": "od"})", "null"});

    ECF_CHECK(aviso.isFree());
    ECF_CHECK(!task->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECK_EQUAL(aviso.reason(), "''");

    // The revision advances when the node is released, to the oldest notification
    aviso.commit();
    ECF_CHECK_EQUAL(aviso.revision(), 5u);

    aviso.finish();
}

///
/// @brief Verifies that an error from Aviso keeps the attribute held, sets the remote error flag of the node, and is
///        given as the reason.
///
ECF_TEST_CASE(is_not_free_when_an_error_is_received) {
    using namespace ecf;
    using namespace ecf::service::aviso;

    WithFakeBackend backend;

    Defs defs;
    auto task         = load_task(defs);
    const auto& aviso = task->avisos()[0];

    aviso.start();

    backend.state->pending.emplace_back(AvisoError{"connection refused"});

    ECF_CHECK(!aviso.isFree());
    ECF_CHECK(task->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECK_EQUAL(aviso.reason(), "'connection refused'");

    aviso.finish();
}

///
/// @brief Verifies that starting an Aviso attribute without a backend sets the remote error flag of the node and gives
///        the reason.
///
ECF_TEST_CASE(reports_error_when_no_backend_is_available) {
    using namespace ecf;

    Defs defs;
    auto task         = load_task(defs);
    const auto& aviso = task->avisos()[0];

    aviso.start();

    ECF_CHECK(!aviso.isFree());
    ECF_CHECK(task->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECK_EQUAL(aviso.reason(), "'" + std::string{ecf::service::aviso::no_backend} + "'");

    aviso.finish();
    ECF_CHECK_EQUAL(aviso.active(), R"()");
}

///
/// @brief Verifies that a suite begins although ECF_AVISO_URL is undefined, with only the Aviso task in error, still
///        queued and naming the variable.
///
ECF_TEST_CASE(begin_succeeds_when_aviso_url_cannot_be_resolved) {
    using namespace ecf;

    WithFakeBackend backend;

    // ECF_AVISO_URL is not defined
    auto defs = load_suite_with_aviso("  edit ECF_AVISO_AUTH '/path/to/auth'\n");

    ECF_REQUIRE_NO_THROW(defs->beginAll());

    // Only the Aviso task is affected: it stays queued, and shows why
    auto t     = find(defs, "/s/t");
    auto other = find(defs, "/s/other");
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
    ECF_CHECK(t->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECKM(t->avisos()[0].reason().find("ECF_AVISO_URL") != std::string::npos, t->avisos()[0].reason());
    ECF_CHECK(!other->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECK(!backend.state->subscribed.has_value());
}

///
/// @brief Verifies that a suite begins although ECF_AVISO_AUTH is undefined, with the Aviso task in error and naming
///        the variable.
///
ECF_TEST_CASE(begin_succeeds_when_aviso_credentials_cannot_be_resolved) {
    using namespace ecf;

    WithFakeBackend backend;

    // ECF_AVISO_AUTH is not defined
    auto defs = load_suite_with_aviso("  edit ECF_AVISO_URL 'http://aviso:8000'\n");

    ECF_REQUIRE_NO_THROW(defs->beginAll());

    auto t = find(defs, "/s/t");
    ECF_CHECK(t->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECKM(t->avisos()[0].reason().find("ECF_AVISO_AUTH") != std::string::npos, t->avisos()[0].reason());
}

///
/// @brief Verifies that a suite begins although ECF_AVISO_URL is empty, with the Aviso task in error and reporting the
///        empty URL.
///
ECF_TEST_CASE(begin_succeeds_when_aviso_url_is_empty) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso("  edit ECF_AVISO_URL ''\n  edit ECF_AVISO_AUTH '/path/to/auth'\n");

    ECF_REQUIRE_NO_THROW(defs->beginAll());

    auto t = find(defs, "/s/t");
    ECF_CHECK(t->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECKM(t->avisos()[0].reason().find("Aviso URL is empty") != std::string::npos, t->avisos()[0].reason());
}

///
/// @brief Verifies that the why of an Aviso attribute gives its error, and mentions a missing notification only when
///        there is no error.
///
ECF_TEST_CASE(why_reports_the_error_held_by_the_attribute) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso("  edit ECF_AVISO_URL ''\n  edit ECF_AVISO_AUTH '/path/to/auth'\n");
    ECF_REQUIRE_NO_THROW(defs->beginAll());
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(t->avisos()[0].has_error());

    // The reason names the error, rather than a missing notification
    std::string why;
    ECF_CHECK(t->avisos()[0].why(why));
    ECF_CHECKM(why.find("Aviso URL is empty") != std::string::npos, why);
    ECF_CHECKM(why.find("no notification received") == std::string::npos, why);

    // Without an error, the reason is the missing notification
    find(defs, "/s")->addVariable(Variable("ECF_AVISO_URL", "http://aviso:8000"));
    t->changeAviso("A", AvisoAttr::reload_option_value);
    ECF_REQUIRE(!t->avisos()[0].has_error());
    why.clear();
    ECF_CHECK(t->avisos()[0].why(why));
    ECF_CHECKM(why.find("no notification received") != std::string::npos, why);

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a requeue succeeds although ECF_AVISO_URL is undefined, and leaves the Aviso task queued and in
///        error.
///
ECF_TEST_CASE(requeue_succeeds_when_aviso_url_cannot_be_resolved) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso("  edit ECF_AVISO_AUTH '/path/to/auth'\n");
    ECF_REQUIRE_NO_THROW(defs->beginAll());

    ECF_REQUIRE_NO_THROW(defs->requeue());

    auto t = find(defs, "/s/t");
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
    ECF_CHECK(t->get_flag().is_set(Flag::REMOTE_ERROR));
}

///
/// @brief Verifies that a reload starts an Aviso attribute in error once its URL is defined, and clears the error of
///        the node.
///
ECF_TEST_CASE(reload_starts_aviso_once_configuration_is_fixed) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso("  edit ECF_AVISO_AUTH '/path/to/auth'\n");
    ECF_REQUIRE_NO_THROW(defs->beginAll());

    auto t = find(defs, "/s/t");
    ECF_REQUIRE(t->get_flag().is_set(Flag::REMOTE_ERROR));

    // Once the configuration is fixed, a reload (i.e. `alter change aviso A reload`) starts the attribute
    find(defs, "/s")->addVariable(Variable("ECF_AVISO_URL", "http://aviso:8000"));
    t->changeAviso("A", AvisoAttr::reload_option_value);

    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->url(), "http://aviso:8000");
    ECF_CHECK(!t->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECK_EQUAL(t->avisos()[0].reason(), "''");

    t->avisos()[0].finish();
}

///
/// @brief Verifies that each pending notification releases the node once, in order, with one notification consumed by
///        each release.
///
ECF_TEST_CASE(releases_once_per_notification) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs         = load_suite_with_aviso(aviso_variables);
    const auto& aviso = find(defs, "/s/t")->avisos()[0];
    aviso.start();

    backend.state->pending = {notification(1), notification(2), notification(3)};

    // Each release consumes exactly one notification, in order
    for (std::uint64_t expected = 1; expected <= 3; ++expected) {
        ECF_CHECK(aviso.isFree());
        release_and_requeue(aviso);
        ECF_CHECK_EQUAL(aviso.revision(), expected);
    }
    ECF_CHECK(!aviso.isFree());

    aviso.finish();
}

///
/// @brief Verifies that, with --collapse, all pending notifications release the node only once, and the revision
///        advances to the latest one.
///
ECF_TEST_CASE(releases_once_for_all_notifications_when_collapsing) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs         = load_suite_with_aviso(aviso_variables, " --collapse");
    const auto& aviso = find(defs, "/s/t")->avisos()[0];
    ECF_REQUIRE(aviso.collapse());
    aviso.start();

    backend.state->pending = {notification(1), notification(2), notification(3)};

    ECF_CHECK(aviso.isFree());
    release_and_requeue(aviso);
    ECF_CHECK_EQUAL(aviso.revision(), 3u);
    ECF_CHECK(!aviso.isFree());

    aviso.finish();
}

///
/// @brief Verifies that a notification delivered again after its consumption does not release the node a second time.
///
ECF_TEST_CASE(ignores_notifications_already_consumed) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs         = load_suite_with_aviso(aviso_variables);
    const auto& aviso = find(defs, "/s/t")->avisos()[0];
    aviso.start();

    backend.state->pending = {notification(1), notification(1)};
    ECF_CHECK(aviso.isFree());
    release_and_requeue(aviso);

    // A notification redelivered after being consumed does not release the node again
    backend.state->pending = {notification(1)};
    ECF_CHECK(!aviso.isFree());

    aviso.finish();
}

///
/// @brief Verifies that restarting an Aviso attribute before the release of the node keeps the received notification.
///
ECF_TEST_CASE(keeps_notification_when_restarted_before_release) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs         = load_suite_with_aviso(aviso_variables);
    const auto& aviso = find(defs, "/s/t")->avisos()[0];
    aviso.start();

    backend.state->pending = {notification(1)};
    ECF_CHECK(aviso.isFree());

    // The node is restarted (e.g. requeued while still queued) before being released: nothing is consumed
    aviso.start();
    ECF_CHECK_EQUAL(aviso.revision(), 0u);
    ECF_CHECK(aviso.isFree());

    release_and_requeue(aviso);
    ECF_CHECK_EQUAL(aviso.revision(), 1u);

    aviso.finish();
}

///
/// @brief Verifies that asking why a node is held does not consume a pending notification, which still releases the
///        task.
///
ECF_TEST_CASE(why_does_not_consume_the_notification) {
    // Querying why the node is held must not prevent the notification from releasing it

    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");

    backend.state->pending = {notification(1)};

    std::vector<std::string> reasons;
    t->top_down_why(reasons);

    ECF_CHECKM(submits(defs, "/s/t"), "Expected the notification to release the task, after a why()");
    ECF_CHECK_EQUAL(t->avisos()[0].revision(), 1u);

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a notification received while a time dependency holds the task is kept, and releases the task
///        once the time is reached.
///
ECF_TEST_CASE(notification_is_kept_while_another_dependency_holds_the_task) {
    // A notification received while a time dependency holds the task must release it once the time is reached

    using namespace ecf;

    WithFakeBackend backend;

    defs_ptr defs = Defs::create();
    auto suite    = defs->add_suite("s");
    suite->addClock(ClockAttr(
        boost::posix_time::ptime(boost::gregorian::date(2015, 6, 7), boost::posix_time::time_duration(8, 0, 0))));
    suite->addVariable(Variable("ECF_AVISO_URL", "http://aviso:8000"));
    suite->addVariable(Variable("ECF_AVISO_AUTH", "/path/to/auth"));
    auto t = suite->add_task("t");
    t->addTime(TimeAttr(TimeSlot(10, 0)));
    t->addAviso(AvisoAttr{t.get(), "A", R"({ "event": "mars" })", "%ECF_AVISO_URL%", 0, "%ECF_AVISO_AUTH%", ""});
    defs->beginAll();

    backend.state->pending = {notification(1)};

    // At 08:00 and 09:00, the time holds the task; at 10:00, the notification received earlier releases it
    CalendarUpdateParams one_hour(boost::posix_time::hours(1));
    ECF_CHECK(!submits(defs, "/s/t"));
    defs->updateCalendar(one_hour);
    ECF_CHECK(!submits(defs, "/s/t"));
    defs->updateCalendar(one_hour);
    ECF_CHECKM(submits(defs, "/s/t"), "Expected the notification to release the task at 10:00");

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a changed Aviso attribute stays attached to its node, and watches the new listener at once and
///        after a requeue.
///
ECF_TEST_CASE(change_keeps_attribute_attached_to_its_node) {
    // `alter change aviso` must keep the attribute attached to its node, and start the new configuration

    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(backend.state->subscribed.has_value());

    // i.e. `alter change aviso A "--listener '{ "event": "dissemination" }'" /s/t`
    t->changeAviso("A", R"(--listener '{ "event": "dissemination" }')");

    const auto& aviso = t->avisos()[0];
    ECF_CHECK(aviso.parent() == t.get());
    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->listener(), R"({ "event": "dissemination" })");

    // Once the task has run (its attribute finished), the changed attribute is started again on requeue
    t->avisos()[0].finish();
    backend.state->subscribed.reset();
    ECF_REQUIRE_NO_THROW(defs->requeue());
    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->listener(), R"({ "event": "dissemination" })");

    t->avisos()[0].finish();
}

///
/// @brief Verifies that an invalid change of an Aviso attribute throws, and leaves the previous attribute watching
///        without a new subscription.
///
ECF_TEST_CASE(invalid_change_keeps_previous_attribute_running) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 1);

    // i.e. `alter change aviso A "--polling 60 --listener '{ "event": "dissemination" }'" /s/t`, with a v1 option
    ECF_CHECK_THROW(t->changeAviso("A", R"(--polling 60 --listener '{ "event": "dissemination" }')"),
                    std::runtime_error);

    // The previous attribute keeps watching, and is released by the next notification
    const auto& aviso = t->avisos()[0];
    ECF_CHECK_EQUAL(aviso.active(), R"({ "event": "mars" })");
    ECF_CHECK_EQUAL(backend.state->subscriptions, 1);
    backend.state->pending.emplace_back(notification(1));
    ECF_CHECK(aviso.isFree());

    t->avisos()[0].finish();
}

///
/// @brief Verifies that changing an Aviso attribute in error, once its URL is defined, starts the new attribute and
///        clears the error of the node.
///
ECF_TEST_CASE(change_clears_error_of_replaced_attribute) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso("  edit ECF_AVISO_AUTH '/path/to/auth'\n");
    ECF_REQUIRE_NO_THROW(defs->beginAll());
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(t->get_flag().is_set(Flag::REMOTE_ERROR));

    // Once the configuration is fixed, the changed attribute is started, and the node is no longer in error
    find(defs, "/s")->addVariable(Variable("ECF_AVISO_URL", "http://aviso:8000"));
    t->changeAviso("A", R"(--listener '{ "event": "dissemination" }')");

    ECF_CHECK(!t->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->listener(), R"({ "event": "dissemination" })");

    t->avisos()[0].finish();
}

///
/// @brief Verifies that changing an Aviso attribute in error on a complete node clears the error of the node, without
///        starting the attribute.
///
ECF_TEST_CASE(change_clears_error_of_replaced_attribute_when_node_is_not_queued) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso("  edit ECF_AVISO_AUTH '/path/to/auth'\n");
    ECF_REQUIRE_NO_THROW(defs->beginAll());
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(t->get_flag().is_set(Flag::REMOTE_ERROR));

    // The changed attribute is not started while the node is not waiting for it, but the node is no longer in error
    t->setStateOnly(NState::COMPLETE);
    t->changeAviso("A", R"(--listener '{ "event": "dissemination" }')");

    ECF_CHECK(!t->get_flag().is_set(Flag::REMOTE_ERROR));
    ECF_CHECK_EQUAL(backend.state->subscriptions, 0);
}

///
/// @brief Verifies that an aborted task released by a notification is submitted again within ECF_TRIES, and waits for a
///        new notification once requeued.
///
ECF_TEST_CASE(aborted_task_released_by_aviso_is_resubmitted_within_ecf_tries) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables + "  edit ECF_TRIES 2\n");
    defs->beginAll();
    auto t = find(defs, "/s/t");

    // The notification releases the task, which is submitted and then aborts
    backend.state->pending = {notification(1)};
    ECF_REQUIREM(submits(defs, "/s/t"), "Expected the notification to release the task");
    t->set_state(NState::SUBMITTED);
    t->set_state(NState::ABORTED);
    ECF_REQUIRE_EQUAL(t->avisos()[0].revision(), 1u);

    // As a time attribute whose slot fired, the attribute stays free, so that the task is resubmitted (ECF_TRIES)
    const auto& aviso = t->avisos()[0];
    ECF_CHECK(aviso.isSetFree());
    ECF_CHECK(aviso.isFree());
    ECF_CHECKM(submits(defs, "/s/t"), "Expected the aborted task to be resubmitted");

    // Once the task is queued again, the attribute waits for the next notification
    ECF_REQUIRE_NO_THROW(defs->requeue());
    ECF_CHECK(!aviso.isSetFree());
    ECF_CHECK(!aviso.isFree());
    backend.state->pending = {notification(2)};
    ECF_CHECK(aviso.isFree());

    aviso.finish();
}

///
/// @brief Verifies that neither the begin nor a requeue starts the Aviso attribute of a task whose default status is
///        complete.
///
ECF_TEST_CASE(requeue_does_not_start_aviso_of_task_with_complete_default_status) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables, "\n    defstatus complete");
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE_EQUAL(t->state(), NState::COMPLETE);
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 0);

    // The requeue leaves the task complete, so that there is no notification to wait for
    ECF_REQUIRE_NO_THROW(defs->requeue());
    ECF_CHECK_EQUAL(t->state(), NState::COMPLETE);
    ECF_CHECK_EQUAL(backend.state->subscriptions, 0);
    ECF_CHECK(t->avisos()[0].active().empty());
}

///
/// @brief Verifies that forcing a complete task to queued starts its Aviso attribute again, from the revision already
///        consumed.
///
ECF_TEST_CASE(forcing_a_finished_task_queued_starts_the_aviso_again) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 1);

    // The task completes (e.g. after a release), which finishes the attribute
    backend.state->pending.emplace_back(notification(1));
    ECF_REQUIRE(t->avisos()[0].isFree());
    t->set_state(NState::COMPLETE);
    ECF_CHECK_EQUAL(t->avisos()[0].revision(), 1u);

    // i.e. `ecflow_client --force=queued /s/t`: the attribute watches again, after the consumed notification
    t->set_state(NState::QUEUED, true);
    ECF_CHECK_EQUAL(backend.state->subscriptions, 2);
    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->revision(), 1u);

    ECF_CHECK(!t->avisos()[0].isFree());
    backend.state->pending.emplace_back(notification(2));
    ECF_CHECK(t->avisos()[0].isFree());

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a task with --repeat is queued again when its state becomes complete, and is released by the
///        next notification.
///
ECF_TEST_CASE(task_with_repeat_is_requeued_on_completion) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables, " --repeat");
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(t->avisos()[0].repeat());
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 1);

    // The notification releases the task, which runs and completes
    backend.state->pending = {notification(1)};
    ECF_REQUIREM(submits(defs, "/s/t"), "Expected the notification to release the task");
    t->set_state(NState::ACTIVE);
    t->set_state(NState::COMPLETE);

    // The task is queued again, and the attribute watches again, after the consumed notification
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
    ECF_CHECK_EQUAL(backend.state->subscriptions, 2);
    ECF_REQUIRE(backend.state->subscribed.has_value());
    ECF_CHECK_EQUAL(backend.state->subscribed->revision(), 1u);

    ECF_CHECK(!t->avisos()[0].isFree());
    backend.state->pending = {notification(2)};
    ECF_CHECKM(submits(defs, "/s/t"), "Expected the next notification to release the task again");

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a task with --repeat is queued again each time its job completes, and is not released without a
///        new notification.
///
ECF_TEST_CASE(task_with_repeat_is_requeued_when_its_job_completes) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables, " --repeat");
    defs->beginAll();
    auto t = find(defs, "/s/t")->isSubmittable();
    ECF_REQUIRE(t);

    for (std::uint64_t sequence = 1; sequence <= 2; ++sequence) {
        // The notification releases the task, whose job starts and completes (i.e. the child commands)
        backend.state->pending = {notification(sequence)};
        ECF_REQUIREM(submits(defs, "/s/t"), {"Expected notification ", sequence, " to release the task"});
        t->init("1234");
        ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), std::to_string(sequence));
        t->complete();

        // The task is queued again, and the attribute watches again, after the consumed notification
        ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
        ECF_CHECK_EQUAL(t->avisos()[0].revision(), sequence);
        ECF_CHECK_EQUAL(backend.state->subscriptions, static_cast<int>(sequence) + 1);
        ECF_REQUIRE(backend.state->subscribed.has_value());
        ECF_CHECK_EQUAL(backend.state->subscribed->revision(), sequence);
        ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), std::to_string(sequence));
    }

    // Without a new notification, the task is not released
    backend.state->pending = {};
    ECF_CHECK(!submits(defs, "/s/t"));

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a task with --repeat and a day is released by each notification on the first matching day, but
///        not one week later.
///
ECF_TEST_CASE(task_with_repeat_and_day_is_released_on_the_first_matching_day_only) {
    using namespace ecf;

    WithFakeBackend backend;

    // Monday, 10:00
    auto defs = load_suite_with_clock(boost::posix_time::ptime(boost::gregorian::date(2015, 6, 8), hours(10)));
    auto t    = find(defs, "/s/t")->isSubmittable();
    t->addDay(DayAttr(DayAttr::MONDAY));
    t->addAviso(AvisoAttr{t, "A", R"({ "event": "mars" })", "%ECF_AVISO_URL%", 0, "%ECF_AVISO_AUTH%", "", false, true});
    defs->beginAll();

    // On the Monday, the day is not expired by the completion, and each notification releases the task
    for (std::uint64_t sequence = 1; sequence <= 2; ++sequence) {
        backend.state->pending = {notification(sequence)};
        ECF_REQUIREM(submits(defs, "/s/t"), {"Expected notification ", sequence, " to release the task"});
        run_job(*t);
        ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
        ECF_CHECK_EQUAL(t->avisos()[0].revision(), sequence);
        defs->updateCalendar(CalendarUpdateParams(hours(1)));
    }

    // As for a cron, the day matches only the date fixed when the task was begun, which a completion does not move
    // (only a manual requeue, or the increment of a parent repeat, does): the task is not released on the next Monday,
    // and stays queued
    ECF_REQUIRE(!submits_before(defs, "/s/t", boost::posix_time::ptime(boost::gregorian::date(2015, 6, 9), hours(0))));
    backend.state->pending = {notification(3)};
    ECF_CHECK(!submits_before(defs, "/s/t", boost::posix_time::ptime(boost::gregorian::date(2015, 6, 16), hours(0))));
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
    ECF_CHECK_EQUAL(t->avisos()[0].revision(), 2u);

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a task with --repeat and a time is released once at each daily time slot, with later
///        notifications kept for the next day.
///
ECF_TEST_CASE(task_with_repeat_and_time_is_released_once_per_time_slot) {
    using namespace ecf;

    WithFakeBackend backend;

    // Monday, 08:00
    auto defs = load_suite_with_clock(boost::posix_time::ptime(boost::gregorian::date(2015, 6, 8), hours(8)));
    auto t    = find(defs, "/s/t")->isSubmittable();
    t->addTime(TimeAttr(TimeSlot(10, 0)));
    t->addAviso(AvisoAttr{t, "A", R"({ "event": "mars" })", "%ECF_AVISO_URL%", 0, "%ECF_AVISO_AUTH%", "", false, true});
    defs->beginAll();

    // The notification waits for the time slot, at 10:00
    backend.state->pending = {notification(1)};
    ECF_CHECK(!submits_before(defs, "/s/t", boost::posix_time::ptime(boost::gregorian::date(2015, 6, 8), hours(10))));
    ECF_REQUIREM(submits(defs, "/s/t"), "Expected notification 1 to release the task at 10:00");
    run_job(*t);
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
    ECF_CHECK_EQUAL(t->avisos()[0].revision(), 1u);

    // The notifications received later wait for the next time slot, on the next day, where the oldest releases the
    // task
    backend.state->pending = {notification(2), notification(3)};
    defs->updateCalendar(CalendarUpdateParams(hours(1)));
    ECF_CHECK(!submits_before(defs, "/s/t", boost::posix_time::ptime(boost::gregorian::date(2015, 6, 9), hours(10))));
    ECF_REQUIREM(submits(defs, "/s/t"), "Expected notification 2 to release the task at 10:00 on the next day");
    ECF_CHECK_EQUAL(t->avisos()[0].revision(), 2u);

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a task whose Aviso attribute has no --repeat stays complete, and does not subscribe again.
///
ECF_TEST_CASE(task_without_repeat_stays_complete_on_completion) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(!t->avisos()[0].repeat());

    backend.state->pending = {notification(1)};
    ECF_REQUIREM(submits(defs, "/s/t"), "Expected the notification to release the task");
    t->set_state(NState::ACTIVE);
    t->set_state(NState::COMPLETE);

    ECF_CHECK_EQUAL(t->state(), NState::COMPLETE);
    ECF_CHECK_EQUAL(backend.state->subscriptions, 1);
    ECF_CHECK(t->avisos()[0].active().empty());
}

///
/// @brief Verifies that a task with --repeat run by a user without any notification is queued again on completion, with
///        no notification consumed.
///
ECF_TEST_CASE(task_with_repeat_is_requeued_after_interactive_run) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables, " --repeat");
    defs->beginAll();
    auto t = find(defs, "/s/t");

    // i.e. `ecflow_client --run /s/t`, without any notification received
    t->miss_next_time_slot();
    JobsParam jobsParam(false /* create jobs */);
    ECF_REQUIRE(t->run(jobsParam, true /* force */));
    // Without creating jobs, the run leaves the state untouched; the job submission is simulated
    t->set_state(NState::SUBMITTED);
    t->set_state(NState::ACTIVE);
    t->set_state(NState::COMPLETE);

    // The task is queued again, and no notification was consumed
    ECF_CHECK_EQUAL(t->state(), NState::QUEUED);
    ECF_CHECK_EQUAL(t->avisos()[0].revision(), 0u);
    ECF_CHECK_EQUAL(backend.state->subscriptions, 2);

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a task with a cron and an Aviso attribute is queued again on completion, with and without
///        --repeat.
///
ECF_TEST_CASE(task_with_cron_is_requeued_on_completion_with_or_without_repeat) {
    using namespace ecf;

    WithFakeBackend backend;

    for (const std::string repeat : {"", " --repeat"}) {
        ECF_TEST_CONTEXT("aviso options: '" << repeat << "'") {
            auto defs = load_suite_with_aviso(aviso_variables, repeat + "\n    cron 00:00 23:59 00:01");
            defs->beginAll();
            auto t = find(defs, "/s/t");

            // Any time attribute that allows the re-queue re-queues the task; a cron always allows it
            t->set_state(NState::ACTIVE);
            t->set_state(NState::COMPLETE);
            ECF_CHECK_EQUAL(t->state(), NState::QUEUED);

            t->avisos()[0].finish();
        }
    }
}

///
/// @brief Verifies that an alias stays complete on completion, although its Aviso attribute has the repeat option.
///
ECF_TEST_CASE(alias_with_repeat_is_not_requeued_on_completion) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");

    // The option is accepted on an alias, and has no effect, since an alias is never re-queued
    auto alias = t->isTask()->add_alias_only();
    alias->addAviso(AvisoAttr{alias.get(),
                              "B",
                              R"({ "event": "dissemination" })",
                              AvisoAttr::default_url,
                              0,
                              AvisoAttr::default_auth,
                              "",
                              false /* collapse */,
                              true /* repeat */});
    ECF_REQUIRE(alias->avisos()[0].repeat());

    alias->set_state(NState::ACTIVE);
    alias->set_state(NState::COMPLETE);
    ECF_CHECK_EQUAL(alias->state(), NState::COMPLETE);

    t->avisos()[0].finish();
}

///
/// @brief Verifies that the bootstrap of the server starts the Aviso attribute of a queued task, and that the shutdown
///        finishes it.
///
ECF_TEST_CASE(server_bootstrap_starts_and_shutdown_finishes_queued_aviso) {
    // The server (re)start traversal must start the Aviso attribute of a queued node, e.g. after loading a
    // checkpoint, and the halt/shutdown traversal must finish it

    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");

    // As after loading a checkpoint: the node is queued, but its attribute is not started
    t->avisos()[0].finish();
    backend.state->subscribed.reset();

    ecf::visit_all(*defs, BootstrapDefs{});
    ECF_REQUIREM(backend.state->subscribed.has_value(), "Expected the bootstrap to start the attribute");
    ECF_CHECK_EQUAL(t->avisos()[0].active(), R"({ "event": "mars" })");

    ecf::visit_all(*defs, ShutdownDefs{});
    ECF_CHECKM(t->avisos()[0].active().empty(), "Expected the shutdown to finish the attribute");
}

///
/// @brief Verifies that the bootstrap of the server starts the Aviso attribute of a queued alias, and that the shutdown
///        finishes it.
///
ECF_TEST_CASE(server_bootstrap_starts_and_shutdown_finishes_queued_aviso_of_alias) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 1);

    // As after loading a checkpoint: the alias is queued, but its attribute is not started
    auto alias = t->isTask()->add_alias_only();
    alias->addAviso(AvisoAttr{
        alias.get(), "B", R"({ "event": "dissemination" })", AvisoAttr::default_url, 0, AvisoAttr::default_auth, ""});
    ECF_REQUIRE_EQUAL(alias->state(), NState::QUEUED);
    ECF_REQUIRE(alias->avisos()[0].active().empty());

    ecf::visit_all(*defs, BootstrapDefs{});
    ECF_CHECK_EQUAL(backend.state->subscriptions, 2);
    ECF_CHECK_EQUAL(alias->avisos()[0].active(), R"({ "event": "dissemination" })");

    ecf::visit_all(*defs, ShutdownDefs{});
    ECF_CHECK(alias->avisos()[0].active().empty());
    ECF_CHECK(t->avisos()[0].active().empty());
}

///
/// @brief Verifies that a node with an Aviso attribute has the event variables before any release, with an empty type
///        and sequence 0, and other nodes do not.
///
ECF_TEST_CASE(generated_variables_are_defined_before_any_release) {
    using namespace ecf;

    auto defs = load_suite_with_aviso(aviso_variables);
    auto t    = find(defs, "/s/t");

    std::vector<Variable> vars;
    t->gen_variables(vars);

    for (const auto* name : {AvisoAttr::genvar_event_type,
                             AvisoAttr::genvar_event_sequence,
                             AvisoAttr::genvar_event_data_identifier,
                             AvisoAttr::genvar_event_data_payload}) {
        ECF_CHECKM(std::any_of(vars.begin(), vars.end(), [name](const auto& v) { return v.name() == name; }),
                   {"Expected generated variable ", name});
        ECF_CHECKM(!t->findGenVariable(name).empty(), {"Expected to find generated variable ", name});
    }
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_type).value(), "");
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "0");

    // A node without an Aviso attribute does not define them
    ECF_CHECK(find(defs, "/s/other")->findGenVariable(AvisoAttr::genvar_event_type).empty());
}

///
/// @brief Verifies that the event variables hold the type, sequence, identifier and payload of the notification that
///        released the task, for use in its job.
///
ECF_TEST_CASE(generated_variables_describe_the_notification_that_released_the_node) {
    using namespace ecf;
    using namespace ecf::service::aviso;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");

    backend.state->pending = {
        AvisoNotification{"mars", 7, R"({"class":"od","step":"6"})", R"({"location":"file:///x"})"}};

    ECF_REQUIREM(submits(defs, "/s/t"), "Expected the notification to release the task");

    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_type).value(), "mars");
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "7");
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_data_identifier).value(),
                    R"({"class":"od","step":"6"})");
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_data_payload).value(), R"({"location":"file:///x"})");

    // The variables are available to the job, as any other variable
    std::string line = "%ECF_AVISO_EVENT_TYPE%@%ECF_AVISO_EVENT_SEQUENCE% %ECF_AVISO_EVENT_DATA_PAYLOAD%";
    ECF_REQUIRE(t->variableSubstitution(line));
    ECF_CHECK_EQUAL(line, R"(mars@7 {"location":"file:///x"})");

    t->avisos()[0].finish();
}

///
/// @brief Verifies that the event variables already describe the notification once the attribute is free, while the
///        node is still queued and before the notification is committed.
///
ECF_TEST_CASE(generated_variables_describe_the_notification_while_the_job_is_generated) {
    using namespace ecf;
    using namespace ecf::service::aviso;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t            = find(defs, "/s/t");
    const auto& aviso = t->avisos()[0];

    backend.state->pending = {AvisoNotification{"mars", 7, R"({"class":"od"})", R"({"location":"file:///x"})"}};

    // The job is generated while the node is still queued, i.e. once the notification releases the node, but
    // before the node leaves the queued state (when the notification is committed)
    ECF_REQUIRE(aviso.isFree());

    std::string line = "%ECF_AVISO_EVENT_TYPE%@%ECF_AVISO_EVENT_SEQUENCE% %ECF_AVISO_EVENT_DATA_PAYLOAD%";
    ECF_REQUIRE(t->variableSubstitution(line));
    ECF_CHECK_EQUAL(line, R"(mars@7 {"location":"file:///x"})");

    aviso.finish();
}

///
/// @brief Verifies that the event variables change to the next notification at each release, and keep it after the
///        requeue.
///
ECF_TEST_CASE(generated_variables_follow_each_release) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs         = load_suite_with_aviso(aviso_variables);
    auto t            = find(defs, "/s/t");
    const auto& aviso = t->avisos()[0];
    aviso.start();

    backend.state->pending = {notification(1), notification(2)};

    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "0");

    // Held to release the node: the variables describe the notification, before and after it is consumed
    ECF_CHECK(aviso.isFree());
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "1");
    release_and_requeue(aviso);
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "1");

    ECF_CHECK(aviso.isFree());
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "2");
    release_and_requeue(aviso);
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "2");

    aviso.finish();
}

///
/// @brief Verifies that, with --collapse, the event variables describe the latest of the pending notifications.
///
ECF_TEST_CASE(generated_variables_describe_the_latest_notification_when_collapsing) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs         = load_suite_with_aviso(aviso_variables, " --collapse");
    auto t            = find(defs, "/s/t");
    const auto& aviso = t->avisos()[0];
    aviso.start();

    backend.state->pending = {notification(1), notification(2), notification(3)};

    ECF_CHECK(aviso.isFree());
    release_and_requeue(aviso);
    ECF_CHECK_EQUAL(t->findGenVariable(AvisoAttr::genvar_event_sequence).value(), "3");

    aviso.finish();
}

///
/// @brief Verifies that an Aviso attribute can be added to a task or an alias, and is refused on a family or a suite.
///
ECF_TEST_CASE(aviso_is_only_allowed_on_tasks_and_aliases) {
    using namespace ecf;

    Defs defs;
    auto s = defs.add_suite("s");
    auto f = s->add_family("f");
    auto t = f->add_task("t");
    auto a = t->add_alias_only();

    const AvisoAttr aviso{
        nullptr, "A", R"({ "event": "mars" })", AvisoAttr::default_url, 0, AvisoAttr::default_auth, ""};

    ECF_CHECK_NO_THROW(t->addAviso(aviso));
    ECF_CHECK_NO_THROW(a->addAviso(aviso));

    // Families and suites have no job, so a notification would never be consumed
    ECF_CHECK_THROW(f->addAviso(aviso), std::runtime_error);
    ECF_CHECK_THROW(s->addAviso(aviso), std::runtime_error);
    ECF_CHECK(f->avisos().empty());
    ECF_CHECK(s->avisos().empty());
}

///
/// @brief Verifies that definitions are not equal when only an Aviso or a mirror attribute differs.
///
ECF_TEST_CASE(node_equality_compares_aviso_and_mirror_attributes) {
    using namespace ecf;

    const std::string definition = "suite s\n"
                                   "  task a\n"
                                   "    aviso --name A --listener '{ \"event\": \"mars\" }'\n"
                                   "  task m\n"
                                   "    mirror --name M --remote_path /x\n"
                                   "endsuite\n";
    auto parse                   = [&definition]() {
        defs_ptr defs = Defs::create();
        DefsStructureParser parser(defs.get(), definition, true);
        std::string errorMsg, warningMsg;
        ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});
        return defs;
    };
    auto lhs = parse();
    auto rhs = parse();
    ECF_CHECK(*lhs == *rhs);

    // A difference in an Aviso attribute makes the nodes differ
    find(rhs, "/s/a")->avisos()[0].setFree();
    ECF_CHECK(!(*lhs == *rhs));
    find(lhs, "/s/a")->avisos()[0].setFree();
    ECF_CHECK(*lhs == *rhs);

    // A difference in a Mirror attribute makes the nodes differ
    find(rhs, "/s/m")->changeMirror("M", "--remote_path /y");
    ECF_CHECK(!(*lhs == *rhs));
}

///
/// @brief Verifies that the copy of a task has the Aviso attribute attached to the copy, without receiving the
///        notifications of the original.
///
ECF_TEST_CASE(copy_of_a_task_keeps_a_detached_aviso) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 1);

    // The copy holds the attribute, attached to the copy, without the connection of the original (e.g. an archive)
    Task copy{*t->isTask()};
    ECF_REQUIRE_EQUAL(copy.avisos().size(), 1u);
    ECF_CHECK_EQUAL(copy.avisos()[0].listener(), t->avisos()[0].listener());
    ECF_CHECK(copy.avisos()[0].parent() == &copy);
    backend.state->pending.emplace_back(notification(1));
    ECF_CHECK(!copy.avisos()[0].isFree());
    ECF_CHECK(t->avisos()[0].isFree());

    t->avisos()[0].finish();
}

///
/// @brief Verifies that a node cannot have both an Aviso and a mirror attribute, whichever is added first.
///
ECF_TEST_CASE(aviso_is_not_allowed_on_a_node_with_a_mirror) {
    using namespace ecf;

    Defs defs;
    auto s  = defs.add_suite("s");
    auto t1 = s->add_task("t1");
    auto t2 = s->add_task("t2");

    const AvisoAttr aviso{
        nullptr, "A", R"({ "event": "mars" })", AvisoAttr::default_url, 0, AvisoAttr::default_auth, ""};
    const MirrorAttr mirror{nullptr,
                            "M",
                            "/s/t",
                            MirrorAttr::default_remote_host,
                            MirrorAttr::default_remote_port,
                            MirrorAttr::default_polling,
                            false,
                            MirrorAttr::default_remote_auth,
                            "",
                            false};

    // A mirrored node takes its state from the remote node, which a release by a notification would contradict
    t1->addMirror(mirror);
    ECF_CHECK_THROW(t1->addAviso(aviso), std::runtime_error);
    ECF_CHECK(t1->avisos().empty());

    t2->addAviso(aviso);
    ECF_CHECK_THROW(t2->addMirror(mirror), std::runtime_error);
    ECF_CHECK(t2->mirrors().empty());
}

///
/// @brief Verifies that starting a running Aviso attribute again keeps its configuration, and that only a reload
///        applies a changed variable.
///
ECF_TEST_CASE(starting_a_running_attribute_keeps_its_configuration) {
    using namespace ecf;

    WithFakeBackend backend;

    auto defs = load_suite_with_aviso(aviso_variables);
    defs->beginAll();
    auto t            = find(defs, "/s/t");
    const auto& aviso = t->avisos()[0];
    ECF_REQUIRE_EQUAL(backend.state->subscriptions, 1);
    const auto active = aviso.active();

    // The configuration changes while the attribute runs; starting it again (e.g. requeue of the queued node)
    // keeps the running watch and its configuration, without reporting an error on the unused configuration
    defs->findAbsNode("/s")->addVariable(Variable("ECF_AVISO_URL", ""));
    aviso.start();

    ECF_CHECK_EQUAL(backend.state->subscriptions, 1);
    ECF_CHECK_EQUAL(aviso.active(), active);
    ECF_CHECK(!aviso.has_error());
    ECF_CHECK(!t->get_flag().is_set(Flag::REMOTE_ERROR));

    // A reload applies the new configuration
    t->changeAviso("A", AvisoAttr::reload_option_value);
    ECF_CHECK(aviso.has_error());
    ECF_CHECK(t->get_flag().is_set(Flag::REMOTE_ERROR));

    aviso.finish();
}

///
/// @brief Verifies that deleting an Aviso attribute in error also clears the remote error flag of its node.
///
ECF_TEST_CASE(deleting_an_attribute_in_error_clears_the_error_flag) {
    using namespace ecf;

    WithFakeBackend backend;

    // ECF_AVISO_URL is not defined
    auto defs = load_suite_with_aviso("  edit ECF_AVISO_AUTH '/path/to/auth'\n");
    defs->beginAll();
    auto t = find(defs, "/s/t");
    ECF_REQUIRE(t->get_flag().is_set(Flag::REMOTE_ERROR));

    // The deleted attribute no longer holds the node in error
    t->deleteAviso("A");
    ECF_CHECK(t->avisos().empty());
    ECF_CHECK(!t->get_flag().is_set(Flag::REMOTE_ERROR));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
