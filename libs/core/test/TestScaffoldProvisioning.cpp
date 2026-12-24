// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <csignal>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unistd.h>
#include <vector>

#include <boost/asio.hpp>
#include <boost/test/unit_test.hpp>
#include <sys/wait.h>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/BoundPorts.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using ecf::test::scaffold::empty_password_file_variables;
using ecf::test::scaffold::MakeDirectory;
using ecf::test::scaffold::server_command_with_home;
using ecf::test::scaffold::server_command_without_empty_password_file_variables;
using ecf::test::scaffold::WithoutEmptyPasswordFileVariables;
using ecf::test::scaffold::WithoutTestEnvironmentVariable;
using ecf::test::scaffold::WithTestEnvironmentVariable;

namespace {

std::optional<std::string> value_of(const char* variable) {
    const char* value = std::getenv(variable);
    return (value == nullptr) ? std::nullopt : std::optional<std::string>{value};
}

///
/// @brief Binds an open socket to a port of its own, in the range 12000-12999 that is reserved for this use.
///
/// The reservations of the scaffold probe IPv4 only, so that a port found in use at the bind is passed over.
///
/// @tparam Socket A TCP or UDP socket, or a TCP acceptor
/// @param[in,out] socket The socket, open and not bound
/// @param[in] ipv6 True for a socket of IPv6, which is then restricted to that family
/// @return The reservation, to be kept while the socket is open: sockets that do not listen can share a port on Linux
///
template <typename Socket>
[[nodiscard]] std::unique_ptr<ecf::test::scaffold::Port> bind_to_a_free_port(Socket& socket, bool ipv6) {
    using namespace ecf::test::scaffold;
    using protocol_t = typename Socket::protocol_type;

    constexpr bool is_tcp = std::is_same_v<protocol_t, boost::asio::ip::tcp>;
    if (is_tcp) {
        // As the probe of the scaffold does, so that a connection in TIME_WAIT does not refuse the port
        socket.set_option(boost::asio::socket_base::reuse_address(true));
    }
    if (ipv6) {
        socket.set_option(boost::asio::ip::v6_only(true));
    }
    for (Port::port_t from = 12000;;) {
        auto port = MakePort{}.with(AutomaticPortValue{from, is_tcp ? Transport::TCP : Transport::UDP}).create_owned();
        BOOST_REQUIRE_LT(port->value(), 13000U);
        const auto number = static_cast<unsigned short>(port->value());
        boost::system::error_code error;
        socket.bind({ipv6 ? protocol_t::v6() : protocol_t::v4(), number}, error);
        if (!error) {
            return port;
        }
        BOOST_REQUIRE_MESSAGE(error == boost::asio::error::address_in_use, error.message());
        from = port->value() + 1;
    }
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_Core)

BOOST_AUTO_TEST_SUITE(T_ScaffoldProvisioning)

///
/// @brief Verifies that the ports of a process are all those it listens on, for each transport and address family.
///
BOOST_AUTO_TEST_CASE(test_bound_ports_of_a_process) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;
    using boost::asio::ip::tcp;
    using boost::asio::ip::udp;

