// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "ecflow/core/cfg/CfgReader.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using ecf::cfg::Catalogue;
using ecf::cfg::CfgReader;
using ecf::cfg::ConfigurationError;
using ecf::cfg::Key;
using ecf::cfg::Layer;
using ecf::cfg::Names;
using ecf::cfg::Setting;
using ecf::cfg::Type;
using ecf::cfg::Value;

namespace checks   = ecf::cfg::checks;
namespace layers   = ecf::cfg::layers;
namespace scaffold = ecf::test::scaffold;

namespace {

///
/// @brief Creates a value holding the given alternative.
///
/// @tparam T The alternative of Value
/// @param[in] value The value
/// @return The value.
///
template <typename T>
Value value_of(T value) {
    return Value(std::in_place_type<T>, std::move(value));
}

///
/// @brief Creates a catalogue with an integer and a text named in the file, and a boolean that is not.
///
/// @return The catalogue.
///
Catalogue test_catalogue() {
    return Catalogue({
        Setting(Key("test.variables@PORT"),
                Type::Integer,
                value_of<std::int64_t>(3141),
                Names{"TEST_PORT", std::nullopt, std::nullopt, std::nullopt},
                checks::range(1024, 49150)),
        Setting(Key("test.variables@HOME"),
                Type::Text,
                std::nullopt,
                Names{"TEST_HOME", std::nullopt, std::nullopt, std::nullopt},
                checks::non_empty()),
        Setting(Key("test.variables@DEBUG"),
                Type::Boolean,
                value_of(false),
                Names{std::nullopt, std::nullopt, "TEST_DEBUG", std::nullopt}),
    });
}

///
/// @brief Reads a file of the given content with a reader of the test catalogue.
///
/// @param[in] content The content of the file
/// @return The layer.
///
Layer read(const std::string& content) {
    const scaffold::WithTestFile file(scaffold::AutomaticTestFile{"server_environment.cfg"}, content);
    const auto catalogue = test_catalogue();
    return CfgReader(catalogue).read(file.path());
}

///
/// @brief Returns the message of the ConfigurationError thrown when reading the given file.
///
/// @param[in] file The file
/// @return The message, or `(no error)` when the file is read without error.
///
std::string error_of(const std::filesystem::path& file) {
    const auto catalogue = test_catalogue();
    try {
        (void)CfgReader(catalogue).read(file);
    }
    catch (const ConfigurationError& e) {
        return e.what();
    }
    return "(no error)";
}

///
/// @brief Returns the message of the ConfigurationError thrown when reading a file of the given content.
///
/// @param[in] content The content of the file
/// @param[out] path The path of the file, as named in the message
/// @return The message, or `(no error)` when the file is read without error.
///
std::string error_of(const std::string& content, std::string& path) {
    const scaffold::WithTestFile file(scaffold::AutomaticTestFile{"server_environment.cfg"}, content);
    path = file.path().string();
    return error_of(file.path());
}

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_CfgCfgReader)

//
// Reading
//

///
/// @brief Verifies that the settings of server_environment.cfg are read as typed values, ignoring spaces and trailing
///        comments.
///
ECF_TEST_CASE(test_read_settings) {
    const auto layer = read("TEST_PORT = 3142\nTEST_HOME=/home  # The home\n");

    ECF_CHECK_EQUAL(layer.name, std::string(layers::env_cfg));
    ECF_REQUIRE_EQUAL(layer.entries.size(), 2U);
    ECF_CHECK(layer.entries.at(Key("test.variables@PORT")) == value_of<std::int64_t>(3142));
    ECF_CHECK(layer.entries.at(Key("test.variables@HOME")) == value_of<std::string>("/home"));
}

///
/// @brief Verifies that an empty or comments-only server_environment.cfg gives an empty layer, without the default
///        values.
///
ECF_TEST_CASE(test_read_only_the_settings_present) {
    // Neither defaults nor anything else is added: the layer holds what the file states
    for (const std::string content : {"", "\n", "# Only a comment\n"}) {
        ECF_TEST_CONTEXT("content: '" << content << "'") {
            const auto layer = read(content);
            ECF_CHECK_EQUAL(layer.name, std::string(layers::env_cfg));
            ECF_CHECK(layer.entries.empty());
        }
    }
}

