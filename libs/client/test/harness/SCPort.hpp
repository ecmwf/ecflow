// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>

namespace ecf {

// If two different process/servers both try to use the same port number, you
// get an "Address in use" error, even if one the process is dead. This is
// because the kernel does not immediately release the resource and there is
// time out period. To get round this we will start the new server/client
// and use a different port number.

class SCPort {
public:
    SCPort() = delete;

    /// Check ECF_HOST and ECF_PORT first, otherwise calls next_only
    static std::string next();

    /// make sure we have a unique port, each time next_only() is called;
    static std::string next_only(bool debug = false);

    /**
     * Check if there is *no* ecFlow server running on the given port.
     *
     * The check is performed by connecting to the port (on localhost) and issuing a ping request.
     *
     * \returns false, if: (1) the server answers with a ping response;
     *                     (2) the request is accepted, but fails due to failed authentication;
     *                     (3) there is a mismatch communication protocol (4.x vs 5.x)
     *          true, otherwise
     */
    static bool is_free_port(int port, bool debug = false);

    ///
    /// @brief Locks the first available port, searching upwards from the given port.
    ///
    /// A port is available when it has no lock file, can be bound, and refuses connections. The lock file of the port
    /// returned is kept, and so are those created for the ports found to be in use.
    ///
    /// @param[in] port The port to start the search from
    /// @return The locked port; the caller removes its lock file.
    /// @throws std::runtime_error if the given port is not a number.
    ///
    static std::string find_available_port(const std::string& port);

    // find free port on local host. Not 100% accurate, use in test
    [[deprecated]] static std::string find_free_port(int seed_port_number, bool debug = false);

private:
    static int thePort_;
};

} // namespace ecf