    const auto tcp_before = listening_tcp_ports(::getpid());
    const auto udp_before = bound_udp_ports(::getpid());
    const auto with       = [](std::set<int> ports, int first, int second) {
        ports.insert({first, second});
        return ports;
    };
    for (const bool ipv6 : {false, true}) {
        BOOST_TEST_CONTEXT("IPv" << (ipv6 ? 6 : 4)) {
            // Declared before the sockets, so that each port stays reserved until its socket is closed
            std::vector<std::unique_ptr<Port>> reservations;
            boost::asio::io_context io;
            boost::system::error_code error;
            tcp::socket not_listening(io);
            not_listening.open(ipv6 ? tcp::v6() : tcp::v4(), error);
            if (ipv6 && error == boost::asio::error::address_family_not_supported) {
                BOOST_TEST_MESSAGE("IPv6 is not available: " << error.message());
                continue;
            }
            BOOST_REQUIRE_MESSAGE(!error, error.message());
            reservations.push_back(bind_to_a_free_port(not_listening, ipv6));

            std::array<tcp::acceptor, 2> listeners{tcp::acceptor(io), tcp::acceptor(io)};
            for (auto& listener : listeners) {
                listener.open(ipv6 ? tcp::v6() : tcp::v4());
                reservations.push_back(bind_to_a_free_port(listener, ipv6));
                BOOST_REQUIRE_NE(listener.local_endpoint().port(), not_listening.local_endpoint().port());
                listener.listen();
            }
            std::array<udp::socket, 2> receivers{udp::socket(io), udp::socket(io)};
            for (auto& receiver : receivers) {
                receiver.open(ipv6 ? udp::v6() : udp::v4());
                reservations.push_back(bind_to_a_free_port(receiver, ipv6));
            }

            BOOST_CHECK(listening_tcp_ports(::getpid()) ==
                        with(tcp_before, listeners[0].local_endpoint().port(), listeners[1].local_endpoint().port()));
            BOOST_CHECK(bound_udp_ports(::getpid()) ==
                        with(udp_before, receivers[0].local_endpoint().port(), receivers[1].local_endpoint().port()));
        }
    }
    BOOST_CHECK(listening_tcp_ports(::getpid()) == tcp_before);
    BOOST_CHECK(bound_udp_ports(::getpid()) == udp_before);
}

///
/// @brief Verifies that a process that has exited has no port, both before and after it is waited for.
///
BOOST_AUTO_TEST_CASE(test_bound_ports_of_an_exited_process) {
    ECF_NAME_THIS_TEST();

    using namespace ecf::test::scaffold;

    const auto pid = ::fork();
    BOOST_REQUIRE_GE(pid, 0);
    if (pid == 0) {
        ::_exit(0);
    }
    siginfo_t information{};
    BOOST_REQUIRE_EQUAL(::waitid(P_PID, static_cast<id_t>(pid), &information, WEXITED | WNOWAIT), 0);
    BOOST_CHECK(listening_tcp_ports(pid).empty());
    BOOST_CHECK(bound_udp_ports(pid).empty());

    int status = 0;
    BOOST_REQUIRE_EQUAL(::waitpid(pid, &status, 0), pid);
    BOOST_CHECK(listening_tcp_ports(pid).empty());
    BOOST_CHECK(bound_udp_ports(pid).empty());
}

BOOST_AUTO_TEST_CASE(test_make_directory_gives_distinct_paths_within_a_test) {
    ECF_NAME_THIS_TEST();

    const auto first  = MakeDirectory{}.create();
    const auto second = MakeDirectory{}.create();

    BOOST_CHECK_NE(first.path(), second.path());
}

BOOST_AUTO_TEST_CASE(test_make_directory_gives_distinct_paths_after_removal) {
    ECF_NAME_THIS_TEST();

    fs::path removed;
    {
        const auto directory = MakeDirectory{}.create();
        removed              = directory.path();
    }
    const auto directory = MakeDirectory{}.create();

    BOOST_CHECK_NE(directory.path(), removed);
}

BOOST_AUTO_TEST_CASE(test_make_directory_removal_keeps_other_directories) {
    ECF_NAME_THIS_TEST();

    const auto outer = MakeDirectory{}.create();
    { const auto inner = MakeDirectory{}.create(); }

    BOOST_CHECK(fs::is_directory(outer.path()));
}

BOOST_AUTO_TEST_CASE(test_empty_password_file_variables_lists_only_empty_values) {
    ECF_NAME_THIS_TEST();

    using names = std::vector<std::string>;
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        BOOST_CHECK(empty_password_file_variables() == (names{"ECF_PASSWD", "ECF_CUSTOM_PASSWD"}));
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom.passwd");
        BOOST_CHECK(empty_password_file_variables() == (names{"ECF_PASSWD"}));
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        BOOST_CHECK(empty_password_file_variables() == (names{"ECF_CUSTOM_PASSWD"}));
    }
    {
        WithoutTestEnvironmentVariable passwd("ECF_PASSWD");
        WithoutTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD");
        BOOST_CHECK(empty_password_file_variables().empty());
    }
}

