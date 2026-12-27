// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <unistd.h>

#include <boost/test/unit_test.hpp>

#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/ScopeExit.hpp"

using namespace ecf;
using namespace ecf::test::scaffold;

namespace {

///
/// @brief Pings, over HTTP, a local port on which nothing listens, and returns what was written to std::cerr.
///
/// @param[in] port   The (reserved, unused) port to ping
/// @param[in] debug  Whether the client runs in debug mode
/// @param[in] attempts The number of connection attempts to allow.
/// @return The text written to std::cerr during the request
///
std::string ping_and_capture_errors(const std::string& port, bool debug, int attempts = 1) {
    std::ostringstream errors;
    {
        auto* const original = std::cerr.rdbuf(errors.rdbuf());
        const ScopeExit output_guard([&] { std::cerr.rdbuf(original); });

        ClientInvoker client(ecf::string_constants::localhost, port);
        client.set_throw_on_error(false);
        client.set_connection_attempts(attempts);
        client.enable_http();
        client.debug(debug);

        BOOST_REQUIRE_MESSAGE(client.pingServer() == 1, "expected the request to fail");
    }
    return errors.str();
}

///
/// @brief Creates a tokens file holding a single basic token, for the servers matching the given pattern.
///
/// @param[in] directory  The directory where the tokens file is created
/// @param[in] server     The regular expression matched against the server URL
/// @return The tokens file, removed on destruction
///
File make_tokens_file(const Directory& directory, const std::string& server) {
    const std::string content = R"({"version": 1, "tokens": [{"type": "basic", "server": ")" + server +
                                R"(", "api": {"username": "someone", "password": "secret"}}]})";
    return MakeTestFile{}.with(SpecificFileLocation{"tokens.ecflowapirc", directory}).with(content).create();
}

///
/// @brief Determines whether the file system of a directory enforces the mode of a file.
///
/// A probe file of mode 000 is created in the directory, and removed again.
///
/// @param[in] directory The directory where the probe file is created
/// @return true, if opening the probe file is refused; false, if the file can be read in spite of its mode
///
bool enforces_file_modes(const fs::path& directory) {
    const auto probe =
        MakeTestFile{}.with(AutomaticFileLocation{"probe", directory}).with("This file is not readable.\n").create();
    fs::permissions(probe.path(), fs::perms::none);
    return !std::ifstream(probe.path()).is_open();
}

///
/// @brief Creates a new directory /tmp/ecflow-XXXXXX, with a unique name, accessible only to the current user.
///
/// The current test case is aborted if the directory cannot be created.
///
/// @return The path of the directory, to be removed by the caller
///
fs::path create_unique_tmp_directory() {
    std::string path   = "/tmp/ecflow-XXXXXX";
    const bool created = ::mkdtemp(path.data()) != nullptr;
    const int error    = errno; // read before the check, whose arguments are evaluated in an unspecified order
    BOOST_REQUIRE_MESSAGE(created,
                          "Unable to create a directory " << path << ": " << std::generic_category().message(error));
    return path;
}

} // namespace

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_ClientToken)

BOOST_AUTO_TEST_CASE(test_missing_explicit_tokens_file_is_reported) {
    ECF_NAME_THIS_TEST();

    auto directory      = MakeDirectory{}.create();
    const auto location = (directory.path() / "missing.ecflowapirc").string();
    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", location);

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto port     = std::to_string(reserved.value());

    for (bool debug : {false, true}) {
        const auto errors = ping_and_capture_errors(port, debug, 2);
        BOOST_CHECK_MESSAGE(errors.find("ECF_AUTHTOKENS") != std::string::npos, errors);
        BOOST_CHECK_MESSAGE(errors.find(location) != std::string::npos, errors);
        BOOST_CHECK_MESSAGE(errors.find(location) == errors.rfind(location), errors);
        BOOST_CHECK_MESSAGE(
            errors.find(std::error_code(ENOENT, std::generic_category()).message()) != std::string::npos, errors);
    }
}

BOOST_AUTO_TEST_CASE(test_explicit_tokens_directory_is_reported_as_unreadable) {
    ECF_NAME_THIS_TEST();

    const auto directory = MakeDirectory{}.create();
    const auto location  = directory.path().string();
    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", location);

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto errors   = ping_and_capture_errors(std::to_string(reserved.value()), false);
    BOOST_CHECK_MESSAGE(errors.find("ECF_AUTHTOKENS") != std::string::npos, errors);
    BOOST_CHECK_MESSAGE(errors.find(location) != std::string::npos, errors);
    BOOST_CHECK_MESSAGE(errors.find(std::error_code(EISDIR, std::generic_category()).message()) != std::string::npos,
                        errors);
}

