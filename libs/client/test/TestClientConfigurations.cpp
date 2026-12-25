// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <optional>
#include <sstream>

#include <boost/test/unit_test.hpp>

#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/CommandLine.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/ScopeExit.hpp"

// The configurations covered by this file are all concerned with the location and selection of SSL
// certificates, and are therefore only meaningful when ecFlow is built with SSL support.
#ifdef ECF_OPENSSL

struct MockClientInvoker
{
    explicit MockClientInvoker(const std::string& commandline)
        : client_() {
        client_.set_cli(true);
        // Process the command line arguments to trigger the environment initialization
        auto b = client_.get_cmd_from_args(CommandLine(commandline));
    }

    ClientEnvironment& environment() { return client_.environment(); };
    const ClientEnvironment& environment() const { return client_.environment(); };

private:
    ClientInvoker client_;
};

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_ClientConfiguration)

using namespace ecf::test::scaffold;

/*
 * The following exports an environment variable used for tests, which changes the location of the SSL certificates.
 * Instead of the default location (HOME/.ecflowrc/ssl), we use the current test directory.
 */
WithTestEnvironmentVariable ecf_ssl_dir("ECF_SSL_DIR", "./");

std::string somehost = "somehost";
std::string someport = "31415";
std::string someuser = "someuser";
std::string somepass = "somepass";

BOOST_AUTO_TEST_CASE(parses_ssl_options_without_conflating_unset_and_empty) {
    ECF_NAME_THIS_TEST();
    using Option = ecf::Openssl::Option;
    BOOST_CHECK(!Option{}.enabled());
    BOOST_CHECK_EQUAL(std::string(Option{}.strategy()), "");
    BOOST_CHECK(Option::make_option_shared().enabled());
    BOOST_CHECK(Option::make_option_shared().shared());
    BOOST_CHECK(!Option::make_option_specific().shared());
    BOOST_CHECK(!Option::make_option_shared().envvar_value().has_value());
    BOOST_CHECK(!Option::make_option_specific().envvar_value().has_value());

    {
        WithoutTestEnvironmentVariable no_ssl("ECF_SSL");
        BOOST_CHECK(!Option::make_from_envvar().enabled());
        BOOST_CHECK(!Option::make_from_envvar().envvar_value().has_value());
    }
    for (const auto* value : {"", "1", "X", "?", "somehost.31415", "/not/a/certificate"}) {
        WithTestEnvironmentVariable ssl_env("ECF_SSL", value);
        const auto option = Option::make_from_envvar();
        BOOST_CHECK(option.enabled());
        BOOST_CHECK_EQUAL(option.shared(), std::string(value).empty() || std::string(value) == "1");
        BOOST_REQUIRE(option.envvar_value().has_value());
        BOOST_CHECK_EQUAL(*option.envvar_value(), value);
    }

    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
    ecf::Openssl ssl;
    ssl.enable(somehost, someport, ecf::Openssl::Option::make_option_shared());
    {
        WithoutTestEnvironmentVariable no_ssl("ECF_SSL");
        ssl.enable_based_on_envvar(somehost, someport);
        BOOST_CHECK(ssl.requested().shared());
        BOOST_REQUIRE(ssl.certificate().has_value());
        BOOST_CHECK_EQUAL(ssl.certificate()->to_envvar_value(), "1");
    }
}

