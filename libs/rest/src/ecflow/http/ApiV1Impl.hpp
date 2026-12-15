// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <exception>

#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/HttpLibrary.hpp"
#include "ecflow/http/JSON.hpp"

namespace ecf::http {

///
/// @brief Tells whether a failure reports credentials that were rejected.
///
/// The server rejects credentials with an unclassified reply whose message starts with "Command not accepted, due
/// to: Authentication (user) failed"; the client refuses to send a request whose credentials it cannot set up, with a
/// message that starts with a fixed sentence. Only these two forms are recognised, each at the start of its message, so
/// that a message quoting the data of a request (a name, a label) is never taken for a rejection of credentials.
///
/// @param[in] e The failure
/// @param[in] coded The classification of the server reply; null for a failure raised by the client or the API
/// @return True when the failure reports rejected credentials.
///
bool is_authentication_failure(const std::exception& e, const ecf::CodedError* coded);

struct InfoQueryContext
{
    bool recursive;
    std::string node_types;
    std::string node_states;
    std::string sortby;
    std::string count;
};

ojson get_basic_node_tree(const std::string& path);
ojson get_full_node_tree(const std::string& path, bool with_id, bool with_gen_vars);
ojson get_sparser_node_tree(const std::string& path);

void add_suite(const httplib::Request& request, httplib::Response& response);

ojson get_suites();

ojson get_suites_info(const InfoQueryContext& ctx);

ojson get_server_attributes();
ojson add_server_attribute(const httplib::Request& request);
ojson update_server_attribute(const httplib::Request& request);
ojson delete_server_attribute(const httplib::Request& request);

///
/// @brief Returns a node of the copy of the tree of the ecFlow server.
///
/// The node keeps the whole copy alive, its ancestors included, for as long as it is held, whatever the refreshes
/// that publish a later copy in the meantime.
///
/// @param[in] path The absolute path of the node.
/// @return The node, never null.
/// @throws HttpServerException with status 404 when no node has that path, or as get_defs() when no copy is
///         available.
///
node_ptr get_node(const std::string& path);

ojson get_node_definition(const std::string& path);
ojson update_node_definition(const httplib::Request& request);

ojson get_node_attributes(const std::string& path);
ojson add_node_attribute(const httplib::Request& request);

///
/// @brief Returns the Persona of a node, from the definitions held by the API.
///
/// @param[in] path The path of the node.
/// @return The path, `persona`, `effective_persona` and `effective_persona_origin` (null when absent).
/// @throws std::exception when the node cannot be found, or is an alias (as the server refuses the read of an alias).
///
ojson get_node_persona(const std::string& path);

///
/// @brief Creates, updates or removes the Persona of a node on the server.
///
/// @details The request is sent as the authenticated user: with a token, the account of the REST service.
///
/// @param[in] request The request; its body holds `persona` for `create` and `update`.
/// @param[in] operation `create`, `update` or `remove`.
/// @return The Persona of the node after the change, as the server reads it in a second request: a change made
///         meanwhile by another client shows.
/// @throws std::exception when the request is invalid or the server refuses it, with the reason; with status 502 when
///         the change is applied but reading it back fails.
///
ojson change_node_persona(const httplib::Request& request, const std::string& operation);
ojson update_node_attribute(const httplib::Request& request);
ojson delete_node_attribute(const httplib::Request& request);

ojson get_node_status(const httplib::Request& request);
ojson update_node_status(const httplib::Request& request);

ojson get_node_info(const std::string& path, const InfoQueryContext& ctx);

ojson get_node_output(const httplib::Request& request);

ojson update_script_content(const httplib::Request& request);

} // namespace ecf::http
