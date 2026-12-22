// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <boost/asio/ip/tcp.hpp>

namespace ecf {

///
/// @brief Registers a connected socket again with the reactor of Boost.Asio.
///
/// @details A tool such as proxychains intercepts connect(), and replaces the socket by one connected through a
/// proxy, using dup2(). The effect depends on when Boost.Asio registers the socket:
///
///   - on Linux (epoll), when the socket is opened. The registration is lost with the original socket: the events of
///     the new one are never reported, and every wait on it lasts until the deadline. Registering the socket again,
///     after the connection is established, makes its events visible.
///   - on macOS (kqueue), when an operation first has to wait on the socket, which is after the replacement. The
///     events of the new socket are reported in any case, and registering it again is not necessary.
///
/// The function does the same on both platforms, and has no other effect when the socket was not replaced.
///
/// The function must be called between the completion of the connect operation and the start of the next operation,
/// as any outstanding operation on the socket is cancelled.
///
/// @param[in,out] socket The connected socket; it is closed when the registration fails
/// @param[in] protocol The protocol of the endpoint to which the socket is connected
/// @return The error that prevented the registration; no error on success.
///
boost::system::error_code reregister_socket(boost::asio::ip::tcp::socket::lowest_layer_type& socket,
                                            const boost::asio::ip::tcp& protocol);

} // namespace ecf
