// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <functional>
#include <string>
#include <utility>

namespace ecf {

///
/// @brief Asks the harness to start a server on any available port, instead of a port chosen by the test.
///
/// A port found available can be taken by another process before the server listens on it. The harness then starts the
/// server again on another port, which it cannot do when the test chooses the port.
///
/// A test that needs the port before the server starts, such as to name a password file, gives a preparation: the
/// harness calls it for each port that it tries, before the server is launched there.
///
class AvailablePort {
public:
    ///
    /// @brief The preparation of a test for a given port.
    ///
    using Preparation = std::function<void(const std::string& port)>;

    static constexpr int max_attempts = 5; ///< The greatest number of ports that the harness tries

    ///
    /// @brief Creates a request for any available port.
    ///
    /// @param[in] preparation Called with each port tried, before the server is launched; none when empty. Each call
    ///            replaces what the previous one prepared.
    ///
    explicit AvailablePort(Preparation preparation = {})
        : preparation_{std::move(preparation)} {}

    ///
    /// @brief Prepares the test for the given port.
    ///
    /// @param[in] port The port on which the server is about to be launched
    /// @throws std::exception, or any other exception, thrown by the preparation.
    ///
    void prepare(const std::string& port) const {
        if (preparation_) {
            preparation_(port);
        }
    }

private:
    Preparation preparation_; ///< The preparation of the test; may be empty
};

} // namespace ecf
