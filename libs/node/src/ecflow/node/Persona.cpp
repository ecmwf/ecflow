// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/Persona.hpp"

#include "ecflow/node/Node.hpp"

namespace ecf::persona {

std::string ResolvedPersona::origin_path() const {
    return origin ? origin->absNodePath() : std::string{};
}

std::optional<ResolvedPersona> resolve(const Node& node) {
    // The parent of an alias is its task, so the walk starts there for an alias, which holds no Persona
    for (const Node* current = &node; current; current = current->parent()) {
        if (const auto* persona = current->get_persona(); persona) {
            return ResolvedPersona{*persona, current};
        }
    }
    return std::nullopt;
}

} // namespace ecf::persona
