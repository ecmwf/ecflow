// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/stc/ErrorCmd.hpp"

#include <iostream>

#include "ecflow/base/ConnectionDiagnosis.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/cts/ClientToServerCmd.hpp"
#include "ecflow/core/Log.hpp"

using namespace ecf;

ErrorCmd::ErrorCmd(const std::string& errorMsg) {
    init(errorMsg);
}

ErrorCmd::ErrorCmd(const std::string& errorMsg, ecf::ErrorCode code) {
    init(errorMsg, code);
}

ErrorCmd::ErrorCmd(const std::string& errorMsg, int code) {
    init(errorMsg, code);
}

void ErrorCmd::init(const std::string& errorMsg, int code) {
    // #ifdef DEBUG
    // std::cout << ErrorCmd::init " << errorMsg << "\n";
    // LogToCout toCoutAsWell;
    // #endif

    LOG_ASSERT(!errorMsg.empty(), "");
    error_msg_ = errorMsg;
    code_      = code;

    // Log the error, Remove any "/n" as the log file will add this automatically
    size_t pos = error_msg_.rfind("\n");
    if (pos != std::string::npos) {
        error_msg_.erase(error_msg_.begin() + pos);
    }
    // A denial is not logged as an error: the server records denials itself, at a bounded rate
    if (code_ != static_cast<int>(ErrorCode::PERMISSION_DENIED)) {
        ecf::log(Log::ERR, error_msg_); // will automatically add end of line
    }
}

std::string ErrorCmd::print() const {
    std::string os;
    os += "cmd:Error [ ";
    os += error_msg_;
    os += " ]";
    return os;
}

bool ErrorCmd::equals(ServerToClientCmd* rhs) const {
    auto* the_rhs = dynamic_cast<ErrorCmd*>(rhs);
    return the_rhs ? (code_ == the_rhs->code_ && ServerToClientCmd::equals(rhs)) : false;
}

bool ErrorCmd::handle_server_response(ServerReply& server_reply, Cmd_ptr cts_cmd, bool debug) const {
    if (debug) {
        std::cout << "  ErrorCmd::handle_server_response " << error_msg_ << "\n";
    }

    std::string ss = failed_request_prefix(*cts_cmd);

    // A recorded transport failure means this reply was manufactured on the client side, after the
    // exchange failed -- the server never replied at all. Reporting it as a server reply, with the
    // raw transport message, is what made a protocol mismatch over SSL read differently from the
    // same mismatch over any other transport.
    if (auto explanation = ecf::explain(server_reply.diagnosis()); !explanation.empty()) {
        ss += explanation;
    }
    else {
        ss += "Server reply: ";
        ss += error_msg_;
        if (server_reply.group_reply()) {
            server_reply.add_group_error(code_, error_msg_);
        }
        else {
            server_reply.set_server_error(code_, error_msg_);
        }
    }
    ss += "\n";
    server_reply.get_error_msg() += ss; // append in-case multiple errors from group cmd without discarding its code
    return false;
}

std::ostream& operator<<(std::ostream& os, const ErrorCmd& c) {
    os << c.print();
    return os;
}
