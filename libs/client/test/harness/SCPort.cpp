// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "SCPort.hpp"

#include <iostream>

#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/test/scaffold/EcfPortLock.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using ecf::test::scaffold::EcfPortLock;

namespace ecf {

// init the globals. Note we do not use 3141, so that in the case where we already
// have a remote/local server started external to the test, it does not clash
// Also debug and release version use different port numbers to avoid clashes, if both tests run at same time

#ifdef DEBUG
int SCPort::thePort_ = 3161;
#else
int SCPort::thePort_ = 3144;
#endif

std::string SCPort::next() {
    bool debug = false;
    ecf::environment::get("ECF_DEBUG_TEST", debug);

    if (debug) {
        std::cout << "\nSCPort::next() : ";
    }

    // Allow parallel tests

    if (auto port = ecf::environment::fetch("ECF_FREE_PORT"); port) {
        if (debug) {
            std::cout << " seed_port=ECF_FREE_PORT=(" << port.value() << ")";
        }
        try {
            thePort_ = ecf::convert_to<int>(port.value());
        }
        catch (...) {
            std::cout << "SCPort::next()  ECF_FREE_PORT(" << port.value() << ") not convertible to an integer\n";
        }
    }

    // This is used to test remote servers(or legacy server with new client). Here ECF_HOST=localhost in the test
    // scripts
    std::string host = ClientEnvironment::hostSpecified();
    if (debug) {
        std::cout << " ECF_HOST('" << host << "')";
    }

    if (host == ecf::string_constants::localhost) {
        if (auto port = ecf::environment::fetch(ecf::environment::ECF_PORT); port) {
            if (!port.value().empty()) {
                if (debug) {
                    std::cout << " ECF_PORT('" << port.value() << "')\n";
                }
                return port.value();
            }
        }
        if (debug) {
            std::cout << " !!!!!! ERROR when ECF_HOST=localhost  EXPECTED ECF_PORT to be set !!!!!! ";
        }
    }

    if (debug) {
        std::cout << "\n";
    }
    std::string the_port = next_only(debug);
    if (debug) {
        std::cout << " SCPort::next() returning free port=" << the_port << "\n";
    }
    return the_port;
}

std::string SCPort::next_only(bool debug) {
    if (debug) {
        std::cout << " SCPort::next_only : starting seed_port(" << thePort_ << ")\n";
    }

    // Use a combination of local lock file, and pinging the server
    while (!EcfPortLock::is_free(thePort_, debug)) {
        thePort_++;
    }

    if (debug) {
        std::cout << " SCPort::next_only() seed_port(" << thePort_ << ")\n";
    }
    return SCPort::find_available_port(std::to_string(thePort_));
}

namespace {

/// @brief Determines whether a failed ping indicates that nothing is listening on the port.
///
/// A port is considered free only when the connection attempt was refused (or the host could not be
/// resolved). Any other failure (authentication failure, protocol mismatch, a connection that was
/// accepted and then closed, a timeout, a TLS handshake failure, ...) means that some process is
/// already listening on the port, even if it is not an ecFlow server speaking the expected protocol.
///
/// @param[in] error_msg The message of the exception raised by the failed ping
/// @return true if the port is free; false otherwise
bool indicates_nothing_listening(const std::string& error_msg) {
    return error_msg.find("connection was refused") != std::string::npos ||
           error_msg.find("Connection refused") != std::string::npos ||
           error_msg.find("could not be resolved") != std::string::npos;
}

} // namespace

bool SCPort::is_free_port(int port, bool debug) {
    // A failed ping must distinguish between:
    //    a/ Nothing is listening  : <FREE> port
    //    b/ Something is listening: <BUSY> port (an ecFlow server, or any other process)

    if (debug) {
        std::cout << "  ClientInvoker::is_free_port: checking port " << port << "\n";
    }

    // A custom user without a password for the port is refused before connecting, which would make every port busy
    const ecf::test::scaffold::WithoutTestEnvironmentVariable without_user("ECF_USER");

    ClientInvoker client;
    client.set_retry_connection_period(std::chrono::seconds{1}); // avoid long wait
    client.set_connection_attempts(1);                           // avoid long wait

    const auto the_port = ecf::convert_to<std::string>(port);
    try {
        if (debug) {
            std::cout << "   Trying to connect to server on '" << ecf::string_constants::localhost << ":" << the_port
                      << "'\n";
        }
        client.set_host_port(ecf::string_constants::localhost, the_port);
        client.pingServer();
        if (debug) {
            std::cout << "   Connected to server on port " << the_port << ". Returning FALSE\n";
        }
        return false;
    }
    catch (std::runtime_error& e) {
        std::string msg = e.what();
        if (debug) {
            std::cout << "   " << msg;
        }
        if (indicates_nothing_listening(msg)) {
            if (debug) {
                std::cout << "   Nothing is listening on port " << the_port << ". Returning TRUE\n";
            }
            return true;
        }
        if (debug) {
            std::cout << "   Something is listening on port " << the_port << " (but did not answer the ping),"
                      << " hence port is used. Returning FALSE\n";
        }
        return false;
    }
}

std::string SCPort::find_free_port(int seed_port_number, bool debug) {
    // A failed ping must distinguish between:
    //    a/ Nothing is listening  : <FREE> port
    //    b/ Something is listening: <BUSY> port (an ecFlow server, or any other process)

    if (debug) {
        std::cout << "  ClientInvoker::find_free_port: starting with port " << seed_port_number << "\n";
    }
    int the_port = seed_port_number;
    std::string free_port;
    ClientInvoker client;
    client.set_retry_connection_period(std::chrono::seconds{1}); // avoid long wait
    client.set_connection_attempts(1);                           // avoid long wait
    while (true) {
        free_port = ecf::convert_to<std::string>(the_port);
        try {
            if (debug) {
                std::cout << "   Trying to connect to server on '" << ecf::string_constants::localhost << ":"
                          << free_port << "'\n";
            }
            client.set_host_port(ecf::string_constants::localhost, free_port);
            client.pingServer();
            if (debug) {
                std::cout << "   Connected to server on port " << free_port << " trying next port\n";
            }
            the_port++;
        }
        catch (std::runtime_error& e) {
            std::string error_msg = e.what();
            if (debug) {
                std::cout << "   " << error_msg;
            }
            if (indicates_nothing_listening(error_msg)) {
                if (debug) {
                    std::cout << "   Found free port " << free_port << "\n";
                }
                break;
            }
            if (debug) {
                std::cout << "   Something is listening on port " << the_port
                          << " (but did not answer the ping), hence port is used, trying next port\n";
            }
            the_port++;
        }
    }
    return free_port;
}

std::string SCPort::find_available_port(const std::string& port) {
    auto current_port = ecf::convert_to<int>(port);

    // The goal is to create a unique port number, allowing debug and release tests to run at the same time
    // Since several serves might run on same machine, on different workspaces, checking lock file is not sufficient.
    // We try to ensure the port is available by attempting to contact the server to confirm that the lock has been
    // performed.

    // (1) Search for port that is not locked (i.e. for which there is no `.lock` file)
    for (int selected_port = EcfPortLock::try_next_port_lock(current_port, true); /* always advance */;
         selected_port     = EcfPortLock::try_next_port_lock(selected_port + 1, true)) {
        const auto selected = ecf::convert_to<std::string>(selected_port);
        // A port held by a socket that does not listen can refuse connections, as a free port does: only binding the
        // port, as the server does, tells them apart
        if (EcfPortLock::is_tcp_port_free(selected_port) && SCPort::is_free_port(selected_port, true)) {
            // We found the free port that we wanted!
            return selected;
        }
        // This port is in use, by a process that holds no lock: the lock is released, as nobody would remove it later
        EcfPortLock::remove(selected);
    }
}

} // namespace ecf
