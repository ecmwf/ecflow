// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cerrno>
#include <chrono>
#include <fstream>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include <boost/asio.hpp>
#include <boost/test/unit_test.hpp>
#include <sys/wait.h>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/node/JobProfiler.hpp"
#include "ecflow/node/System.hpp"
#include "ecflow/server/Server.hpp"
#include "ecflow/server/ServerEnvironment.hpp"
#include "ecflow/server/ServerStartup.hpp"
#include "ecflow/test/scaffold/FakeAccountDatabase.hpp"
#include "ecflow/test/scaffold/FakePrivileges.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Process.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf;
namespace scaffold = ecf::test::scaffold;

namespace {

/// The settings of the server that the environment can give, cleared for the start-ups of the tests
const std::vector<const char*> server_settings{
    "ECF_HOME",           "ECF_PORT",          "ECF_LOG",          "ECF_CHECK",         "ECF_CHECKOLD",
    "ECF_PASSWD",         "ECF_CUSTOM_PASSWD", "ECF_LISTS",        "ECF_CHECKINTERVAL", "ECF_PRUNE_NODE_LOG",
    "ECF_TASK_THRESHOLD", "ECF_SSL",           "ECF_DEBUG_SERVER", "ECF_INTERVAL",      "ECF_CHECKMODE",
    "ECF_JOB_CMD",        "ECF_KILL_CMD",      "ECF_STATUS_CMD",   "ECF_CHECK_CMD",     "ECF_URL_CMD",
    "ECF_URL_BASE",       "ECF_URL",           "ECF_MICRODEF",     "ECF_MICRO"};

///
/// @brief A start-up directory holding the configuration file of a free port, enabling Personas or not, the working
///        directory for the lifetime of the object, with none of the settings of the server given by the environment;
///        the start-up privileges, System, the log, the task threshold and the server flag are restored afterwards.
///
class PersonaStartup {
public:
    explicit PersonaStartup(bool enabled, const std::string& default_persona = {})
        : original_path_(fs::current_path()),
          original_threshold_(JobProfiler::task_threshold()),
          original_server_(Ecf::server()),
          directory_(scaffold::MakeDirectory{}.create()),
          port_(scaffold::MakePort{}.with(scaffold::AutomaticPortValue{3171}).create()) {
        for (const auto* name : server_settings) {
            cleared_.emplace_back(name);
        }
        port_text_ = ecf::convert_to<std::string>(port_.value());
        std::ofstream(directory_.path() / (Host{}.name() + "." + port_text_ + ".ecf.cfg"))
            << R"({"version": 1, "ecflow": {"server": {"variables": {}, "persona": {"enabled": )"
            << (enabled ? "true" : "false")
            << (default_persona.empty() ? std::string() : R"(, "default": ")" + default_persona + "\"") << "}}}}";
        fs::current_path(directory_.path());
    }

    PersonaStartup(const PersonaStartup&)            = delete;
    PersonaStartup& operator=(const PersonaStartup&) = delete;

    ~PersonaStartup() {
        BaseServer::set_startup_privileges_for_test(nullptr);
        BaseServer::set_startup_accounts_for_test(nullptr);
        System::destroy();
        Log::destroy();
        JobProfiler::set_task_threshold(original_threshold_);
        Ecf::set_server(original_server_);
        std::error_code error;
        fs::current_path(original_path_, error);
    }

    [[nodiscard]] const std::string& port() const { return port_text_; }
    [[nodiscard]] const fs::path& directory() const { return directory_.path(); }

    /// Whether the port is free: no listening socket holds it
    [[nodiscard]] bool port_is_free() const {
        boost::asio::io_context io;
        boost::asio::ip::tcp::acceptor acceptor(io);
        boost::system::error_code error;
        const boost::asio::ip::tcp::endpoint endpoint(boost::asio::ip::tcp::v4(), port_.value());
        acceptor.open(endpoint.protocol(), error);
        if (!error) {
            acceptor.bind(endpoint, error);
        }
        return !error;
    }

    /// The content of the log of the server, written so far
    [[nodiscard]] static std::string log() {
        BOOST_REQUIRE(Log::instance());
        Log::instance()->flush_only();
        std::string content;
        BOOST_REQUIRE(File::open(Log::instance()->path(), content));
        return content;
    }

private:
    fs::path original_path_;
    unsigned int original_threshold_;
    bool original_server_;
    std::list<scaffold::WithoutTestEnvironmentVariable> cleared_;
    scaffold::Directory directory_;
    scaffold::Port port_;
    std::string port_text_;
};

/// Waits, with a bound, for a child to exit, without collecting it; true when it has exited
bool exited_within(pid_t pid, std::chrono::seconds bound) {
    const auto deadline = std::chrono::steady_clock::now() + bound;
    while (std::chrono::steady_clock::now() < deadline) {
        siginfo_t info{};
        if (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG | WNOWAIT) == 0 && info.si_pid == pid) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Server)