BOOST_AUTO_TEST_CASE(requested_mode_and_selected_certificate_track_fallback) {
    ECF_NAME_THIS_TEST();
    using Option = ecf::Openssl::Option;
    for (const bool has_shared : {false, true}) {
        for (const bool has_specific : {false, true}) {
            auto directory = MakeDirectory{}.create();
            WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
            const auto specific = somehost + '.' + someport;
            auto shared_file    = MakeTestFile{}
                                   .with(SpecificFileLocation{has_shared ? "server.crt" : "unused-shared", directory})
                                   .create();
            auto specific_file =
                MakeTestFile{}
                    .with(SpecificFileLocation{has_specific ? specific + ".crt" : "unused-specific", directory})
                    .create();
            for (const auto& requested : {Option::make_option_shared(), Option::make_option_specific()}) {
                // Conflicting process-wide settings must not affect an explicit option.
                WithTestEnvironmentVariable ssl_env("ECF_SSL", requested.shared() ? "X" : "1");
                ecf::Openssl ssl;
                BOOST_CHECK(!ssl.requested().enabled());
                BOOST_CHECK(!ssl.certificate().has_value());
                BOOST_CHECK_EQUAL(ssl.try_enable_from_option(somehost, someport, requested),
                                  has_shared || has_specific);
                const bool shared_selected = has_shared && (requested.shared() || !has_specific);
                const auto expected = shared_selected ? std::string("1") : has_specific ? specific : std::string{};
                BOOST_CHECK(ssl.requested().enabled());
                BOOST_CHECK_EQUAL(ssl.requested().shared(), requested.shared());
                BOOST_CHECK(!ssl.requested().envvar_value().has_value());
                BOOST_CHECK_EQUAL(ssl.certificate().has_value(), has_shared || has_specific);
                if (auto selected = ssl.certificate()) {
                    BOOST_CHECK_EQUAL(selected->to_envvar_value(), expected);
                    const auto stem = shared_selected ? std::string("server") : specific;
                    BOOST_CHECK_EQUAL(selected->crt_file().string(), (directory.path() / (stem + ".crt")).string());
                    BOOST_CHECK_EQUAL(selected->key_file().string(), (directory.path() / (stem + ".key")).string());
                    BOOST_CHECK_EQUAL(selected->passwd_file().string(),
                                      (directory.path() / (stem + ".passwd")).string());
                    BOOST_CHECK_EQUAL(selected->pem_file().string(),
                                      (directory.path() / (shared_selected ? "dh1024.pem" : stem + ".pem")).string());
                }
                BOOST_CHECK_EQUAL(ssl.selected_crt(),
                                  shared_selected ? "server.crt"
                                  : has_specific  ? specific + ".crt"
                                                  : "");
                // The certificate tried first is reported only when the other one had to be selected.
                const bool fell_back = (has_shared || has_specific) && shared_selected != requested.shared();
                BOOST_REQUIRE_EQUAL(ssl.fallback_from().has_value(), fell_back);
                if (fell_back) {
                    const auto first = requested.shared() ? std::string("server.crt") : specific + ".crt";
                    BOOST_CHECK_EQUAL(ssl.fallback_from()->string(), (directory.path() / first).string());
                }
                std::ostringstream output;
                output << ssl;
                BOOST_CHECK_EQUAL(output.str(), expected);

                ssl.disable();
                BOOST_CHECK(!ssl.enabled());
                BOOST_CHECK(!ssl.requested().enabled());
                BOOST_CHECK(!ssl.certificate().has_value());
                BOOST_CHECK(!ssl.fallback_from().has_value());
                BOOST_CHECK_EQUAL(ssl.selected_crt(), "");
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(keeps_selected_certificate_directory_when_override_changes) {
    ECF_NAME_THIS_TEST();
    auto directory    = MakeDirectory{}.create();
    const auto first  = directory.path() / "first";
    const auto second = directory.path() / "second";
    fs::create_directories(first);
    fs::create_directories(second);
    Directory first_directory{first};
    auto shared = MakeTestFile{}.with(SpecificFileLocation{"server.crt", first_directory}).create();

    ecf::Openssl ssl;
    {
        WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", first.string());
        ssl.enable(somehost, someport, ecf::Openssl::Option::make_option_shared());
    }
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", second.string());
    BOOST_REQUIRE(ssl.certificate().has_value());
    BOOST_CHECK_EQUAL(ssl.certificate()->crt_file().string(), (first / "server.crt").string());
    BOOST_CHECK_EQUAL(ssl.info(), "SSL certificate selected: '" + (first / "server.crt").string() + "' (shared)");
}

BOOST_AUTO_TEST_CASE(selects_certificate_for_every_combination_of_ecf_ssl_and_ssl_option) {
    ECF_NAME_THIS_TEST();
    const std::string specific_name  = somehost + '.' + someport + ".crt";
    const std::string shared_first   = "shared certificate first, server-specific certificate as fallback";
    const std::string specific_first = "server-specific certificate first, shared certificate as fallback";

    for (const bool has_shared : {false, true}) {
        for (const bool has_specific : {false, true}) {
            auto directory = MakeDirectory{}.create();
            WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
            auto shared = MakeTestFile{}
                              .with(SpecificFileLocation{has_shared ? "server.crt" : "unused-shared", directory})
                              .create();
            auto specific = MakeTestFile{}
                                .with(SpecificFileLocation{has_specific ? specific_name : "unused-specific", directory})
                                .create();

            for (const auto& ecf_ssl : {std::optional<std::string>{},
                                        std::optional<std::string>{""},
                                        std::optional<std::string>{"1"},
                                        std::optional<std::string>{"X"},
                                        std::optional<std::string>{somehost + '.' + someport}}) {
                std::optional<WithTestEnvironmentVariable> ssl_env;
                std::optional<WithoutTestEnvironmentVariable> no_ssl;
                if (ecf_ssl) {
                    ssl_env.emplace("ECF_SSL", *ecf_ssl);
                }
                else {
                    no_ssl.emplace("ECF_SSL");
                }

                for (const bool option : {false, true}) {
                    const auto command = "ecflow_client --host " + somehost + " --port " + someport + " --ping" +
                                         (option ? " --ssl" : "");
                    const auto context = "ECF_SSL=" + (ecf_ssl ? "'" + *ecf_ssl + "'" : std::string("(unset)")) +
                                         (option ? " with --ssl" : "") + ", shared=" + std::to_string(has_shared) +
                                         ", specific=" + std::to_string(has_specific);
                    BOOST_TEST_CONTEXT(context) {
                        if (!ecf_ssl && !option) {
                            MockClientInvoker cli(command);
                            BOOST_CHECK(!cli.environment().ssl());
                            BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(), "");
                            continue;
                        }

                        // ECF_SSL, when set, decides the lookup order; --ssl alone selects specific-first
                        const bool prefer_shared = ecf_ssl && (ecf_ssl->empty() || *ecf_ssl == "1");
                        const auto& strategy     = prefer_shared ? shared_first : specific_first;
                        if (!has_shared && !has_specific) {
                            BOOST_CHECK_EXCEPTION(
                                MockClientInvoker{command}, std::runtime_error, [&](const std::runtime_error& error) {
                                    return std::string(error.what()).find("(using strategy: " + strategy + ")") !=
                                           std::string::npos;
                                });
                            continue;
                        }

                        const bool shared_selected = has_shared && (prefer_shared || !has_specific);
                        MockClientInvoker cli(command);
                        BOOST_CHECK(cli.environment().ssl());
                        BOOST_CHECK_EQUAL(cli.environment().openssl().requested().shared(), prefer_shared);
                        BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(),
                                          shared_selected ? std::string("server.crt") : specific_name);
                    }
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(reports_ssl_enable_source_and_requested_strategy) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
    WithoutTestEnvironmentVariable no_ssl("ECF_SSL");

    const std::string shared_first   = "shared certificate first, server-specific certificate as fallback";
    const std::string specific_first = "server-specific certificate first, shared certificate as fallback";

    auto check_output = [&](bool flag, const std::string& source, const std::string& strategy) {
        for (const bool debug : {false, true}) {
            std::ostringstream output;
            {
                auto* const original = std::cout.rdbuf(output.rdbuf());
                const ScopeExit output_guard([&] { std::cout.rdbuf(original); });
                MockClientInvoker cli("ecflow_client --host " + somehost + " --port " + someport + " --ping" +
                                      (flag ? " --ssl" : "") + (debug ? " -d" : ""));
                BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(), "server.crt");
            }
            if (debug) {
                const auto expected = "SSL enabled: " + source + " (" + strategy + ")";
                BOOST_CHECK_NE(output.str().find(expected), std::string::npos);
                BOOST_CHECK_LT(output.str().find(expected), output.str().find("SSL certificate selected:"));
            }
            else {
                BOOST_CHECK_EQUAL(output.str().find("SSL enabled:"), std::string::npos);
            }
        }
    };

    check_output(true, "via --ssl, ECF_SSL unset", specific_first);
    for (const auto* value : {"", "1", "X", "?"}) {
        WithTestEnvironmentVariable ssl_env("ECF_SSL", value);
        const auto& strategy = std::string(value).empty() || std::string(value) == "1" ? shared_first : specific_first;
        check_output(false, "via ECF_SSL='" + std::string(value) + "'", strategy);
        check_output(true, "via --ssl with ECF_SSL='" + std::string(value) + "'", strategy);
    }
}

BOOST_AUTO_TEST_CASE(reports_selected_certificate_in_debug_output) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", fs::relative(directory.path()).string());
    const auto specific_name = somehost + '.' + someport + ".crt";

    auto check_output = [&](const std::string& shared_first, const std::string& specific_first) {
        for (const auto* mode : {"", "1", "X", "?"}) {
            WithTestEnvironmentVariable ssl_env("ECF_SSL", mode);
            const auto selected = std::string(mode).empty() || std::string(mode) == "1" ? shared_first : specific_first;
            const auto path     = (directory.path() / selected).string();
            const auto kind     = selected == "server.crt" ? "shared" : "server-specific";
            const auto message  = "SSL certificate selected: '" + path + "' (" + kind + ")";

            for (const bool debug : {false, true}) {
                std::ostringstream output;
                {
                    auto* const original = std::cout.rdbuf(output.rdbuf());
                    const ScopeExit output_guard([&] { std::cout.rdbuf(original); });
                    MockClientInvoker cli("ecflow_client --host " + somehost + " --port " + someport + " --ping" +
                                          (debug ? " -d" : ""));
                    BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(), selected);
                }
                if (debug) {
                    BOOST_CHECK_NE(output.str().find(message), std::string::npos);
                }
                else {
                    BOOST_CHECK_EQUAL(output.str().find("SSL certificate selected:"), std::string::npos);
                }
            }
        }
    };

    {
        auto shared = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
        check_output("server.crt", "server.crt");
        auto specific = MakeTestFile{}.with(SpecificFileLocation{specific_name, directory}).create();
        check_output("server.crt", specific_name);
    }
    {
        auto specific = MakeTestFile{}.with(SpecificFileLocation{specific_name, directory}).create();
        check_output(specific_name, specific_name);
    }
}

BOOST_AUTO_TEST_CASE(accepts_certificate_directories_with_optional_trailing_separator) {
    ECF_NAME_THIS_TEST();
    auto directory          = MakeDirectory{}.create();
    const auto certificates = directory.path() / "ssl certificates";
    fs::create_directory(certificates);
    auto shared = MakeTestFile{}.with(SpecificFileLocation{"server.crt", certificates}).create();
    auto specific =
        MakeTestFile{}.with(SpecificFileLocation{somehost + '.' + someport + ".crt", certificates}).create();

    for (const auto& path : {certificates.string(), certificates.string() + "/", fs::relative(certificates).string()}) {
        WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", path);
        for (const auto* mode : {"1", "X"}) {
            WithTestEnvironmentVariable ssl_env("ECF_SSL", mode);
            MockClientInvoker cli("ecflow_client --host " + somehost + " --port " + someport + " --ssl --ping");
            BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(),
                              std::string(mode) == "1" ? "server.crt" : somehost + '.' + someport + ".crt");
        }

        ClientInvoker ui(true, somehost, someport);
        ui.enable_ssl_prefer_specific();
        BOOST_CHECK_EQUAL(ui.get_certificate(), somehost + '.' + someport + ".crt");
        BOOST_CHECK_EQUAL(ui.environment().openssl().info(),
                          "SSL certificate selected: '" + specific.path().string() + "' (server-specific)");

        ClientInvoker shared_ui(true, "sharedhost", someport);
        shared_ui.enable_ssl_prefer_specific();
        BOOST_CHECK_EQUAL(shared_ui.get_certificate(), "server.crt");
        BOOST_CHECK_EQUAL(shared_ui.environment().openssl().info(),
                          "SSL certificate selected: '" + shared.path().string() + "' (shared)");
    }
}

BOOST_AUTO_TEST_CASE(uses_default_certificate_directory_when_override_is_unset) {
    ECF_NAME_THIS_TEST();
    auto directory          = MakeDirectory{}.create();
    const auto certificates = directory.path() / ".ecflowrc" / "ssl";
    fs::create_directories(certificates);
    auto shared = MakeTestFile{}.with(SpecificFileLocation{"server.crt", certificates}).create();
    auto specific =
        MakeTestFile{}.with(SpecificFileLocation{somehost + '.' + someport + ".crt", certificates}).create();
    WithTestEnvironmentVariable home("HOME", directory.path().string());
    WithoutTestEnvironmentVariable ssl_dir("ECF_SSL_DIR");
    WithTestEnvironmentVariable ssl_env("ECF_SSL", "X");

    MockClientInvoker cli("ecflow_client --host " + somehost + " --port " + someport + " --ssl --ping");
    BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(), somehost + '.' + someport + ".crt");

    ClientInvoker ui(true, somehost, someport);
    ui.enable_ssl_prefer_specific();
    BOOST_CHECK_EQUAL(ui.get_certificate(), somehost + '.' + someport + ".crt");
    BOOST_CHECK_EQUAL(ui.environment().openssl().info(),
                      "SSL certificate selected: '" + specific.path().string() + "' (server-specific)");
}

BOOST_AUTO_TEST_CASE(finds_server_tls_files_with_optional_trailing_separator) {
    ECF_NAME_THIS_TEST();
    auto directory   = MakeDirectory{}.create();
    auto certificate = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();

    for (const auto& path : {directory.path().string(), directory.path().string() + "/"}) {
        WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", path);
        ecf::Openssl server;
        server.enable(somehost, someport, ecf::Openssl::Option::make_option_shared());

        const auto key_path = (directory.path() / "server.key").string();
        BOOST_CHECK_EXCEPTION(server.init_for_server(), std::runtime_error, [&](const std::runtime_error& error) {
            return std::string(error.what()).find("'" + key_path + "'") != std::string::npos;
        });

        auto key            = MakeTestFile{}.with(SpecificFileLocation{"server.key", directory}).create();
        const auto pem_path = (directory.path() / "dh1024.pem").string();
        BOOST_CHECK_EXCEPTION(server.init_for_server(), std::runtime_error, [&](const std::runtime_error& error) {
            return std::string(error.what()).find("'" + pem_path + "'") != std::string::npos;
        });

        auto parameters = MakeTestFile{}.with(SpecificFileLocation{"dh2048.pem", directory}).create();
        BOOST_REQUIRE(server.certificate().has_value());
        BOOST_CHECK_EQUAL(server.certificate()->pem_file().string(), (directory.path() / "dh2048.pem").string());
        // All files are found; loading the empty certificate must now fail.
        BOOST_CHECK_THROW(server.init_for_server(), boost::system::system_error);
    }
}

BOOST_AUTO_TEST_CASE(prefers_specific_certificate_independently_of_ssl_environment) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    auto specific  = MakeTestFile{}.with(SpecificFileLocation{somehost + '.' + someport + ".crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string() + "/");
    WithoutTestEnvironmentVariable no_ssl("ECF_SSL");

    auto check_selection = [] {
        ClientInvoker client(true, somehost, someport);
        client.enable_ssl_prefer_specific();
        BOOST_CHECK(client.environment().ssl());
        BOOST_CHECK(client.environment().protocol() == ecf::Protocol::Ssl);
        BOOST_CHECK_EQUAL(client.get_certificate(), somehost + '.' + someport + ".crt");
    };

    check_selection();
    for (const auto* value : {"", "1", "X"}) {
        WithTestEnvironmentVariable ssl_env("ECF_SSL", value);
        check_selection();
    }
}

BOOST_AUTO_TEST_CASE(enables_ssl_for_ui_with_specific_first_selection_and_reports_it) {
    ECF_NAME_THIS_TEST();
    const auto specific_name = somehost + '.' + someport + ".crt";

    for (const bool has_shared : {false, true}) {
        for (const bool has_specific : {false, true}) {
            auto directory = MakeDirectory{}.create();
            WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
            auto shared_file = MakeTestFile{}
                                   .with(SpecificFileLocation{has_shared ? "server.crt" : "unused-shared", directory})
                                   .create();
            auto specific_file =
                MakeTestFile{}
                    .with(SpecificFileLocation{has_specific ? specific_name : "unused-specific", directory})
                    .create();

            // ecFlowUI ignores ECF_SSL, whether unset or requesting either lookup order.
            for (const auto* value : {static_cast<const char*>(nullptr), "", "1", "X"}) {
                std::optional<WithTestEnvironmentVariable> ssl_env;
                std::optional<WithoutTestEnvironmentVariable> no_ssl;
                if (value) {
                    ssl_env.emplace("ECF_SSL", value);
                }
                else {
                    no_ssl.emplace("ECF_SSL");
                }

                ClientInvoker ui(true, somehost, someport);
                if (!has_shared && !has_specific) {
                    BOOST_CHECK_EXCEPTION(ui.enable_ssl_for_ui(), std::runtime_error, [](const std::runtime_error& e) {
                        return std::string(e.what()).find("server-specific certificate first") != std::string::npos;
                    });
                    BOOST_CHECK(!ui.environment().ssl());
                    continue;
                }

                const auto selected = has_specific ? specific_name : std::string("server.crt");
                const auto kind     = has_specific ? "server-specific" : "shared";
                BOOST_CHECK_EQUAL(ui.enable_ssl_for_ui(),
                                  "SSL certificate selected: '" + (directory.path() / selected).string() + "' (" +
                                      kind + ")");
                BOOST_CHECK(ui.environment().protocol() == ecf::Protocol::Ssl);
                BOOST_CHECK_EQUAL(ui.get_certificate(), selected);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(falls_back_to_shared_certificate_when_specific_is_absent) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
    WithoutTestEnvironmentVariable no_ssl("ECF_SSL");

    auto check_selection = [] {
        ClientInvoker client(true, somehost, someport);
        client.enable_ssl_prefer_specific();
        BOOST_CHECK(client.environment().ssl());
        BOOST_CHECK_EQUAL(client.get_certificate(), "server.crt");
    };

    check_selection();
    for (const auto* value : {"", "1", "X", "other"}) {
        WithTestEnvironmentVariable ssl_env("ECF_SSL", value);
        check_selection();

        MockClientInvoker cli("ecflow_client --host " + somehost + " --port " + someport + " --ssl --ping");
        BOOST_CHECK(cli.environment().ssl());
        BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(), "server.crt");
    }
}

BOOST_AUTO_TEST_CASE(selects_certificates_independently_for_multiple_servers) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    auto first     = MakeTestFile{}.with(SpecificFileLocation{somehost + '.' + someport + ".crt", directory}).create();
    auto second    = MakeTestFile{}.with(SpecificFileLocation{somehost + ".31416.crt", directory}).create();
    auto third     = MakeTestFile{}.with(SpecificFileLocation{"otherhost." + someport + ".crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string() + "/");

    ClientInvoker first_client(true, somehost, someport);
    ClientInvoker second_client(true, somehost, "31416");
    ClientInvoker third_client(true, "otherhost", someport);
    ClientInvoker shared_client(true, "sharedhost", someport);
    first_client.enable_ssl_prefer_specific();
    second_client.enable_ssl_prefer_specific();
    third_client.enable_ssl_prefer_specific();
    shared_client.enable_ssl_prefer_specific();

    BOOST_CHECK_EQUAL(first_client.get_certificate(), somehost + '.' + someport + ".crt");
    BOOST_CHECK_EQUAL(second_client.get_certificate(), somehost + ".31416.crt");
    BOOST_CHECK_EQUAL(third_client.get_certificate(), "otherhost." + someport + ".crt");
    BOOST_CHECK_EQUAL(shared_client.get_certificate(), "server.crt");
}

BOOST_AUTO_TEST_CASE(reports_missing_certificates_without_enabling_ssl) {
    ECF_NAME_THIS_TEST();
    auto directory          = MakeDirectory{}.create();
    const auto certificates = directory.path() / "ssl certificates";
    fs::create_directory(certificates);
    WithoutTestEnvironmentVariable no_ssl("ECF_SSL");

    auto check_errors = [&](const fs::path& certificate_directory) {
        for (const auto& host : {somehost, std::string("localhost")}) {
            const auto resolved_host = host == "localhost" ? ecf::Host().name() : host;
            const auto specific      = (certificate_directory / (resolved_host + '.' + someport + ".crt")).string();
            const auto shared        = (certificate_directory / "server.crt").string();
            const auto shared_error =
                "Error: Unable to find certificate file: '" + shared + "' or '" + specific +
                "' (using strategy: shared certificate first, server-specific certificate as fallback)";
            const auto specific_error =
                "Error: Unable to find certificate file: '" + specific + "' or '" + shared +
                "' (using strategy: server-specific certificate first, shared certificate as fallback)";
            auto matches_shared       = [&](const std::runtime_error& error) { return error.what() == shared_error; };
            auto matches_specific     = [&](const std::runtime_error& error) { return error.what() == specific_error; };
            auto matches_cli_specific = [&](const std::runtime_error& error) {
                return std::string(error.what()).find("\n" + specific_error + "\n") != std::string::npos;
            };

            ClientInvoker ui(true, host, someport);
            BOOST_CHECK_EXCEPTION(ui.enable_ssl_prefer_specific(), std::runtime_error, matches_specific);
            BOOST_CHECK(!ui.environment().ssl());
            BOOST_CHECK_EQUAL(ui.get_certificate(), "");
            BOOST_CHECK_EQUAL(ui.environment().openssl().info(), "SSL disabled");

            ecf::Openssl ssl;
            BOOST_CHECK_EXCEPTION(ssl.enable(host, someport, ecf::Openssl::Option::make_option_shared()),
                                  std::runtime_error,
                                  matches_shared);
            BOOST_CHECK(!ssl.enabled());
            BOOST_CHECK_EQUAL(ssl.selected_crt(), "");
            BOOST_CHECK_EXCEPTION(
                MockClientInvoker{"ecflow_client --host " + host + " --port " + someport + " --ssl --ping"},
                std::runtime_error,
                matches_cli_specific);

            for (const auto* mode : {"", "1", "X", "?"}) {
                WithTestEnvironmentVariable ssl_env("ECF_SSL", mode);
                const auto& expected =
                    std::string(mode).empty() || std::string(mode) == "1" ? shared_error : specific_error;
                auto matches_expected     = [&](const std::runtime_error& error) { return error.what() == expected; };
                auto matches_cli_expected = [&](const std::runtime_error& error) {
                    return std::string(error.what()).find("\n" + expected + "\n") != std::string::npos;
                };
                for (const bool flag : {false, true}) {
                    BOOST_CHECK_EXCEPTION(MockClientInvoker{"ecflow_client --host " + host + " --port " + someport +
                                                            " --ping" + (flag ? " --ssl" : "")},
                                          std::runtime_error,
                                          matches_cli_expected);
                }
                BOOST_CHECK_EXCEPTION(ssl.enable_based_on_envvar(host, someport), std::runtime_error, matches_expected);
                BOOST_CHECK(
                    !ssl.try_enable_from_option(host, someport, ecf::Openssl::Option::make_from_envvar_value(mode)));
                BOOST_CHECK(!ssl.enabled());
                BOOST_CHECK_EQUAL(ssl.selected_crt(), "");
            }
        }
    };

    for (const auto& path : {certificates.string(), certificates.string() + "/", fs::relative(certificates).string()}) {
        WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", path);
        check_errors(certificates);
    }
    {
        WithTestEnvironmentVariable home("HOME", directory.path().string());
        WithoutTestEnvironmentVariable ssl_dir("ECF_SSL_DIR");
        check_errors(directory.path() / ".ecflowrc" / "ssl");
    }
}

BOOST_AUTO_TEST_CASE(enables_ssl_preferring_the_specific_certificate_independently_of_ecf_ssl) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    auto specific  = MakeTestFile{}.with(SpecificFileLocation{somehost + '.' + someport + ".crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());

    // As used by the mirror attribute, whatever the ECF_SSL of the server process
    auto check_selection = [&](const std::string& expected) {
        ClientInvoker client;
        client.set_host_port(somehost, someport);
        client.enable_ssl();
        BOOST_CHECK(client.environment().ssl());
        BOOST_CHECK(!client.environment().openssl().requested().shared());
        BOOST_CHECK_EQUAL(client.get_certificate(), expected);
    };
    auto check_missing = [&]() {
        ClientInvoker client;
        client.set_host_port(somehost, someport);
        BOOST_CHECK_EXCEPTION(client.enable_ssl(), std::runtime_error, [](const std::runtime_error& error) {
            return std::string(error.what())
                       .find("(using strategy: server-specific certificate first, shared certificate as fallback)") !=
                   std::string::npos;
        });
        BOOST_CHECK(!client.environment().openssl().enabled());
    };
    auto check_all = [&](const std::string& expected) {
        {
            WithoutTestEnvironmentVariable no_ssl("ECF_SSL");
            expected.empty() ? check_missing() : check_selection(expected);
        }
        for (const auto* value : {"", "1", "X"}) {
            WithTestEnvironmentVariable ssl_env("ECF_SSL", value);
            expected.empty() ? check_missing() : check_selection(expected);
        }
    };

    check_all(somehost + '.' + someport + ".crt");
    fs::remove(specific.path());
    check_all("server.crt");
    fs::remove(shared.path());
    check_all("");
}

BOOST_AUTO_TEST_CASE(does_not_fall_back_when_specific_certificate_cannot_be_loaded) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    auto specific  = MakeTestFile{}
                        .with(SpecificFileLocation{somehost + '.' + someport + ".crt", directory})
                        .with("invalid certificate")
                        .create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string() + "/");

    ClientInvoker client(true, somehost, someport);
    client.enable_ssl_prefer_specific();
    BOOST_CHECK_THROW(client.environment().openssl().init_for_client(), boost::system::system_error);
    BOOST_CHECK_EQUAL(client.get_certificate(), somehost + '.' + someport + ".crt");

    WithTestEnvironmentVariable ssl_env("ECF_SSL", "X");
    MockClientInvoker cli("ecflow_client --host " + somehost + " --port " + someport + " --ssl --ping");
    BOOST_CHECK_THROW(cli.environment().openssl().init_for_client(), boost::system::system_error);
    BOOST_CHECK_EQUAL(cli.environment().openssl().selected_crt(), somehost + '.' + someport + ".crt");
}

BOOST_AUTO_TEST_CASE(summarises_request_and_selection_without_the_certificate_directory) {
    ECF_NAME_THIS_TEST();
    using Option                     = ecf::Openssl::Option;
    const std::string shared_first   = "shared certificate first, server-specific certificate as fallback";
    const std::string specific_first = "server-specific certificate first, shared certificate as fallback";
    const auto specific_name         = somehost + '.' + someport + ".crt";

    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());

    ecf::Openssl ssl;
    BOOST_CHECK_EQUAL(ssl.request_summary(), "disabled");
    BOOST_CHECK_EQUAL(ssl.selection_summary(), "");

    // The value of ECF_SSL is shown as given; an explicitly empty value and an unset variable are distinguished
    ssl.try_enable_from_option(somehost, someport, Option::make_from_envvar_value("X"));
    BOOST_CHECK_EQUAL(ssl.request_summary(), "X (" + specific_first + ")");
    ssl.try_enable_from_option(somehost, someport, Option::make_from_envvar_value(""));
    BOOST_CHECK_EQUAL(ssl.request_summary(), "'' (" + shared_first + ")");
    ssl.try_enable_from_option(somehost, someport, Option::make_option_shared());
    BOOST_CHECK_EQUAL(ssl.request_summary(), "(unset) (" + shared_first + ")");
    BOOST_CHECK_EQUAL(ssl.selection_summary(), "found shared certificate: server.crt");

    auto specific = MakeTestFile{}.with(SpecificFileLocation{specific_name, directory}).create();
    ssl.try_enable_from_option(somehost, someport, Option::make_from_envvar_value(somehost + '.' + someport));
    BOOST_CHECK_EQUAL(ssl.request_summary(), somehost + '.' + someport + " (" + specific_first + ")");
    BOOST_CHECK_EQUAL(ssl.selection_summary(), "found server-specific certificate: " + specific_name);

    // Neither summary reveals the certificate directory
    BOOST_CHECK_EQUAL(ssl.request_summary().find(directory.path().string()), std::string::npos);
    BOOST_CHECK_EQUAL(ssl.selection_summary().find(directory.path().string()), std::string::npos);

    ssl.disable();
    BOOST_CHECK_EQUAL(ssl.request_summary(), "disabled");
    BOOST_CHECK_EQUAL(ssl.selection_summary(), "");
}

BOOST_AUTO_TEST_CASE(initializes_client_context_again_after_a_new_selection) {
    ECF_NAME_THIS_TEST();
    auto directory = MakeDirectory{}.create();
    auto shared    = MakeTestFile{}.with(SpecificFileLocation{"server.crt", directory}).with("invalid shared").create();
    auto specific  = MakeTestFile{}
                        .with(SpecificFileLocation{somehost + '.' + someport + ".crt", directory})
                        .with("invalid specific")
                        .create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());

    // Loading an invalid certificate throws, which shows whether initialization was attempted.
    ecf::Openssl ssl;
    ssl.enable_prefer_specific(somehost, someport);
    BOOST_CHECK_THROW(ssl.init_for_client(), boost::system::system_error);
    // Within one selection, initialization is attempted only once.
    BOOST_CHECK_NO_THROW(ssl.init_for_client());

    // A new selection discards the previous context and is initialized again.
    ssl.enable(somehost, someport, ecf::Openssl::Option::make_option_shared());
    BOOST_CHECK_EQUAL(ssl.selected_crt(), "server.crt");
    BOOST_CHECK_THROW(ssl.init_for_client(), boost::system::system_error);

    // Disabling and enabling again also starts from a fresh context.
    ssl.disable();
    BOOST_CHECK_NO_THROW(ssl.init_for_client()); // SSL disabled: nothing to initialize
    BOOST_CHECK(ssl.try_enable_from_option(somehost, someport, ecf::Openssl::Option::make_option_specific()));
    BOOST_CHECK_EQUAL(ssl.selected_crt(), somehost + '.' + someport + ".crt");
    BOOST_CHECK_THROW(ssl.init_for_client(), boost::system::system_error);
}

BOOST_AUTO_TEST_CASE(selects_peer_certificate_following_the_server_selection) {
    ECF_NAME_THIS_TEST();
    const std::string peer_host = "peerhost";
    const std::string peer_port = "31416";
    const std::string peer_crt  = peer_host + '.' + peer_port + ".crt";

    for (const bool has_shared : {false, true}) {
        for (const bool has_specific : {false, true}) {
            auto directory = MakeDirectory{}.create();
            WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string());
            auto shared_file = MakeTestFile{}
                                   .with(SpecificFileLocation{has_shared ? "server.crt" : "unused-shared", directory})
                                   .create();
            auto specific_file = MakeTestFile{}
                                     .with(SpecificFileLocation{has_specific ? peer_crt : "unused-specific", directory})
                                     .create();

            for (const auto& server_ssl : {std::string("1"), somehost + '.' + someport}) {
                // The process-wide setting must not affect the selection derived from this server.
                WithTestEnvironmentVariable ssl_env("ECF_SSL", server_ssl == "1" ? "X" : "1");
                ecf::Openssl ssl;
                BOOST_CHECK_EQUAL(ssl.try_enable_for_peer(peer_host, peer_port, server_ssl),
                                  has_shared || has_specific);
                const bool shared_selected = has_shared && (server_ssl == "1" || !has_specific);
                BOOST_CHECK_EQUAL(ssl.selected_crt(), shared_selected ? "server.crt" : has_specific ? peer_crt : "");
                BOOST_CHECK_EQUAL(ssl.enabled(), has_shared || has_specific);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(selects_specific_certificate_for_localhost_without_shared_certificate) {
    ECF_NAME_THIS_TEST();
    auto directory         = MakeDirectory{}.create();
    const auto certificate = ecf::Host().name() + '.' + someport + ".crt";
    auto specific          = MakeTestFile{}.with(SpecificFileLocation{certificate, directory}).create();
    WithTestEnvironmentVariable ssl_dir("ECF_SSL_DIR", directory.path().string() + "/");

    ClientInvoker client(true, "localhost", someport);
    client.enable_ssl_prefer_specific();
    BOOST_CHECK_EQUAL(client.get_certificate(), certificate);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_shared_and_options_none_and_certificates_shared_and_specific) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);
    WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "1");

    MockClientInvoker client("ecflow_client -d --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), "1");
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_specific_and_options_none_and_certificates_shared_and_specific) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);
    WithTestEnvironmentVariable ecf_ssl("ECF_SSL", somehost + '.' + someport);

    MockClientInvoker client("ecflow_client -d --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);

    // Note:
    //   The actual value of ECF_SSL is not used to find the specific certificate.
    //   Instead, the host name is resolved by the OS, and the selected port is used.
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_shared_and_options_none_and_certificates_specific_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});

    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);
    WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "1");

    MockClientInvoker client("ecflow_client -d --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_shared_and_options_none_and_certificates_shared_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);
    WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "1");

    MockClientInvoker client("ecflow_client -d --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), "1");
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_shared_and_options_ssl_and_certificates_shared_and_specific) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);
    WithTestEnvironmentVariable ecf_ssl("ECF_SSL", "1");

    MockClientInvoker client("ecflow_client -d --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), "1");
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_none_and_options_ssl_and_certificates_shared_and_specific) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_none_and_options_ssl_and_certificates_specific_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_none_and_options_ssl_and_certificates_shared_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), "1");
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_none_and_options_host_ssl_and_certificates_shared_and_specific) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_none_and_options_host_ssl_and_certificates_specific_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_request_none_and_options_host_ssl_and_certificates_shared_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), "1");
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_host_request_none_and_options_host_ssl_and_certificates_shared_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "to_be_overridden");
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), "1");
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_env_host_request_none_and_options_host_ssl_and_certificates_specific_only) {
    ECF_NAME_THIS_TEST();
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "to_be_overridden");
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(
    is_able_to_handle_env_host_request_none_and_options_host_ssl_and_certificates_shared_and_specific) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestFile specific_crt(NamedTestFile{somehost + '.' + someport + ".crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "to_be_overridden");
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ssl --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(env.ssl());
    BOOST_REQUIRE(env.openssl().certificate());
    BOOST_CHECK_EQUAL(env.openssl().certificate()->to_envvar_value(), somehost + '.' + someport);
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_environment_without_ssl) {
    ECF_NAME_THIS_TEST();
    WithTestFile shared_crt(NamedTestFile{"server.crt"});
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "to_be_overridden");
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);
    WithTestEnvironmentVariable ecf_user("ECF_USER", someuser);

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --ping");
    const ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.get_user_name(), someuser);
    BOOST_CHECK(!env.ssl());
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_environment_using_host_port_and_hostfile_with_no_env_vars) {
    auto content = fs::path{"test_hostsfile.txt"};
    WithTestFile hostsfile_content(NamedTestFile{content.c_str()}, R"(
# Some comment
host1    # Another comment
  host2:5678
)");
    WithTestEnvironmentVariable ecf_hostfile("ECF_HOSTFILE", content.string());

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --port " + someport + " --ping");
    ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.host_file(), content);
    BOOST_CHECK(env.host_file_policy_is_task());
    BOOST_CHECK(!env.host_file_policy_is_all());

    {
        std::string error;
        auto next = env.get_next_host(error);
        BOOST_CHECK(next);

        BOOST_CHECK_EQUAL(env.host(), "host1");
        BOOST_CHECK_EQUAL(env.port(), someport);
        // Surprise!
        //
        // I was expecting ecf::Str::DEFAULT_PORT_NUMBER() here, but no...
        // Because ECF_PORT / --port are used to define a port, that port is then used
        // by default when no port is defined in the hostfile.
        //
    }

    {
        std::string error;
        auto next = env.get_next_host(error);
        BOOST_CHECK(next);

        BOOST_CHECK_EQUAL(env.host(), "host2");
        BOOST_CHECK_EQUAL(env.port(), "5678");
    }
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_environment_using_host_port_and_hostfile_with_overriden_host_port_env_vars) {
    WithTestEnvironmentVariable ecf_host("ECF_HOST", "to_be_overridden");
    WithTestEnvironmentVariable ecf_port("ECF_PORT", "12345");

    auto content = fs::path{"test_hostsfile.txt"};
    WithTestFile hostsfile_content(NamedTestFile{content.c_str()}, R"(
# Some comment
host1    # Another comment
  host2:5678
)");
    WithTestEnvironmentVariable ecf_hostfile("ECF_HOSTFILE", content.string());

    MockClientInvoker client("ecflow_client -d --host " + somehost + " --port " + someport + " --ping");
    ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.host_file(), content);
    BOOST_CHECK(env.host_file_policy_is_task());
    BOOST_CHECK(!env.host_file_policy_is_all());

    {
        std::string error;
        auto next = env.get_next_host(error);
        BOOST_CHECK(next);

        BOOST_CHECK_EQUAL(env.host(), "host1");
        BOOST_CHECK_EQUAL(env.port(), someport);
        // Surprise!
        //
        // I was expecting ecf::Str::DEFAULT_PORT_NUMBER() here, but no...
        // Because ECF_PORT / --port are used to define a port, that port is then used
        // by default when no port is defined in the hostfile.
        //
    }

    {
        std::string error;
        auto next = env.get_next_host(error);
        BOOST_CHECK(next);

        BOOST_CHECK_EQUAL(env.host(), "host2");
        BOOST_CHECK_EQUAL(env.port(), "5678");
    }
}

