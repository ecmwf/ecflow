// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/http/Client.hpp"

#include <string>

#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/core/Child.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/http/BasicAuth.hpp"
#include "ecflow/http/HttpServerException.hpp"
#if defined(ECF_OPENSSL)
    #include "ecflow/http/TokenStorage.hpp"
#endif

// For token based authentication, this user account
// needs to have full access to server as it is acting
// in lieu of the actual user

namespace ecf::http {

const auto ECF_USER = ecf::environment::fetch(ecf::environment::ECF_USER);
const auto ECF_PASS = ecf::environment::fetch(ecf::environment::ECF_PASS);

bool authenticate(const httplib::Request& request, ClientInvoker* ci) {

#ifdef ECF_OPENSSL
    auto auth_with_token = [&](const std::string& token) {
        if (TokenStorage::instance().verify(token)) {
            if (ECF_USER && ECF_PASS) {
                ci->set_user_name(ECF_USER.value());
                ci->set_password(ECF_PASS.value());
            }
            return true;
        }
        return false;
    };
#endif

    const auto& header = request.headers;

    // Authorization: Basic ..........
    // Authorization: Bearer ..........

    auto auth = header.find("Authorization");

    if (auth != header.end()) {
        // The scheme, then the credentials, separated by spaces; a header without credentials is not authorised
        std::vector<std::string> elems;
        ecf::algorithm::split_at(elems, auth->second, " ");
        if (elems.size() != 2) {
            return false;
        }

        if (elems[0] == "Basic") {
            const auto credentials = BasicAuth::get_credentials(elems[1]);
            if (!credentials) {
                return false;
            }
            ci->set_user_name(credentials->first);
            ci->set_password(credentials->second);
            return true;
        }
        else if (elems[0] == "Bearer") {
#ifndef ECF_OPENSSL
            throw HttpServerException(HttpStatusCode::server_error_internal_server_error,
                                      "Server compiled without SSL support");
#else
            return auth_with_token(elems[1]);
#endif
        }
        return false;
    }

    // No standard authentication header set,
    // try X-API-Key and/or queryparam

    auth = header.find("X-API-Key");

    if (auth != header.end()) {
#ifndef ECF_OPENSSL
        throw HttpServerException(HttpStatusCode::server_error_internal_server_error,
                                  "Server compiled without SSL support");
#else
        return auth_with_token(auth->second);
#endif
    }

    // allow token to be passed as a query parameter
    if (const std::string token = request.get_param_value("key"); token.empty() == false) {
#ifndef ECF_OPENSSL
        throw HttpServerException(HttpStatusCode::server_error_internal_server_error,
                                  "Server compiled without SSL support");
#else
        return auth_with_token(token);
#endif
    }

    return false;
}

std::unique_ptr<ClientInvoker> get_client(const httplib::Request& request) {
    auto ci = std::make_unique<ClientInvoker>();

    if (request.method != "GET" && request.method != "OPTIONS" && request.method != "HEAD" &&
        authenticate(request, ci.get()) == false) {
        throw HttpServerException(HttpStatusCode::client_error_unauthorized, "Unauthorized");
    }
    return ci;
}

std::unique_ptr<ClientInvoker> get_client_for_tasks(const httplib::Request& request, const ojson& payload) {
    auto ci = get_client(request);

    ci->set_child_path(payload.at(ecf::environment::ECF_NAME).get<std::string>());
    ci->set_child_password(payload.at(ecf::environment::ECF_PASS).get<std::string>());
    ci->set_child_pid(json_type_to_string(payload.at(ecf::environment::ECF_RID)));
    ci->set_child_try_no(std::stoi(json_type_to_string(payload.at(ecf::environment::ECF_TRYNO))));
    ci->set_child_timeout(ClientEnvironment::clamp_timeout(
        payload.value(ecf::environment::ECF_TIMEOUT, ClientEnvironment::DEFAULT_TIMEOUT)));
    ci->set_zombie_child_timeout(ClientEnvironment::clamp_timeout(
        payload.value(ecf::environment::ECF_ZOMBIE_TIMEOUT, ClientEnvironment::DEFAULT_ZOMBIE_TIMEOUT)));

    return ci;
}

} // namespace ecf::http