BOOST_AUTO_TEST_SUITE(T_PersonaStartup)

///
/// @brief A server enabling Personas whose privileges pass the checks starts: System runs commands as Personas, the
///        statistics and the log state it (R-CFG-0500, R-CFG-0510).
///
BOOST_AUTO_TEST_CASE(test_server_with_acceptable_privileges_starts) {
    ECF_NAME_THIS_TEST();

    PersonaStartup startup(true);
    auto privileges = std::make_shared<scaffold::FakePrivileges>();
    BaseServer::set_startup_privileges_for_test(privileges);
    ServerEnvironment environment({"ServerEnvironment", "--port=" + startup.port()});
    boost::asio::io_context io;
    BasicServer server(io, environment);
    BOOST_CHECK(privileges->calls == (std::vector<std::string>{"raise", "clear", "forbid"}));
    BOOST_CHECK(System::instance()->configuration().personas_enabled);
    BOOST_CHECK(server.stats().personas_);
    const auto log = PersonaStartup::log();
    BOOST_CHECK_MESSAGE(log.find("Personas are enabled: commands run as their Personas") != std::string::npos, log);
}

///
/// @brief A server enabling Personas with an acceptable default Persona starts, giving it to System, naming it in its
///        log and its statistics; one whose default cannot be used refuses to start before listening, with the reason
///        (R-CFG-1140, R-CFG-1150, R-CFG-1160, R-CFG-1170).
///
BOOST_AUTO_TEST_CASE(test_default_persona_is_checked_at_start_up) {
    ECF_NAME_THIS_TEST();

    auto accounts = std::make_shared<scaffold::FakeAccountDatabase>();
    accounts->add_user("ecflow-default", 2000, 2000)
        .add_user("ecflow-sharing", 2001, 2001, {1000}) // in the group of the server (FakePrivileges)
        .add_user("ecfroot", 0, 0)
        .add_user("ecfserver", 1000, 1000);
    {
        PersonaStartup startup(true, "ecflow-default");
        BaseServer::set_startup_privileges_for_test(std::make_shared<scaffold::FakePrivileges>());
        BaseServer::set_startup_accounts_for_test(accounts);
        ServerEnvironment environment({"ServerEnvironment", "--port=" + startup.port()});
        boost::asio::io_context io;
        BasicServer server(io, environment);
        BOOST_CHECK(System::instance()->configuration().default_persona ==
                    std::optional<std::string>("ecflow-default"));
        BOOST_CHECK_EQUAL(server.stats().default_persona_, "ecflow-default");
        const auto log = PersonaStartup::log();
        BOOST_CHECK_MESSAGE(log.find("as the default Persona ecflow-default") != std::string::npos, log);
    }
    for (const auto& [user, reason] :
         std::vector<std::pair<std::string, std::string>>{{"nosuchaccount", "unknown account"},
                                                          {"ecfroot", "superuser"},
                                                          {"ecfserver", "server account"},
                                                          {"ecflow-sharing", "in the group 1000 of the server"}}) {
        BOOST_TEST_CONTEXT(user) {
            PersonaStartup startup(true, user);
            BaseServer::set_startup_privileges_for_test(std::make_shared<scaffold::FakePrivileges>());
            BaseServer::set_startup_accounts_for_test(accounts);
            ServerEnvironment environment({"ServerEnvironment", "--port=" + startup.port()});
            boost::asio::io_context io;
            BOOST_CHECK_EXCEPTION(
                BasicServer(io, environment), std::runtime_error, [&reason = reason](const std::runtime_error& e) {
                    const std::string what = e.what();
                    BOOST_TEST_INFO("what: " << what);
                    return what.find("The server refuses to start. The default Persona cannot be used") == 0 &&
                           what.find(reason) != std::string::npos;
                });
            BOOST_CHECK(startup.port_is_free());
            BOOST_CHECK(!System::instance()->configuration().personas_enabled);
        }
    }
}

///
/// @brief A server enabling Personas whose start-up checks fail, here because the clearing leaves a capability, refuses
///        to start before listening: its constructor throws the reason, the port is never bound, and System never
///        enables Personas (R-CFG-0470, R-CFG-0480).
///
BOOST_AUTO_TEST_CASE(test_server_whose_clearing_fails_never_listens) {
    ECF_NAME_THIS_TEST();

    PersonaStartup startup(true);
    auto privileges                  = std::make_shared<scaffold::FakePrivileges>();
    privileges->clearing_leaves_some = true;
    BaseServer::set_startup_privileges_for_test(privileges);
    ServerEnvironment environment({"ServerEnvironment", "--port=" + startup.port()});
    boost::asio::io_context io;
    BOOST_CHECK_EXCEPTION(BasicServer(io, environment), std::runtime_error, [](const std::runtime_error& e) {
        return std::string(e.what()).find("ambient and inheritable capability sets are not empty") != std::string::npos;
    });
    BOOST_CHECK(startup.port_is_free());
    BOOST_CHECK(!System::instance()->configuration().personas_enabled);
}

