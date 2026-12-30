// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <string>

#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_MirrorAttr)

///
/// @brief Verifies that a mirror with only a name and a remote path is parsed, with the default host, port and polling,
///        and without SSL or propagation.
///
ECF_TEST_CASE(can_parse_mirror_attribute_on_task_with_default_parameters) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          family f1
            task t1
              mirror --name A --remote_path /s1/f1/t2
          endfamily
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_CHECKM(parsedOK, {"Failed to parse definition: ", errorMsg});

    const auto& suites = defs.suites();
    ECF_CHECK_EQUAL(suites.size(), static_cast<size_t>(1));

    const auto& families = suites[0]->familyVec();
    ECF_CHECK_EQUAL(families.size(), static_cast<size_t>(1));

    const auto& tasks = families[0]->taskVec();
    ECF_CHECK_EQUAL(tasks.size(), static_cast<size_t>(1));

    const auto& mirrors = tasks[0]->mirrors();
    ECF_CHECK_EQUAL(mirrors.size(), static_cast<size_t>(1));

    const auto& mirror = mirrors[0];
    ECF_CHECK_EQUAL(mirror.name(), "A");
    ECF_CHECK_EQUAL(mirror.remote_path(), "/s1/f1/t2");
    ECF_CHECK_EQUAL(mirror.remote_host(), "%ECF_MIRROR_REMOTE_HOST%");
    ECF_CHECK_EQUAL(mirror.remote_port(), "%ECF_MIRROR_REMOTE_PORT%");
    ECF_CHECK_EQUAL(mirror.polling(), "%ECF_MIRROR_REMOTE_POLLING%");
    ECF_CHECK_EQUAL(mirror.ssl(), false);
    ECF_CHECK_EQUAL(mirror.propagate(), false);
}

///
/// @brief Verifies that the remote host, port, polling and SSL options of a mirror are parsed, and that propagation
///        stays disabled when not given.
///
ECF_TEST_CASE(can_parse_mirror_attribute_on_task_with_all_attributes) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          family f1
            task t1
              mirror --name A --remote_path /s1/f1/t2 --remote_host hostname --remote_port 1234 --polling 20 --ssl
          endfamily
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_CHECKM(parsedOK, {"Failed to parse definition: ", errorMsg});

    const auto& suites = defs.suites();
    ECF_CHECK_EQUAL(suites.size(), static_cast<size_t>(1));

    const auto& families = suites[0]->familyVec();
    ECF_CHECK_EQUAL(families.size(), static_cast<size_t>(1));

    const auto& tasks = families[0]->taskVec();
    ECF_CHECK_EQUAL(tasks.size(), static_cast<size_t>(1));

    const auto& mirrors = tasks[0]->mirrors();
    ECF_CHECK_EQUAL(mirrors.size(), static_cast<size_t>(1));

    const auto& mirror = mirrors[0];
    ECF_CHECK_EQUAL(mirror.name(), "A");
    ECF_CHECK_EQUAL(mirror.remote_path(), "/s1/f1/t2");
    ECF_CHECK_EQUAL(mirror.remote_host(), "hostname");
    ECF_CHECK_EQUAL(mirror.remote_port(), "1234");
    ECF_CHECK_EQUAL(mirror.polling(), "20");
    ECF_CHECK_EQUAL(mirror.ssl(), true);
    ECF_CHECK_EQUAL(mirror.propagate(), false);
}

///
/// @brief Verifies that a mirror with both the --ssl and --propagate options is parsed with both enabled.
///
ECF_TEST_CASE(can_parse_mirror_attribute_on_task_with_ssl_and_propagate) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          family f1
            task t1
              mirror --name A --remote_path /s1/f1/t2 --remote_host hostname --remote_port 1234 --polling 20 --ssl --propagate
          endfamily
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    bool parsedOK = parser.doParse(errorMsg, warningMsg);
    ECF_CHECKM(parsedOK, {"Failed to parse definition: ", errorMsg});

    const auto& suites = defs.suites();
    ECF_CHECK_EQUAL(suites.size(), static_cast<size_t>(1));

    const auto& families = suites[0]->familyVec();
    ECF_CHECK_EQUAL(families.size(), static_cast<size_t>(1));

    const auto& tasks = families[0]->taskVec();
    ECF_CHECK_EQUAL(tasks.size(), static_cast<size_t>(1));

    const auto& mirrors = tasks[0]->mirrors();
    ECF_CHECK_EQUAL(mirrors.size(), static_cast<size_t>(1));

    const auto& mirror = mirrors[0];
    ECF_CHECK_EQUAL(mirror.name(), "A");
    ECF_CHECK_EQUAL(mirror.remote_path(), "/s1/f1/t2");
    ECF_CHECK_EQUAL(mirror.remote_host(), "hostname");
    ECF_CHECK_EQUAL(mirror.remote_port(), "1234");
    ECF_CHECK_EQUAL(mirror.polling(), "20");
    ECF_CHECK_EQUAL(mirror.ssl(), true);
    ECF_CHECK_EQUAL(mirror.propagate(), true);
}

