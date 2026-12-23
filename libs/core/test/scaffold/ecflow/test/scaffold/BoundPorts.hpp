// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <set>

namespace ecf::test::scaffold {

///
/// @brief Returns the TCP ports on which a process listens, over IPv4 or IPv6.
///
/// The ports are read from the system, from the sockets that the process holds, without connecting to them or
/// binding them.
///
/// @param[in] pid The process, owned by the user of the test
/// @return The ports; empty when the process listens on none, or does not run.
/// @throws std::runtime_error if the sockets of a running process cannot be read, so that the ports returned are always
///   complete, or on a system other than Linux and macOS.
///
[[nodiscard]] std::set<int> listening_tcp_ports(int pid);

///
/// @brief Returns the UDP ports that a process has bound, over IPv4 or IPv6.
///
/// @copydetails listening_tcp_ports
///
[[nodiscard]] std::set<int> bound_udp_ports(int pid);

} // namespace ecf::test::scaffold
