// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "MockServer.hpp"
#include "MyDefsFixture.hpp"
#include "ecflow/base/ClientToServerRequest.hpp"
#include "ecflow/base/ServerProtocol.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/Stats.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/base/stc/ServerToClientCmd.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/TestLog.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::test::scaffold::TestLog;

///
///   Tests for `Stats` command
///    - check that the 'number of suits' is correctly reported
///    - check that the 'requests per second' is correctly reported
///

namespace {

std::string extract_report_value(const std::string& report, const std::string& label) {
    std::vector<std::string> lines;
    ecf::algorithm::split_at(lines, report, "\n");
    for (const auto& token : lines) {
        if (token.find(label) != std::string::npos) {
            // Important!
            //   By convention, the labels in report by `Stats` have a specific width
            //   If this convention changes, the test will fail
            return token.substr(Stats::width + 2 /* amount of spaces before label */);
        }
    }
    throw std::runtime_error("Unable to find requested label");
}

int extract_number_of_suites(const std::string& report) {
    auto entry = extract_report_value(report, "Number of Suites");
    return ecf::convert_to<int>(entry);
}

std::string extract_request_per_second(const std::string& report) {
    auto entry = extract_report_value(report, "Request/s per 1,5,15,30,60 min");
    return entry;
}

std::string extract_protocol(const std::string& report) {
    return extract_report_value(report, "Protocol");
}

} // namespace

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_StatsCmd)

///
/// @brief Verifies that the report of the --stats command gives the number of suites in the definition.
///
ECF_TEST_CASE(is_able_to_report_number_of_suites) {

    TestLog test_log("test_stats_cmd__reports_number_of_suites.log");

    Defs defs;
    // Considering 3 suites, to be reported by `Stats`
    defs.addSuite(Suite::create("some_suite"));
    defs.addSuite(Suite::create("another_suite"));
    defs.addSuite(Suite::create("yet_another_suite"));

    MockServer server(&defs);

    // Execute `Stats` command
    {
        auto command = std::make_shared<CtsCmd>(CtsCmd::STATS);

        ClientToServerRequest request;
        request.set_cmd(command);

        try {
            auto reply = request.handleRequest(&server);
            if (reply) {
                ECF_REQUIRE(reply->ok());

                auto no_of_suites = extract_number_of_suites(reply->get_string());
                ECF_REQUIRE(no_of_suites == 3);
            }
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Unexpected exception : ", e.what(), " : ", request});
        }
    }
}

///
/// @brief Verifies that the report of the --stats command gives the request rates over the last 1, 5, 15, 30 and 60
///        minutes, computed from the samples in the correct order.
///
ECF_TEST_CASE(is_able_to_report_requests_per_second) {

    TestLog test_log("test_stats_cmd__reports_requests_per_second.log");

    Defs defs;

    MockServer server(&defs);

    // Simulate some fictitious server load to report statistics
    int polling = 60; // every 60 seconds
    int samples = 60; // to cover 1 hour 'uptime'
    for (int i = 0; i < samples; ++i) {
        int sample = 30 + (samples - i - 1);
        // Note: the request counter sample varies to allow checking that the
        // measurements are processed in the correct order
        server.stats().request_count_ = sample;
        server.stats().update_stats(polling);
    }

    // Execute `Stats` command
    {
        auto command = std::make_shared<CtsCmd>(CtsCmd::STATS);

        ClientToServerRequest request;
        request.set_cmd(command);

        try {
            auto reply = request.handleRequest(&server);
            if (reply) {
                ECF_REQUIRE(reply->ok());

                auto requests_per_second = extract_request_per_second(reply->get_string());
                ECF_REQUIRE(requests_per_second == "0.50 0.53 0.62 0.74 0.99");
            }
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Unexpected exception : ", e.what(), " : ", request});
        }
    }
}

///
/// @brief Verifies that the report of the --stats command shows the designation of the protocol (TCP/IP with SSL)
///        instead of its stored form.
///
ECF_TEST_CASE(is_able_to_report_protocol) {

    TestLog test_log("test_stats_cmd__reports_protocol.log");

    Defs defs;

    MockServer server(&defs);
    // SSL is chosen because its encoding (SSL) and its designation (TCP/IP with SSL) differ, so the
    // assertion below distinguishes the stored form from the displayed one.
    server.stats().protocol_ = ecf::Enumerate<ecf::Protocol>::to_string(ecf::Protocol::Ssl).value();

    // Execute `Stats` command
    {
        auto command = std::make_shared<CtsCmd>(CtsCmd::STATS);

        ClientToServerRequest request;
        request.set_cmd(command);

        try {
            auto reply = request.handleRequest(&server);
            if (reply) {
                ECF_REQUIRE(reply->ok());

                auto protocol = extract_protocol(reply->get_string());
                ECF_REQUIREM(protocol == ecf::to_ui_designation(ecf::Protocol::Ssl),
                             {"expected the report to show the designation, but found ", protocol});
            }
        }
        catch (std::exception& e) {
            ECF_CHECKM(false, {"Unexpected exception : ", e.what(), " : ", request});
        }
    }
}