///
/// @brief Verifies that a mirror survives serialisation with all its fields, with the SSL and propagate options both
///        enabled and both disabled.
///
ECF_TEST_CASE(can_roundtrip_serialise_mirror_preserving_propagate_option) {
    using namespace ecf;

    {
        MirrorAttr original{nullptr, "A", "/s/f/t", "host", "1234", "20", true, "auth", "", true};
        std::string data;
        ecf::save_as_string(data, original);

        MirrorAttr restored;
        ecf::restore_from_string(data, restored);

        ECF_CHECK_EQUAL(restored.name(), "A");
        ECF_CHECK_EQUAL(restored.remote_path(), "/s/f/t");
        ECF_CHECK_EQUAL(restored.remote_host(), "host");
        ECF_CHECK_EQUAL(restored.remote_port(), "1234");
        ECF_CHECK_EQUAL(restored.polling(), "20");
        ECF_CHECK_EQUAL(restored.ssl(), true);
        ECF_CHECK_EQUAL(restored.auth(), "auth");
        ECF_CHECK_EQUAL(restored.reason(), "");
        ECF_CHECK_EQUAL(restored.propagate(), true);
    }

    {
        MirrorAttr original{nullptr, "B", "/s/f/t", "host", "1234", "20", false, "auth", "", false};
        std::string data;
        ecf::save_as_string(data, original);

        MirrorAttr restored;
        ecf::restore_from_string(data, restored);

        ECF_CHECK_EQUAL(restored.name(), "B");
        ECF_CHECK_EQUAL(restored.remote_path(), "/s/f/t");
        ECF_CHECK_EQUAL(restored.remote_host(), "host");
        ECF_CHECK_EQUAL(restored.remote_port(), "1234");
        ECF_CHECK_EQUAL(restored.polling(), "20");
        ECF_CHECK_EQUAL(restored.ssl(), false);
        ECF_CHECK_EQUAL(restored.auth(), "auth");
        ECF_CHECK_EQUAL(restored.reason(), "");
        ECF_CHECK_EQUAL(restored.propagate(), false);
    }
}

namespace legacy {

struct MirrorAttrV0
{
    // This is MirrorAttr V0, which does *not* carry the `propagate_` field.
    // The absence of CEREAL_CLASS_VERSION means the archive is stamped with version 0.

    std::string name;
    std::string remote_path;
    std::string remote_host;
    std::string remote_port;
    std::string polling;
    bool ssl = false;
    std::string auth;
    std::string reason;

    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/) {
        ar & name;
        ar & remote_path;
        ar & remote_host;
        ar & remote_port;
        ar & polling;
        ar & ssl;
        ar & auth;
        ar & reason;
    }
};

} // namespace legacy

///
/// @brief Verifies that a mirror serialised before the propagate option existed is restored with its fields and with
///        propagation disabled.
///
ECF_TEST_CASE(can_deserialise_mirror_v0_with_propagate_defaulting_to_false) {
    using namespace ecf;

    legacy::MirrorAttrV0 legacy;
    legacy.name        = "A";
    legacy.remote_path = "/s/f/t";
    legacy.remote_host = "host";
    legacy.remote_port = "1234";
    legacy.polling     = "20";
    legacy.ssl         = true;
    legacy.auth        = "auth";
    legacy.reason      = "";

    std::string data;
    ecf::save_as_string(data, legacy);

    MirrorAttr restored;
    ecf::restore_from_string(data, restored);

    // Fields present in v0 are restored as expected...
    ECF_CHECK_EQUAL(restored.name(), "A");
    ECF_CHECK_EQUAL(restored.remote_path(), "/s/f/t");
    ECF_CHECK_EQUAL(restored.remote_host(), "host");
    ECF_CHECK_EQUAL(restored.remote_port(), "1234");
    ECF_CHECK_EQUAL(restored.polling(), "20");
    ECF_CHECK_EQUAL(restored.ssl(), true);
    ECF_CHECK_EQUAL(restored.auth(), "auth");
    ECF_CHECK_EQUAL(restored.reason(), "");
    // ...and the absent `propagate` field defaults deterministically to false (rather than an indeterminate value)
    ECF_CHECK_EQUAL(restored.propagate(), false);
}

///
/// @brief Verifies that the --propagate and --ssl options of a mirror are kept when a definition is printed and parsed
///        again.
///
ECF_TEST_CASE(can_roundtrip_print_parse_mirror_preserving_propagate_option) {
    using namespace ecf;

    std::string definition = R"(
        suite s1
          family f1
            task t1
              mirror --name A --remote_path /s1/f1/t2 --remote_host hostname --remote_port 1234 --polling 20 --ssl --propagate
          endfamily
    )";

    Defs defs;
    DefsStructureParser parser(&defs, definition, true);

    std::string errorMsg, warningMsg;
    ECF_REQUIREM(parser.doParse(errorMsg, warningMsg), {"Failed to parse definition: ", errorMsg});

    // Print the in-memory defs back to the text definition format...
    std::string printed = ecf::as_string(defs, PrintStyle::DEFS);
    ECF_CHECKM(printed.find("--propagate") != std::string::npos,
               {"Expected '--propagate' in printed defs:\n", printed});

    // ...and re-parse it, ensuring the `propagate` flag survives the print/parse round-trip
    Defs reparsed;
    DefsStructureParser reparser(&reparsed, printed, true);
    ECF_REQUIREM(reparser.doParse(errorMsg, warningMsg),
                 {"Failed to re-parse printed definition: ", errorMsg, "\n", printed});

    const auto& mirror = reparsed.suites()[0]->familyVec()[0]->taskVec()[0]->mirrors()[0];
    ECF_CHECK_EQUAL(mirror.ssl(), true);
    ECF_CHECK_EQUAL(mirror.propagate(), true);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
