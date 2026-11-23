// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <string>

#include "ecflow/attribute/PersonaAttr.hpp"

class Node;

namespace ecf::persona {

///
/// @brief The effective Persona of a node, and the node holding it.
///
/// @details The Persona is a copy, but the origin is borrowed from the tree of nodes: the origin and its ancestors
///          must remain alive while the origin is used, and the path reported by origin_path() reflects their state
///          at the time of the call (a rename or a move of a node on the path changes it). A resolved value is meant
///          to be used at once, by the code that resolved it, and not kept.
///
struct ResolvedPersona
{
    ecf::PersonaAttr persona;     ///< The effective Persona.
    const Node* origin = nullptr; ///< The node holding the Persona; never nullptr in a resolved value.

    ///
    /// @brief Returns the origin of the effective Persona, as reported to users.
    ///
    /// @return The absolute path of the node holding the Persona, as it is at the time of the call.
    ///
    [[nodiscard]] std::string origin_path() const;
};

///
/// @brief Resolves the effective Persona of a node.
///
/// @details The effective Persona is the node's own Persona, otherwise the Persona of the closest ancestor up to the
///          suite. An alias holds no Persona: the resolution starts at its task. There is no default for the server:
///          a node without any Persona on its path has no effective Persona, and its commands run as the server
///          account.
///
/// @param[in] node The node whose effective Persona is resolved.
/// @return The effective Persona and its origin, or no value when no node on the path holds a Persona.
///
std::optional<ResolvedPersona> resolve(const Node& node);

} // namespace ecf::persona
