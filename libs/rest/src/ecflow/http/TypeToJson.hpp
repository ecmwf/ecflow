// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <functional>
#include <string>

#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/attribute/ClockAttr.hpp"
#include "ecflow/attribute/CronAttr.hpp"
#include "ecflow/attribute/DateAttr.hpp"
#include "ecflow/attribute/DayAttr.hpp"
#include "ecflow/attribute/GenericAttr.hpp"
#include "ecflow/attribute/LateAttr.hpp"
#include "ecflow/attribute/NodeAttr.hpp"
#include "ecflow/attribute/QueueAttr.hpp"
#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/attribute/TimeAttr.hpp"
#include "ecflow/attribute/TodayAttr.hpp"
#include "ecflow/attribute/Variable.hpp"
#include "ecflow/attribute/ZombieAttr.hpp"
#include "ecflow/base/Stats.hpp"
#include "ecflow/core/TimeSlot.hpp"
#include "ecflow/http/JSON.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Expression.hpp"
#include "ecflow/node/Flag.hpp"
#include "ecflow/node/InLimit.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/LimitFwd.hpp"
#include "ecflow/node/MirrorAttr.hpp"
#include "ecflow/node/Node.hpp"

/**
 * IMPORTANT
 *
 * The following `to_json` functions are used by nlohmann::json library to convert the given object to a JSON object.
 *
 * These functions are effectively customization points, found using ADL (Argument-Dependent Lookup), and so need to be
 * declared in the same namespace as the object.
 */

void to_json(ecf::http::ojson&, const ::Meter&);
void to_json(ecf::http::ojson&, const ::Label&);
void to_json(ecf::http::ojson&, const ::Variable&);
void to_json(ecf::http::ojson&, const ::Event&);
void to_json(ecf::http::ojson&, const ::limit_ptr&);
void to_json(ecf::http::ojson&, const ::Limit&);
void to_json(ecf::http::ojson&, const ::InLimit&);
void to_json(ecf::http::ojson&, const ::DateAttr&);
void to_json(ecf::http::ojson&, const ::DayAttr&);
void to_json(ecf::http::ojson&, const ::RepeatDate&);
void to_json(ecf::http::ojson&, const ::RepeatDateTime&);
void to_json(ecf::http::ojson&, const ::RepeatDay&);
void to_json(ecf::http::ojson&, const ::RepeatDateList&);
void to_json(ecf::http::ojson&, const ::RepeatDateTimeList&);
void to_json(ecf::http::ojson&, const ::RepeatInteger&);
void to_json(ecf::http::ojson&, const ::RepeatEnumerated&);
void to_json(ecf::http::ojson&, const ::RepeatString&);
void to_json(ecf::http::ojson&, const ::Repeat&);
void to_json(ecf::http::ojson&, const ::Stats&);
void to_json(ecf::http::ojson&, const ::Expression*);
void to_json(ecf::http::ojson&, const ::Expression&);
void to_json(ecf::http::ojson&, const ::QueueAttr&);
void to_json(ecf::http::ojson&, const ::ZombieAttr&);
void to_json(ecf::http::ojson&, const ::GenericAttr&);
namespace ecf {
void to_json(ecf::http::ojson&, const ecf::TimeAttr&);
void to_json(ecf::http::ojson&, const ecf::TodayAttr&);
void to_json(ecf::http::ojson&, const ecf::CronAttr&);
void to_json(ecf::http::ojson&, const ecf::Flag&);

///
/// @brief Adds the Persona of a node to a JSON object: `persona` (the node's own Persona, or null),
///        `effective_persona` (its effective Persona, or null) and `effective_persona_origin` (the path of the node
///        holding it, or null).
///
/// @param[in] node The node.
/// @param[in,out] j The object the keys are added to.
///
void add_persona(const Node& node, ecf::http::ojson& j);

///
/// @brief Builds the Persona of a node from the reply of a read of its Persona.
///
/// @param[in] path The path of the node.
/// @param[in] reply The reply: the lines `persona=`, `effective=` and `origin=`, each exactly once, `<n/a>` for an
///                  absent value.
/// @return An object with `path`, `persona`, `effective_persona` and `effective_persona_origin`, null for an absent
///         value.
/// @throws ecf::http::HttpServerException with status 502 (bad gateway) when the reply is not a reply to a read: a
///         line missing, repeated or unknown.
///
ecf::http::ojson persona_from_reply(const std::string& path, const std::string& reply);

///
/// @brief Applies a change of the Persona of a node, then reads it back from the server.
///
/// @param[in] path The path of the node.
/// @param[in] operation The operation of the change (`create`, `update` or `remove`), for the message.
/// @param[in] change Sends the change; throws when the change is refused or cannot be sent.
/// @param[in] read_back Reads the Persona of the node in a second request, returning the reply of the read.
/// @return The Persona of the node after the change, from the reply of the read (see persona_from_reply()).
/// @throws Whatever @p change throws, the read never made then; ecf::http::HttpServerException with status 502 (bad
///         gateway) when the change is applied but the read back fails or replies unexpectedly, saying that the
///         change was applied.
///
ecf::http::ojson persona_after_change(const std::string& path,
                                      const std::string& operation,
                                      const std::function<void()>& change,
                                      const std::function<std::string()>& read_back);
void to_json(ecf::http::ojson&, const ecf::LateAttr*);
void to_json(ecf::http::ojson&, const ecf::LateAttr&);
void to_json(ecf::http::ojson&, const ecf::TimeSlot&);
void to_json(ecf::http::ojson&, const ecf::AutoCancelAttr*);
void to_json(ecf::http::ojson&, const ecf::AutoCancelAttr&);
void to_json(ecf::http::ojson&, const ecf::AutoArchiveAttr*);
void to_json(ecf::http::ojson&, const ecf::AutoArchiveAttr&);
void to_json(ecf::http::ojson&, const ecf::AutoRestoreAttr*);
void to_json(ecf::http::ojson&, const ecf::AutoRestoreAttr&);
void to_json(ecf::http::ojson&, const ecf::AvisoAttr&);
void to_json(ecf::http::ojson&, const ecf::MirrorAttr&);
} // namespace ecf