///
/// @brief The start-up of the server, as ecflow_server runs it (ecf::server_main), with fake privileges whose clearing
///        fails: the server exits with a non-zero status, its reason on the standard error, nothing listening
///        (R-CFG-0470, R-CFG-0480, R-CFG-0490).
///
BOOST_AUTO_TEST_CASE(test_server_main_whose_clearing_fails_exits) {
    ECF_NAME_THIS_TEST();

    PersonaStartup startup(true);
    const auto error_file = startup.directory() / "stderr";
    const pid_t child     = ::fork();
    BOOST_REQUIRE_GE(child, 0);
    if (child == 0) {
        // The child runs the start-up of the server, its standard error to a file; no test assertion is made here
        const int fd = ::open(error_file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd < 0 || ::dup2(fd, 2) < 0) {
            ::_exit(125);
        }
        auto privileges                  = std::make_shared<scaffold::FakePrivileges>();
        privileges->clearing_leaves_some = true;
        BaseServer::set_startup_privileges_for_test(privileges);
        ::_exit(ecf::server_main({"ecflow_server", "--port", startup.port()}));
    }
    const bool exited = exited_within(child, std::chrono::seconds(30));
    if (!exited) {
        ::kill(child, SIGKILL);
    }
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    BOOST_REQUIRE_MESSAGE(exited, "the server did not exit");
    BOOST_CHECK(WIFEXITED(status));
    BOOST_CHECK_NE(WEXITSTATUS(status), 0);
    BOOST_CHECK_NE(WEXITSTATUS(status), 125);
    std::string error;
    BOOST_REQUIRE(File::open(error_file.string(), error));
    BOOST_CHECK_MESSAGE(error.find("ambient and inheritable capability sets are not empty") != std::string::npos,
                        error);
    BOOST_CHECK(startup.port_is_free());
}

///
/// @brief A server not enabling Personas never runs the checks, and neither its statistics nor its start-up log say
///        anything about Personas (R-CFG-0520).
///
BOOST_AUTO_TEST_CASE(test_server_without_personas_runs_no_check) {
    ECF_NAME_THIS_TEST();

    PersonaStartup startup(false);
    auto privileges      = std::make_shared<scaffold::FakePrivileges>();
    privileges->on_linux = false; // would be refused, were the checks run
    BaseServer::set_startup_privileges_for_test(privileges);
    ServerEnvironment environment({"ServerEnvironment", "--port=" + startup.port()});
    boost::asio::io_context io;
    BasicServer server(io, environment);
    BOOST_CHECK(privileges->calls.empty());
    BOOST_CHECK(!System::instance()->configuration().personas_enabled);
    BOOST_CHECK(!server.stats().personas_);
    const auto log = PersonaStartup::log();
    BOOST_CHECK_MESSAGE(log.find("Persona") == std::string::npos, log);
}

///
/// @brief The server executable enabling Personas without the privileges to run commands as Personas (on macOS, on any
///        account; on Linux, without the capabilities) refuses to start: its reason on the standard error, a non-zero
///        exit status, and nothing listening (R-CFG-0390, R-CFG-0410, R-CFG-0480, R-CFG-0490).
///
BOOST_AUTO_TEST_CASE(test_server_executable_without_privileges_refuses_to_start) {
    ECF_NAME_THIS_TEST();

    PersonaStartup startup(true);
    const auto server = fs::path(CMAKE_ECFLOW_BUILD_DIR()) / "bin" / "ecflow_server";
    BOOST_REQUIRE(fs::exists(server));
    scaffold::Process process(server, {"--port", startup.port()}, startup.directory());
    const bool exited = exited_within(process.pid(), std::chrono::seconds(30));
    if (!exited) {
        process.terminate();
    }
    const int status = process.wait();
    const auto error = process.read_stderr();
    BOOST_REQUIRE_MESSAGE(exited, "the server did not exit; standard error:\n" << error);
    BOOST_CHECK_NE(status, 0);
    BOOST_CHECK_MESSAGE(error.find("Personas are enabled, but the server cannot run commands as Personas safely") !=
                            std::string::npos,
                        error);
#if defined(__linux__)
    BOOST_CHECK_MESSAGE(
        error.find(::geteuid() == 0 ? "user id is 0" : "CAP_SETUID and CAP_SETGID") != std::string::npos, error);
#else
    BOOST_CHECK_MESSAGE(error.find("Personas are supported on Linux only") != std::string::npos, error);
#endif
    BOOST_CHECK(startup.port_is_free());
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