///
/// @brief Verifies that the protocol held by the server statistics survives serialisation, as needed to send it to the
///        client.
///
ECF_TEST_CASE(is_able_to_preserve_protocol_when_serialised) {

    // The `protocol_` member must survive a serialise/deserialise round trip,
    // since `Stats` is sent from server to client over the wire using this mechanism.

    Stats saved;
    saved.protocol_ = ecf::Enumerate<ecf::Protocol>::to_string(ecf::Protocol::Ssl).value();

    std::string archive_data;
    ecf::save_as_string(archive_data, saved);

    Stats restored;
    ecf::restore_from_string(archive_data, restored);

    ECF_REQUIREM(restored.protocol_ == saved.protocol_,
                 {"protocol_ was not preserved by (de)serialisation: expected '",
                  saved.protocol_,
                  "', got '",
                  restored.protocol_,
                  "'"});
}

///
/// @brief Verifies that the statistics report shows SSL as disabled by default, and otherwise the requested lookup
///        order and the certificate found on two ECF_SSL lines.
///
ECF_TEST_CASE(is_able_to_report_ssl_request_and_selected_certificate) {
    // Returns the values of every report line labelled ECF_SSL, in order
    auto ssl_lines = [](const Stats& stats) {
        std::ostringstream os;
        stats.show(os);
        std::vector<std::string> values;
        std::istringstream lines(os.str());
        for (std::string line; std::getline(lines, line);) {
            if (line.rfind("  ECF_SSL ", 0) == 0) {
                values.push_back(line.substr(Stats::width + 2 /* amount of spaces before label */));
            }
        }
        return values;
    };

    Stats stats;
    ECF_REQUIRE_EQUAL(ssl_lines(stats).size(), 1U);
    ECF_CHECK_EQUAL(ssl_lines(stats)[0], "disabled");

    stats.ECF_SSL_             = "X (server-specific certificate first, shared certificate as fallback)";
    stats.ECF_SSL_CERTIFICATE_ = "found shared certificate: server.crt";
    const auto lines           = ssl_lines(stats);
    ECF_REQUIRE_EQUAL(lines.size(), 2U);
    ECF_CHECK_EQUAL(lines[0], stats.ECF_SSL_);
    ECF_CHECK_EQUAL(lines[1], stats.ECF_SSL_CERTIFICATE_);
}

///
/// @brief Verifies that the SSL request and the selected certificate held by the server statistics survive
///        serialisation.
///
ECF_TEST_CASE(is_able_to_preserve_selected_certificate_when_serialised) {
    Stats saved;
    saved.ECF_SSL_             = "1 (shared certificate first, server-specific certificate as fallback)";
    saved.ECF_SSL_CERTIFICATE_ = "found server-specific certificate: somehost.3141.crt";

    std::string archive_data;
    ecf::save_as_string(archive_data, saved);

    Stats restored;
    ecf::restore_from_string(archive_data, restored);

    ECF_CHECK_EQUAL(restored.ECF_SSL_, saved.ECF_SSL_);
    ECF_CHECK_EQUAL(restored.ECF_SSL_CERTIFICATE_, saved.ECF_SSL_CERTIFICATE_);
}

