// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ecf {

///
/// @brief Runs the server as the executable ecflow_server does: reads its environment and options, constructs the
///        server of the protocol requested, and serves until it stops.
///
/// @details A failure of the start-up, including a refusal of the start-up checks of a server enabling Personas, is
///          reported on the standard error, and gives the exit status 1.
///
/// @param[in] args The arguments of the command line, the name of the program first.
/// @param[in] before_start Called once the environment is valid, before the server is constructed (e.g. to register
///                         the Aviso backend); nothing when empty.
/// @return The exit status of the server.
///
int server_main(std::vector<std::string> args, const std::function<void()>& before_start = {});

} // namespace ecf