BOOST_AUTO_TEST_CASE(is_able_to_handle_environment_using_host_port_and_hostfile_with_non_overriden_host_port_env_vars) {
    WithTestEnvironmentVariable ecf_host("ECF_HOST", somehost);
    WithTestEnvironmentVariable ecf_port("ECF_PORT", someport);

    auto content = fs::path{"test_hostsfile.txt"};
    WithTestFile hostsfile_content(NamedTestFile{content.c_str()}, R"(
# Some comment
host1    # Another comment
  host2:5678
)");
    WithTestEnvironmentVariable ecf_hostfile("ECF_HOSTFILE", content.string());

    MockClientInvoker client("ecflow_client -d --ping");
    ClientEnvironment& env = client.environment();

    BOOST_CHECK_EQUAL(env.host(), somehost);
    BOOST_CHECK_EQUAL(env.port(), someport);
    BOOST_CHECK_EQUAL(env.host_file(), content);
    BOOST_CHECK(env.host_file_policy_is_task());
    BOOST_CHECK(!env.host_file_policy_is_all());

    {
        std::string error;
        auto next = env.get_next_host(error);
        BOOST_CHECK(next);

        BOOST_CHECK_EQUAL(env.host(), "host1");
        BOOST_CHECK_EQUAL(env.port(), someport);
        // Surprise!
        //
        // I was expecting ecf::Str::DEFAULT_PORT_NUMBER() here, but no...
        // Because ECF_PORT / --port are used to define a port, that port is then used
        // by default when no port is defined in the hostfile.
        //
    }

    {
        std::string error;
        auto next = env.get_next_host(error);
        BOOST_CHECK(next);

        BOOST_CHECK_EQUAL(env.host(), "host2");
        BOOST_CHECK_EQUAL(env.port(), "5678");
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()

#endif
