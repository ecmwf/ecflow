// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>

#include "ecflow/node/MirrorAttr.hpp"

namespace ecf::test {

///
/// @brief Builds the mirror attribute used by the tests that need a node to be mirrored without polling it.
///
/// The mirror is named "m" and refers to a remote server at "host", port 3141, polled every 60 s, without SSL,
/// authentication or propagation. Building the attribute starts no poller.
///
/// @param[in] parent Node holding the mirror
/// @param[in] remote_path Path of the mirrored node on the remote server
/// @return The mirror attribute, to be added to the parent.
///
inline ecf::MirrorAttr make_test_mirror(Node* parent, const std::string& remote_path = "/remote/t") {
    return ecf::MirrorAttr{parent, "m", remote_path, "host", "3141", "60", false, "", "", false};
}

} // namespace ecf::test