///
/// @brief The statistics state that Personas are enabled, and hold no line about them otherwise; the state survives
///        serialisation (R-CFG-0510, R-CFG-0520).
///
ECF_TEST_CASE(is_able_to_report_personas) {
    auto shown = [](const Stats& stats) {
        std::ostringstream os;
        stats.show(os);
        return os.str();
    };
    Stats stats;
    ECF_CHECKM(shown(stats).find("Persona") == std::string::npos, shown(stats));

    stats.personas_ = true;
    std::istringstream lines(shown(stats));
    std::vector<std::string> found;
    for (std::string line; std::getline(lines, line);) {
        if (line.find("Persona") != std::string::npos) {
            found.push_back(line);
        }
    }
    ECF_REQUIRE_EQUAL(found.size(), 1U);
    ECF_CHECK_EQUAL(found.front().rfind("  Personas ", 0), 0U);
    ECF_CHECK_EQUAL(found.front().substr(Stats::width + 2), "enabled");

    // The default Persona, on a line of its own, only when set (R-CFG-1170)
    stats.default_persona_ = "ecflow-default";
    ECF_CHECKM(shown(stats).find("  Default Persona ") != std::string::npos, shown(stats));
    ECF_CHECKM(shown(stats).find("ecflow-default") != std::string::npos, shown(stats));
    {
        Stats copied(stats);
        ECF_CHECK_EQUAL(copied.default_persona_, "ecflow-default");
        Stats assigned;
        assigned = stats;
        ECF_CHECK_EQUAL(assigned.default_persona_, "ecflow-default");
    }
    stats.default_persona_.clear();

    std::string archive_data;
    ecf::save_as_string(archive_data, stats);
    Stats restored;
    ecf::restore_from_string(archive_data, restored);
    ECF_CHECK(restored.personas_);

    // Copied and assigned, each way, including disabled statistics over enabled ones
    for (const bool enabled : {true, false}) {
        Stats source;
        source.personas_ = enabled;
        const Stats copied(source);
        ECF_CHECK_EQUAL(copied.personas_, enabled);
        Stats assigned;
        assigned.personas_ = !enabled;
        assigned           = source;
        ECF_CHECK_EQUAL(assigned.personas_, enabled);
    }
}

///
/// @brief Statistics of version 3, from a server that knows nothing of Personas, read into an object that held them
///        enabled, leave them disabled; statistics of version 4 hold the flag (CP2 review).
///
ECF_TEST_CASE(is_able_to_read_statistics_of_version_3) {
    Stats saved;
    saved.personas_        = true;
    saved.default_persona_ = "ecflow-default";
    std::string archive_data;
    ecf::save_as_string(archive_data, saved);
    ECF_REQUIREM(archive_data.find("\"cereal_class_version\": 4") != std::string::npos, archive_data);

    // The archive of version 3: the same, without its last two members, the flag and the default Persona (the members
    // are written by position)
    std::string older = archive_data;
    older.replace(older.find("\"cereal_class_version\": 4"), 25, "\"cereal_class_version\": 3");
    for (const auto* expected : {"ecflow-default", "true"}) {
        const auto last  = older.rfind("\"value");
        const auto start = older.rfind(',', last);
        const auto end   = older.find('\n', last);
        ECF_REQUIRE(last != std::string::npos && start != std::string::npos && end != std::string::npos);
        ECF_REQUIREM(older.substr(last, end - last).find(expected) != std::string::npos, older.substr(last));
        older.erase(start, end - start);
    }

    Stats restored;
    restored.personas_        = true;
    restored.default_persona_ = "held before";
    ecf::restore_from_string(older, restored);
    ECF_CHECK(!restored.personas_);
    ECF_CHECK(restored.default_persona_.empty());

    Stats current;
    ecf::restore_from_string(archive_data, current);
    ECF_CHECK(current.personas_);
    ECF_CHECK_EQUAL(current.default_persona_, "ecflow-default");
}

///
/// @brief The reply to a request for the statistics of the server carries whether Personas are enabled, as the server
///        holds it at each request (R-CFG-0510).
///
ECF_TEST_CASE(is_able_to_reply_personas_with_the_server_statistics) {
    TestLog test_log("test_stats_cmd__reply_personas.log");
    Defs defs;
    MockServer server(&defs);
    for (const bool enabled : {true, false, true}) {
        server.stats().personas_ = enabled;
        ClientToServerRequest request;
        request.set_cmd(std::make_shared<CtsCmd>(CtsCmd::STATS_SERVER));
        auto reply = request.handleRequest(&server);
        ECF_REQUIRE(reply);
        ServerReply server_reply;
        reply->handle_server_response(server_reply, request.get_cmd(), false);
        ECF_CHECK_EQUAL(server_reply.stats().personas_, enabled);
    }
}

