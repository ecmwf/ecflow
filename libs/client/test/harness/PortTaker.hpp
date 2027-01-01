// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <list>
#include <string>

#include <boost/asio.hpp>

#include "ecflow/core/Converter.hpp"

namespace ecf::test {

///
/// @brief Takes ports as a server of another process does, and holds them until the object is destroyed.
///
class PortTaker {
public:
    ///
    /// @brief Listens on the given port, which the next server launched on it then finds in use.
    ///
    /// @param[in] port The port
    /// @throws boost::system::system_error if the port cannot be bound or listened on.
    ///
    void take(const std::string& port) {
        using boost::asio::ip::tcp;
        auto& holder = holders_.emplace_back(io_);
        holder.open(tcp::v4());
        // As the server does, so that the closed connections of an earlier server do not hold the port
        holder.set_option(tcp::acceptor::reuse_address(true));
        holder.bind({tcp::v4(), ecf::convert_to<unsigned short>(port)});
        holder.listen();
    }

private:
    boost::asio::io_context io_;                        ///< The context of the sockets
    std::list<boost::asio::ip::tcp::acceptor> holders_; ///< The sockets that hold the ports
};

} // namespace ecf::test