///
/// @brief Verifies that a missing server_environment.cfg gives an empty layer instead of an error.
///
ECF_TEST_CASE(test_read_missing_file_as_empty) {
    const auto catalogue = test_catalogue();
    const auto layer     = CfgReader(catalogue).read("missing.server_environment.cfg");
    ECF_CHECK_EQUAL(layer.name, std::string(layers::env_cfg));
    ECF_CHECK(layer.entries.empty());
}

//
// Refusing
//

///
/// @brief Verifies that an invalid value in server_environment.cfg is refused with a message giving the file, the
///        setting, the value and the reason.
///
ECF_TEST_CASE(test_refuse_values_of_settings) {
    const std::vector<std::pair<std::string, std::string>> cases{
        {"TEST_PORT = 3141x\n", "TEST_PORT: invalid value '3141x': expected an integer"},
        {"TEST_PORT = 80\n", "TEST_PORT: invalid value '80': expected a value in [1024, 49150]"},
        {"TEST_PORT =\n", "TEST_PORT: invalid value '': expected an integer"},
        {"TEST_HOME =\n", "TEST_HOME: invalid value '': expected a non-empty value"},
        {"TEST_HOME = /home\nTEST_PORT = 99999999999999999999\n",
         "TEST_PORT: invalid value '99999999999999999999': expected an integer"},
    };
    for (const auto& [content, reason] : cases) {
        ECF_TEST_CONTEXT("content: " << content) {
            std::string path;
            const auto message = error_of(content, path);
            ECF_CHECK_EQUAL(message, "Could not parse server configuration file '" + path + "': " + reason);
        }
    }
}

///
/// @brief Verifies that server_environment.cfg is refused when it has an unknown name, a setting not permitted in this
///        file, a repeated setting or a syntax error.
///
ECF_TEST_CASE(test_refuse_malformed_files) {
    const std::vector<std::pair<std::string, std::string>> cases{
        {"UNKNOWN = 1\n", "UNKNOWN"},
        // Only the settings named in the file can be set in the file
        {"TEST_DEBUG = true\n", "TEST_DEBUG"},
        {"TEST_PORT = 3141\nTEST_PORT = 3142\n", "TEST_PORT"},
        {"[unterminated\n", "unterminated"},
    };
    for (const auto& [content, fragment] : cases) {
        ECF_TEST_CONTEXT("content: " << content) {
            std::string path;
            const auto message = error_of(content, path);
            ECF_TEST_INFO("message: " << message);
            ECF_CHECK(message.rfind("Could not parse server configuration file '" + path + "': ", 0) == 0);
            ECF_CHECK(message.find(fragment) != std::string::npos);
        }
    }
}

///
/// @brief Verifies that reading a directory as server_environment.cfg is refused, since it is not a regular file.
///
ECF_TEST_CASE(test_refuse_directory) {
    const scaffold::MakeDirectory make;
    const auto directory = make.create();
    ECF_CHECK_EQUAL(error_of(directory.path()),
                    "Could not parse server configuration file '" + directory.path().string() +
                        "': Configuration path is not a regular file");
}

///
/// @brief Verifies that a server_environment.cfg without read permission is refused as a file that cannot be opened;
///        the check is skipped if it stays readable.
///
ECF_TEST_CASE(test_refuse_unreadable_file) {
    const scaffold::WithTestFile file(scaffold::AutomaticTestFile{"server_environment.cfg"}, "TEST_PORT = 3142\n");
    std::filesystem::permissions(file.path(), std::filesystem::perms::none);

    if (std::ifstream(file.path())) {
        // e.g. when running as root, permissions do not prevent reading
        ECF_TEST_MESSAGE("Skipped: the file remains readable without permissions");
    }
    else {
        ECF_CHECK_EQUAL(error_of(file.path()),
                        "Could not parse server configuration file '" + file.path().string() +
                            "': Cannot open configuration file for reading");
    }

    std::filesystem::permissions(file.path(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