///
/// @brief Verifies that the statistics report has a section with the authorisation mode, the denials and audits per
///        command and the filtering costs, absent when no mode is set.
///
ECF_TEST_CASE(is_able_to_report_authorisation) {
    // the mode, the denials per command, and the cost of per-requester content
    Stats stats;
    stats.authorisation_mode_ = "permissions";
    stats.record_denial("--suspend");
    stats.record_denial("--suspend");
    stats.record_denial("--resume");
    stats.record_audited("--kill");
    stats.record_filtered_reply(1500);
    stats.record_filtered_reply(500);
    stats.readable_sets_ = 3;

    std::ostringstream os;
    stats.show(os);
    const std::string report = os.str();
    ECF_CHECK(report.find("Authorisation\n") != std::string::npos);
    ECF_CHECK_EQUAL(extract_report_value(report, "Mode"), "permissions");
    ECF_CHECK_EQUAL(extract_report_value(report, "Denied --suspend"), "2");
    ECF_CHECK_EQUAL(extract_report_value(report, "Denied --resume"), "1");
    ECF_CHECK_EQUAL(extract_report_value(report, "Audited --kill"), "1");
    ECF_CHECK_EQUAL(extract_report_value(report, "Filtered replies"), "2");
    ECF_CHECK_EQUAL(extract_report_value(report, "Filtering time"), "2.000 (ms)");
    ECF_CHECK_EQUAL(extract_report_value(report, "Readable sets cached"), "3");

    // Without a mode (e.g. an older server), the section is absent
    std::ostringstream none;
    Stats{}.show(none);
    ECF_CHECK(none.str().find("Authorisation\n") == std::string::npos);
}

///
/// @brief Verifies that the authorisation statistics survive serialisation and copying, and that a reset clears the
///        counters but keeps the mode.
///
ECF_TEST_CASE(is_able_to_preserve_authorisation_when_serialised_and_reset) {
    Stats saved;
    saved.authorisation_mode_ = "permissions (audit only)";
    saved.record_denial("--suspend");
    saved.record_audited("--kill");
    saved.record_filtered_reply(42);
    saved.readable_sets_ = 2;

    std::string archive_data;
    ecf::save_as_string(archive_data, saved);
    Stats restored;
    ecf::restore_from_string(archive_data, restored);
    ECF_CHECK_EQUAL(restored.authorisation_mode_, saved.authorisation_mode_);
    ECF_CHECK(restored.denials_ == saved.denials_);
    ECF_CHECK(restored.audited_ == saved.audited_);
    ECF_CHECK_EQUAL(restored.filtered_replies_, 1U);
    ECF_CHECK_EQUAL(restored.filtering_time_us_, 42U);
    ECF_CHECK_EQUAL(restored.readable_sets_, 2U);

    // A copy keeps them; a reset clears the counters, not the mode
    Stats copy(saved);
    ECF_CHECK(copy.denials_ == saved.denials_);
    ECF_CHECK_EQUAL(copy.filtering_time_us_, 42U);
    copy.reset();
    ECF_CHECK(copy.denials_.empty());
    ECF_CHECK(copy.audited_.empty());
    ECF_CHECK_EQUAL(copy.filtered_replies_, 0U);
    ECF_CHECK_EQUAL(copy.filtering_time_us_, 0U);
    ECF_CHECK_EQUAL(copy.authorisation_mode_, saved.authorisation_mode_);
}

///
/// @brief Verifies that statistics of version 3, without the authorisation members, are read with those members empty
///        and reported without an Authorisation section.
///
ECF_TEST_CASE(is_able_to_read_statistics_of_an_older_server) {
    // A server predating version 4 sends version 3, without the authorisation members, which are then left empty
    Stats saved;
    saved.protocol_            = ecf::Enumerate<ecf::Protocol>::to_string(ecf::Protocol::Ssl).value();
    saved.ECF_SSL_CERTIFICATE_ = "found shared certificate: server.crt";
    saved.authorisation_mode_  = "permissions";
    saved.record_denial("--suspend");
    std::string archive_data;
    ecf::save_as_string(archive_data, saved);

    auto archive = nlohmann::ordered_json::parse(archive_data);
    auto& object = archive.begin().value();
    ECF_REQUIRE_EQUAL(object.at("cereal_class_version").get<int>(), 4);
    object["cereal_class_version"] = 3;
    for (int i = 0; i < 8; ++i) { // the eight members of version 4, written last: authorisation, then Personas
        auto last = object.end();
        object.erase(std::prev(last).key());
    }

    Stats restored;
    ecf::restore_from_string(archive.dump(), restored);
    ECF_CHECK_EQUAL(restored.protocol_, saved.protocol_);
    ECF_CHECK_EQUAL(restored.ECF_SSL_CERTIFICATE_, saved.ECF_SSL_CERTIFICATE_);
    ECF_CHECK(restored.authorisation_mode_.empty());
    ECF_CHECK(restored.denials_.empty());

    // ... and its report has no Authorisation section
    std::ostringstream os;
    restored.show(os);
    ECF_CHECK(os.str().find("Authorisation\n") == std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