BOOST_AUTO_TEST_CASE(test_permission_denied_on_explicit_tokens_file_is_reported) {
    ECF_NAME_THIS_TEST();

    if (::geteuid() == 0) {
        return; // Mode bits do not prevent a superuser from opening the file.
    }

    // What this test does:
    //   It creates a tokens file that nobody is allowed to read (mode 000), and checks that the client reports
    //   "Permission denied" for it.
    //
    // Why the location of the file needs special care:
    //   The test only makes sense on a file system that enforces the mode of a file, and not all of them do. For
    //   example, Docker Desktop on macOS shares the source and build trees with the Linux container in such a way
    //   that a file of mode 000 can still be read. The client then opens the file without any error, and the test
    //   would fail although the client is correct.
    //
    // How this is handled:
    //   1. Create a probe file of mode 000 in the usual working directory of the test, and try to open it.
    //   2. If opening it is refused, the modes are enforced: the tokens file is created in that directory.
    //   3. If the probe can be read, the tokens file is created in a new, unique directory /tmp/ecflow-XXXXXX. The
    //      probe is repeated there, and the test fails with a message if the modes are not enforced either.
    //
    // Every directory created is removed when the test ends, whether it passes, fails or throws, by the destructor
    // of Directory.
    const auto working_directory = MakeDirectory{}.create();
    std::optional<Directory> tmp_directory;
    if (!enforces_file_modes(working_directory.path())) {
        tmp_directory.emplace(create_unique_tmp_directory());
        BOOST_REQUIRE_MESSAGE(enforces_file_modes(tmp_directory->path()),
                              "This test requires a file system that enforces file modes, but neither "
                                  << working_directory.path() << " nor " << tmp_directory->path() << " does");
    }
    const Directory& directory = tmp_directory ? *tmp_directory : working_directory;

    const auto file = make_tokens_file(directory, "http://.*");
    fs::permissions(file.path(), fs::perms::none);
    const auto location = file.path().string();
    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", location);

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto errors   = ping_and_capture_errors(std::to_string(reserved.value()), false);
    BOOST_CHECK_MESSAGE(errors.find(location) != std::string::npos, errors);
    BOOST_CHECK_MESSAGE(errors.find(std::error_code(EACCES, std::generic_category()).message()) != std::string::npos,
                        errors);
}

BOOST_AUTO_TEST_CASE(test_unreadable_implicit_tokens_file_is_reported_only_in_debug_mode) {
    ECF_NAME_THIS_TEST();

    const auto home = MakeDirectory{}.create();
    const auto path = home.path() / ".ecflowapirc";
    fs::create_directory(path);
    WithTestEnvironmentVariable home_variable("HOME", home.path().string());
    WithoutTestEnvironmentVariable tokens("ECF_AUTHTOKENS");

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto port     = std::to_string(reserved.value());
    BOOST_CHECK(ping_and_capture_errors(port, false).find(path.string()) == std::string::npos);
    const auto errors = ping_and_capture_errors(port, true);
    BOOST_CHECK_MESSAGE(errors.find(path.string()) != std::string::npos, errors);
    BOOST_CHECK_MESSAGE(errors.find("ECF_AUTHTOKENS") == std::string::npos, errors);
}

BOOST_AUTO_TEST_CASE(test_malformed_explicit_tokens_file_does_not_disclose_its_contents) {
    ECF_NAME_THIS_TEST();

    const auto directory       = MakeDirectory{}.create();
    const std::string sentinel = "unclosed-password-sentinel";
    const auto file            = MakeTestFile{}
                          .with(SpecificFileLocation{"tokens.ecflowapirc", directory})
                          .with(R"({"version": 1, "tokens": [{"api": {"password": ")" + sentinel)
                          .create();
    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", file.path().string());

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto port     = std::to_string(reserved.value());
    BOOST_CHECK(ping_and_capture_errors(port, false).find(file.path().string()) == std::string::npos);
    const auto errors = ping_and_capture_errors(port, true);
    BOOST_CHECK(errors.find("invalid JSON") != std::string::npos);
    BOOST_CHECK(errors.find(sentinel) == std::string::npos);
}

BOOST_AUTO_TEST_CASE(test_empty_explicit_tokens_path_is_reported) {
    ECF_NAME_THIS_TEST();

    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", "");
    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto errors   = ping_and_capture_errors(std::to_string(reserved.value()), false);
    BOOST_CHECK_MESSAGE(errors.find("ECF_AUTHTOKENS is set to an empty path") != std::string::npos, errors);
}

BOOST_AUTO_TEST_CASE(test_unmatched_token_is_reported_with_the_tokens_file_only_in_debug_mode) {
    ECF_NAME_THIS_TEST();

    auto directory      = MakeDirectory{}.create();
    const auto file     = make_tokens_file(directory, "https://elsewhere:.*");
    const auto location = file.path().string();
    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", location);

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto port     = std::to_string(reserved.value());

    {
        const auto errors = ping_and_capture_errors(port, false);
        BOOST_CHECK_MESSAGE(errors.find("token") == std::string::npos, errors);
    }
    {
        const auto errors = ping_and_capture_errors(port, true);
        const auto url    = "http://" + std::string{ecf::string_constants::localhost} + ":" + port;
        BOOST_CHECK_MESSAGE(errors.find("Unable to find token for URL: " + url + ", in tokens file: " + location) !=
                                std::string::npos,
                            errors);
    }
}

BOOST_AUTO_TEST_CASE(test_matched_token_is_reported_with_the_tokens_file_only_in_debug_mode) {
    ECF_NAME_THIS_TEST();

    auto directory      = MakeDirectory{}.create();
    const auto file     = make_tokens_file(directory, "http://.*");
    const auto location = file.path().string();
    WithTestEnvironmentVariable tokens("ECF_AUTHTOKENS", location);

    const auto reserved = MakePort{}.with(AutomaticPortValue{}).create();
    const auto port     = std::to_string(reserved.value());

    {
        const auto errors = ping_and_capture_errors(port, false);
        BOOST_CHECK_MESSAGE(errors.find("token") == std::string::npos, errors);
    }
    {
        const auto errors = ping_and_capture_errors(port, true);
        const auto url    = "http://" + std::string{ecf::string_constants::localhost} + ":" + port;
        BOOST_CHECK_MESSAGE(
            errors.find("Found token for URL: " + url + ", in tokens file: " + location) != std::string::npos, errors);
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
