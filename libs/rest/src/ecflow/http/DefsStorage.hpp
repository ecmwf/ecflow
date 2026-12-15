// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/http/JSON.hpp"

namespace ecf::http {

///
/// @brief Returns the copy of the tree of the ecFlow server, as last refreshed.
///
/// A copy, once returned, is never changed by a refresh: each refresh publishes a new copy, so that a request reads a
/// consistent tree for as long as it holds the returned pointer. A node of the tree does not keep the tree alive:
/// hold the pointer while any part of the tree is in use (see get_node()). The copy is shared by concurrent requests:
/// the reads that change the state kept by a node hold lock_lazy_state(), and a request that changes the tree changes
/// a copy_of_defs().
///
/// @return The copy, never null.
/// @throws HttpServerException with status 403 while the server uses Permissions, and 503 when no copy is
///         available.
///
std::shared_ptr<Defs> get_defs();

///
/// @brief Serialises the reads of a published copy that change the state a node keeps for later reads.
///
/// Such reads create or rewrite state that a node keeps for later reads: the explanations of a status (the trees of
/// expressions, and the references of expressions and limits that they resolve) and the generated variables (created
/// on first read, some rewritten at each read). A copy of the tree reads that state, and holds the lock too. Hold the
/// lock for the whole read; never take it while holding it already.
///
/// @return The lock, held.
///
std::unique_lock<std::mutex> lock_lazy_state();

///
/// @brief Returns a private copy of the copy of the tree of the ecFlow server, as last refreshed, for a request that
///        changes it.
///
/// @return The copy, never null.
/// @throws HttpServerException as get_defs().
///
std::shared_ptr<Defs> copy_of_defs();

///
/// @brief Returns whether the ecFlow server uses Permissions attributes, which the REST API does not support.
///
/// The service learns it from the last refresh of its copy of the tree: either the refresh is denied by the
/// authorisation of Permissions (a server using them admits only the users it lists), or the refreshed tree carries a
/// server Permissions attribute. It holds until a refresh succeeds with a tree without a server attribute.
///
/// @return True while every request must be refused. Never throws.
///
bool server_uses_permissions() noexcept;

///
/// @brief Returns the message with which every request is refused while the server uses Permissions.
///
/// @return The message, stating that the REST API does not support Permissions.
///
const std::string& permissions_refusal();

void start_update_defs_loop(int interval);
void stop_update_defs_loop();

void trigger_defs_update();
void trigger_defs_update(std::function<void()> function);

} // namespace ecf::http
