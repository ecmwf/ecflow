// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <regex>
#include <string>
#include <vector>

#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

template <typename... T>
bool contains(std::string_view value, T&&... pattern) {
    return ((value.find(std::forward<T>(pattern)) != std::string::npos) && ...);
}

std::string find_cmake_version(const std::vector<std::string>& cmake_content) {
    // Assume a line like the following:
    //   project( ecflow LANGUAGES CXX VERSION X.Y.Z )
    //
    // Find token `VERSION` and return the next token

    for (auto& line : cmake_content) {
        if (contains(line, "project", "ecflow", "LANGUAGES", "CXX", "VERSION")) {
            std::vector<std::string> tokens;
            ecf::algorithm::split_at(tokens, line);

            auto version_arg = std::find(tokens.begin(), tokens.end(), "VERSION");
            auto version_val = version_arg + 1;
            if (version_val != tokens.end()) {
                return *version_val;
            }
        }
    }

    return "";
}

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Version)

ECF_TEST_CASE(test_version) {
    std::string desc = Version::description();
    ECF_CHECK_MESSAGE(!desc.empty(), "Expected version");
    ECF_TEST_DBG("found version: " << desc);
}

ECF_TEST_CASE(test_version_description_names_serialisation) {
    auto desc = Version::description();
    ECF_CHECK_MESSAGE(contains(desc, "serialisation(JSON cereal " + Version::cereal() + ")"),
                      "Expected serialisation(JSON cereal " << Version::cereal() << ") in: " << desc);
    ECF_CHECK_MESSAGE(!contains(desc, "protocol("), "Unexpected protocol(...) in: " << desc);
}

ECF_TEST_CASE(test_version_git_is_a_short_commit_or_none) {
    auto git = Version::git();
    ECF_CHECK_MESSAGE(std::regex_match(git, std::regex("none|[0-9a-f]{12}(-dirty)?")),
                      "Expected 'none' or a 12-character commit, optionally with -dirty, but found: " << git);
}

ECF_TEST_CASE(test_version_description_names_git_commit_after_version) {
    auto desc = Version::description();
    ECF_CHECK_MESSAGE(contains(desc, "version(" + Version::full() + ") git(" + Version::git() + ")"),
                      "Expected git(" << Version::git() << ") after version(...) in: " << desc);
}

ECF_TEST_CASE(test_version_aviso_is_the_version_built_against) {
    // ECF_TEST_EXPECTED_AVISO is set by CMake: the Aviso client library version, or 'disabled'
    ECF_CHECK_EQUAL(Version::aviso(), std::string(ECF_TEST_EXPECTED_AVISO));
}

ECF_TEST_CASE(test_version_description_names_aviso) {
    auto desc = Version::description();
    ECF_CHECK_MESSAGE(contains(desc, "aviso(" + Version::aviso() + ")"),
                      "Expected aviso(" << Version::aviso() << ") in: " << desc);
}

ECF_TEST_CASE(test_version_raw_components) {
    auto actual   = Version::base();
    auto expected = Version::major() + "." + Version::minor() + "." + Version::patch();
    ECF_CHECK_EQUAL(actual, expected);
}

ECF_TEST_CASE(test_version_full_components) {
    auto actual   = Version::full();
    auto expected = Version::major() + "." + Version::minor() + "." + Version::patch() + Version::suffix();
    ECF_CHECK_EQUAL(actual, expected);
}

ECF_TEST_CASE(test_version_against_cmake) {
    // Load CMakeList.txt
    std::string version_cmake_file = File::root_source_dir() + "/CMakeLists.txt";
    std::vector<std::string> lines;
    ECF_REQUIRE_MESSAGE(File::splitFileIntoLines(version_cmake_file, lines, true /* ignore empty lines */),
                        "Failed to open file " << version_cmake_file << " (" << strerror(errno) << ")");
    ECF_REQUIRE_MESSAGE(!lines.empty(), "File " << version_cmake_file << " does not contain version info ??");

    // Find CMake project version
    auto actual_version = find_cmake_version(lines);
    ECF_CHECK_MESSAGE(!actual_version.empty(), "Unable to find CMake version in file " << version_cmake_file);

    auto expected_version = Version::base();
    ECF_CHECK_EQUAL(actual_version, expected_version);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
