// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/client/HostsFile.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_HostsFile)

static int default_port = 1234;

ECF_TEST_CASE(test_can_load_empty_hosts_file) {
    std::string contents;
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().empty());
}

ECF_TEST_CASE(test_can_load_empty_lines_hosts_file) {
    std::string contents = R"(



)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().empty());
}

ECF_TEST_CASE(test_can_load_hosts_file_with_only_comments) {
    std::string contents = R"(
# This is a comment
      # Another comment line
)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().empty());
}

ECF_TEST_CASE(test_can_load_hosts_file_with_default_port) {
    std::string contents = R"(
# This is a comment
host1      # Another comment line

# Last comment
)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().size() == 1);
    ECF_REQUIRE(hf.hosts()[0].first == "host1");
    ECF_REQUIRE(hf.hosts()[0].second == std::to_string(default_port));
}

ECF_TEST_CASE(test_can_load_hosts_file_with_multiple_entries) {
    std::string contents = R"(
# This is a comment
host1      # Another comment line

host2:5678

# Last comment
)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().size() == 2);
    ECF_REQUIRE(hf.hosts()[0].first == "host1");
    ECF_REQUIRE(hf.hosts()[0].second == std::to_string(default_port));
    ECF_REQUIRE(hf.hosts()[1].first == "host2");
    ECF_REQUIRE(hf.hosts()[1].second == "5678");
}

ECF_TEST_CASE(test_fails_when_parsing_empty_port) {
    std::string contents = R"(
host1:
)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().size() == 1);
    ECF_REQUIRE(hf.hosts()[0].first == "host1");
    ECF_REQUIRE(hf.hosts()[0].second == std::to_string(default_port));
    // n.b. The default port is used if provided an empty port field
}

ECF_TEST_CASE(test_fails_when_parsing_invalid_negative_port) {
    std::string contents = R"(
host1:-1234
)";
    std::istringstream stream(contents);

    ECF_REQUIRE_THROW(ecf::HostsFile::parse(stream, default_port), ecf::HostsFileFailure);
}

ECF_TEST_CASE(test_fails_when_parsing_invalid_textual_port) {
    std::string contents = R"(
host1:invalid
)";
    std::istringstream stream(contents);

    ECF_REQUIRE_THROW(ecf::HostsFile::parse(stream, default_port), ecf::HostsFileFailure);
}

ECF_TEST_CASE(test_can_parse_from_file) {
    using namespace ecf::test::scaffold;

    auto content = fs::path{"test_hostsfile.txt"};
    WithTestFile hostsfile(NamedTestFile{content.c_str()}, R"(

host1:3142
host2:3143

host3

host4:3147

longnamehost5

)");

    auto hf = ecf::HostsFile::parse(content, default_port);

    ECF_REQUIRE(hf.hosts().size() == 5);
    ECF_REQUIRE(hf.hosts()[0].first == "host1");
    ECF_REQUIRE(hf.hosts()[0].second == "3142");
    ECF_REQUIRE(hf.hosts()[1].first == "host2");
    ECF_REQUIRE(hf.hosts()[1].second == "3143");
    ECF_REQUIRE(hf.hosts()[2].first == "host3");
    ECF_REQUIRE(hf.hosts()[2].second == std::to_string(default_port));
    ECF_REQUIRE(hf.hosts()[3].first == "host4");
    ECF_REQUIRE(hf.hosts()[3].second == "3147");
    ECF_REQUIRE(hf.hosts()[4].first == "longnamehost5");
    ECF_REQUIRE(hf.hosts()[4].second == std::to_string(default_port));
}

ECF_TEST_CASE(test_can_parse_from_file_with_comments) {
    using namespace ecf::test::scaffold;

    auto content = fs::path{"test_hostsfile.txt"};
    WithTestFile hostsfile(NamedTestFile{content.c_str()}, R"(
# Some comment
host1    # Another comment
  host2:5678
)");

    auto hf = ecf::HostsFile::parse(content, default_port);

    ECF_REQUIRE(hf.hosts().size() == 2);
    ECF_REQUIRE(hf.hosts()[0].first == "host1");
    ECF_REQUIRE(hf.hosts()[0].second == std::to_string(default_port));
    ECF_REQUIRE(hf.hosts()[1].first == "host2");
    ECF_REQUIRE(hf.hosts()[1].second == "5678");
}

ECF_TEST_CASE(test_fails_when_parsing_nonexisten_file) {
    fs::path content = "test_nonexistent.txt";

    ECF_REQUIRE_THROW(ecf::HostsFile::parse(content, 1234), ecf::HostsFileFailure);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
