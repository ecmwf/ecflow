// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/SocketRegistration.hpp"

#include <unistd.h>

namespace ecf {

boost::system::error_code reregister_socket(boost::asio::ip::tcp::socket::lowest_layer_type& socket,
                                            const boost::asio::ip::tcp& protocol) {
    boost::system::error_code error;

    const auto descriptor = socket.release(error);
    if (error) {
        boost::system::error_code ignored;
        socket.close(ignored);
        return error;
    }

    socket.assign(protocol, descriptor, error);
    if (error) {
        ::close(descriptor); // The descriptor is owned by no socket
    }
    return error;
}

} // namespace ecf
