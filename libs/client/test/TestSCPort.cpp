// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <string>

#include <boost/asio.hpp>

#include "SCPort.hpp"
#include "ecflow/test/scaffold/EcfPortLock.hpp"
#include "ecflow/test/scaffold/LockFile.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_SCPort)

///
/// @brief Verifies that a port held by a socket that does not listen is not taken as available, and is left without a
///        lock.
///
/// On Linux, such a port refuses connections, as a free port does, although no server can bind it.
///
ECF_TEST_CASE(test_find_available_port_skips_a_port_bound_without_listening) {
    using namespace ecf::test::scaffold;
    using boost::asio::ip::tcp;

    // The locks are created in a directory of the test, so that no lock of another test affects the search
    const auto directory = MakeDirectory{}.create();
    WithTestEnvironmentVariable locks("ECF_PORT_LOCK_DIR", fs::absolute(directory.path()).string());

    // The system chooses the port held; the socket is bound for the whole test, and never listens
    boost::asio::io_context io;
    tcp::acceptor holder(io);
    holder.open(tcp::v4());
    holder.bind({tcp::v4(), 0});
    const int held = holder.local_endpoint().port();

    // The port before it is locked, so that the search moves on to the port held
    const int locked = held - 1;
    ECF_REQUIRE(EcfPortLock::try_port_lock(locked));

    const int found = std::stoi(ecf::SCPort::find_available_port(std::to_string(locked)));
    ECF_CHECK_GT(found, held);
    ECF_CHECK(fs::exists(LockFile::port_lock_path(std::to_string(found))));
    ECF_CHECK(!fs::exists(LockFile::port_lock_path(std::to_string(held))));
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