BOOST_AUTO_TEST_CASE(test_server_command_without_empty_password_file_variables) {
    ECF_NAME_THIS_TEST();

    const fs::path server{"/path/to/ecflow_server"};
    const std::vector<std::string> arguments{"--port", "3141", "-d"};
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");

        const auto command = server_command_without_empty_password_file_variables(server, arguments);

        BOOST_CHECK_EQUAL(command.executable, fs::path{"/usr/bin/env"});
        BOOST_CHECK(
            command.arguments ==
            (std::vector<std::string>{
                "-u", "ECF_PASSWD", "-u", "ECF_CUSTOM_PASSWD", "/path/to/ecflow_server", "--port", "3141", "-d"}));
        // The environment of the test process is unchanged
        BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{""});
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{""});
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithoutTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD");

        const auto command = server_command_without_empty_password_file_variables(server, arguments);

        BOOST_CHECK_EQUAL(command.executable, server);
        BOOST_CHECK(command.arguments == arguments);
    }
}

BOOST_AUTO_TEST_CASE(test_server_command_with_home) {
    ECF_NAME_THIS_TEST();

    const fs::path server{"/path/to/ecflow_server"};
    const std::vector<std::string> arguments{"--port", "3141"};
    const auto home = value_of("HOME");
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom.passwd");

        const auto command = server_command_with_home(server, arguments, "/path/to/home");

        BOOST_CHECK_EQUAL(command.executable, fs::path{"/usr/bin/env"});
        BOOST_CHECK(command.arguments ==
                    (std::vector<std::string>{
                        "-u", "ECF_PASSWD", "HOME=/path/to/home", "/path/to/ecflow_server", "--port", "3141"}));
    }
    {
        WithoutTestEnvironmentVariable passwd("ECF_PASSWD");
        WithoutTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD");

        // A relative HOME is made absolute
        const auto command = server_command_with_home(server, arguments, "home");

        BOOST_CHECK_EQUAL(command.executable, fs::path{"/usr/bin/env"});
        BOOST_CHECK(command.arguments ==
                    (std::vector<std::string>{
                        "HOME=" + (fs::current_path() / "home").string(), "/path/to/ecflow_server", "--port", "3141"}));
    }
    BOOST_CHECK_THROW(server_command_with_home(server, arguments, fs::path{}), std::invalid_argument);
    // The environment of the test process is unchanged
    BOOST_CHECK(value_of("HOME") == home);
}

BOOST_AUTO_TEST_CASE(test_without_empty_password_file_variables_clears_only_empty_values) {
    ECF_NAME_THIS_TEST();

    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        {
            WithoutEmptyPasswordFileVariables guard;

            BOOST_CHECK(!value_of("ECF_PASSWD").has_value());
            BOOST_CHECK(!value_of("ECF_CUSTOM_PASSWD").has_value());
        }
        BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{""});
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{""});
    }
    {
        WithTestEnvironmentVariable passwd("ECF_PASSWD", "/path/to/ecf.passwd");
        WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "");
        {
            WithoutEmptyPasswordFileVariables guard;

            BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{"/path/to/ecf.passwd"});
            BOOST_CHECK(!value_of("ECF_CUSTOM_PASSWD").has_value());
        }
        BOOST_CHECK(value_of("ECF_PASSWD") == std::optional<std::string>{"/path/to/ecf.passwd"});
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{""});
    }
}

BOOST_AUTO_TEST_CASE(test_without_empty_password_file_variables_leaves_other_values_unchanged) {
    ECF_NAME_THIS_TEST();

    WithoutTestEnvironmentVariable passwd("ECF_PASSWD");
    WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", "/path/to/custom.passwd");
    {
        WithoutEmptyPasswordFileVariables guard;

        BOOST_CHECK(!value_of("ECF_PASSWD").has_value());
        BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{"/path/to/custom.passwd"});
    }
    BOOST_CHECK(!value_of("ECF_PASSWD").has_value());
    BOOST_CHECK(value_of("ECF_CUSTOM_PASSWD") == std::optional<std::string>{"/path/to/custom.passwd"});
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
