// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "ecflow/core/HttpLibrary.hpp"
#include "ecflow/http/DefsStorage.hpp"

namespace ecf::http {

void routing(httplib::Server& http_server);

namespace v1 {

void not_implemented(const httplib::Request& request, httplib::Response& response);

void suites_options(const httplib::Request& request, httplib::Response& response);
void suites_create(const httplib::Request& request, httplib::Response& response);
void suites_read(const httplib::Request& request, httplib::Response& response);

void suites_info_options(const httplib::Request& request, httplib::Response& response);
void suites_info_read(const httplib::Request& request, httplib::Response& response);

void node_tree_options(const httplib::Request& request, httplib::Response& response);
void node_tree_read(const httplib::Request& request, httplib::Response& response);

void node_definition_options(const httplib::Request& request, httplib::Response& response);
void node_definition_read(const httplib::Request& request, httplib::Response& response);
void node_definition_update(const httplib::Request& request, httplib::Response& response);
void node_definition_delete(const httplib::Request& request, httplib::Response& response);

void node_status_options(const httplib::Request& request, httplib::Response& response);
void node_status_read(const httplib::Request& request, httplib::Response& response);
void node_status_update(const httplib::Request& request, httplib::Response& response);

void node_info_options(const httplib::Request& request, httplib::Response& response);
void node_info_read(const httplib::Request& request, httplib::Response& response);

void node_attributes_options(const httplib::Request& request, httplib::Response& response);
void node_attributes_create(const httplib::Request& request, httplib::Response& response);
void node_attributes_read(const httplib::Request& request, httplib::Response& response);
///
/// @brief Answers an OPTIONS request of /v1/suites/{path}/persona, with the methods allowed.
///
/// @param[in] request The request; `matches[1]` holds the path of the node.
/// @param[out] response The response: 204 with the methods allowed; otherwise an error status, with the reason in the
/// message.
///
void node_persona_options(const httplib::Request& request, httplib::Response& response);
///
/// @brief Creates the Persona of a node without one, from the body {"persona": "<user>"}, as the authenticated user.
///
/// @param[in] request The request; `matches[1]` holds the path of the node.
/// @param[out] response The response: 201 with the Persona of the node as the server reads it, and its Location;
/// otherwise 401 without authentication or with credentials rejected by the server, 400 for an invalid Persona or
/// body, 404 for an unknown node, 409 for a node already holding a Persona, 502 for an unexpected reply of the server,
/// with the reason in the message.
///
void node_persona_create(const httplib::Request& request, httplib::Response& response);
///
/// @brief Reads the Persona of a node, its effective Persona and the node holding it, from the definitions held by the
/// API.
///
/// @param[in] request The request; `matches[1]` holds the path of the node.
/// @param[out] response The response: 200 with the Persona of the node; otherwise 404 for an unknown node, with the
/// reason in the message.
///
void node_persona_read(const httplib::Request& request, httplib::Response& response);
///
/// @brief Replaces the Persona of a node holding one, from the body {"persona": "<user>"}, as the authenticated user.
///
/// @param[in] request The request; `matches[1]` holds the path of the node.
/// @param[out] response The response: 200 with the Persona of the node as the server reads it; otherwise 401 without
/// authentication or with credentials rejected by the server, 400 for an invalid Persona or body, 404 for an unknown
/// node or a node without a Persona, 502 for an unexpected reply of the server, with the reason in the message.
///
void node_persona_update(const httplib::Request& request, httplib::Response& response);
///
/// @brief Removes the Persona of a node holding one, as the authenticated user.
///
/// @param[in] request The request; `matches[1]` holds the path of the node.
/// @param[out] response The response: 200 with the Persona of the node as the server reads it; otherwise 401 without
/// authentication or with credentials rejected by the server, 404 for an unknown node or a node without a Persona, 502
/// for an unexpected reply of the server, with the reason in the message.
///
void node_persona_delete(const httplib::Request& request, httplib::Response& response);
void node_attributes_update(const httplib::Request& request, httplib::Response& response);
void node_attributes_delete(const httplib::Request& request, httplib::Response& response);

void node_script_options(const httplib::Request& request, httplib::Response& response);
void node_script_read(const httplib::Request& request, httplib::Response& response);
void node_script_update(const httplib::Request& request, httplib::Response& response);

void node_output_options(const httplib::Request& request, httplib::Response& response);
void node_output_read(const httplib::Request& request, httplib::Response& response);

void server_ping_options(const httplib::Request& request, httplib::Response& response);
void server_ping_read(const httplib::Request& request, httplib::Response& response);

void server_status_options(const httplib::Request& request, httplib::Response& response);
void server_status_read(const httplib::Request& request, httplib::Response& response);
void server_status_update(const httplib::Request& request, httplib::Response& response);

void server_attributes_options(const httplib::Request& request, httplib::Response& response);
void server_attributes_create(const httplib::Request& request, httplib::Response& response);
void server_attributes_read(const httplib::Request& request, httplib::Response& response);
void server_attributes_update(const httplib::Request& request, httplib::Response& response);
void server_attributes_delete(const httplib::Request& request, httplib::Response& response);

void server_statistics_options(const httplib::Request& request, httplib::Response& response);
void server_statistics_read(const httplib::Request& request, httplib::Response& response);

} // namespace v1

} // namespace ecf::http
