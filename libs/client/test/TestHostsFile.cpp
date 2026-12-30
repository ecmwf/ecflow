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

///
/// @brief Verifies that an empty hosts file is parsed into an empty list of hosts.
///
ECF_TEST_CASE(test_can_load_empty_hosts_file) {
    std::string contents;
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().empty());
}

///
/// @brief Verifies that a hosts file with only blank lines is parsed into an empty list of hosts.
///
ECF_TEST_CASE(test_can_load_empty_lines_hosts_file) {
    std::string contents = R"(



)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().empty());
}

///
/// @brief Verifies that a hosts file with only comments, indented or not, is parsed into an empty list of hosts.
///
ECF_TEST_CASE(test_can_load_hosts_file_with_only_comments) {
    std::string contents = R"(
# This is a comment
      # Another comment line
)";
    std::istringstream stream(contents);

    auto hf = ecf::HostsFile::parse(stream, default_port);
    ECF_REQUIRE(hf.hosts().empty());
}

///
/// @brief Verifies that a host without a port takes the default port, and that a comment after the host is ignored.
///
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

///
/// @brief Verifies that several hosts are parsed in order, each with its own port or the default one, between comments
///        and blank lines.
///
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

///
/// @brief Verifies that a host followed by a colon without a port takes the default port.
///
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

///
/// @brief Verifies that a negative port in the hosts file throws HostsFileFailure.
///
ECF_TEST_CASE(test_fails_when_parsing_invalid_negative_port) {
    std::string contents = R"(
host1:-1234
)";
    std::istringstream stream(contents);

    ECF_REQUIRE_THROW(ecf::HostsFile::parse(stream, default_port), ecf::HostsFileFailure);
}

///
/// @brief Verifies that a port that is not a number in the hosts file throws HostsFileFailure.
///
ECF_TEST_CASE(test_fails_when_parsing_invalid_textual_port) {
    std::string contents = R"(
host1:invalid
)";
    std::istringstream stream(contents);

    ECF_REQUIRE_THROW(ecf::HostsFile::parse(stream, default_port), ecf::HostsFileFailure);
}

///
/// @brief Verifies that five hosts are read in order from a hosts file on disk, with the default port for those without
///        one.
///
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

///
/// @brief Verifies that comments and leading spaces are ignored when the hosts are read from a file on disk.
///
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

///
/// @brief Verifies that a hosts file that does not exist throws HostsFileFailure.
///
ECF_TEST_CASE(test_fails_when_parsing_nonexisten_file) {
    fs::path content = "test_nonexistent.txt";

    ECF_REQUIRE_THROW(ecf::HostsFile::parse(content, 1234), ecf::HostsFileFailure);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
