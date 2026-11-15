// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/user/PersonaCmd.hpp"

#include <array>
#include <iostream>
#include <regex>
#include <stdexcept>
#include <string>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/base/AbstractClientEnv.hpp"
#include "ecflow/base/AbstractServer.hpp"
#include "ecflow/base/AuthenticationDetails.hpp"
#include "ecflow/base/AuthorisationDetails.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/base/stc/PreAllocatedReply.hpp"
#include "ecflow/base/stc/SStringCmd.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/node/Persona.hpp"
#include "ecflow/node/SuiteChanged.hpp"

using namespace ecf;

namespace {

// The first ecFlow version whose server supports the command
constexpr std::array<long, 3> minimum_version{5, 20, 0};

bool needs_user(PersonaCmd::Op op) {
    return op == PersonaCmd::Op::CREATE || op == PersonaCmd::Op::UPDATE;
}

bool is_valid(PersonaCmd::Op op) {
    switch (op) {
        case PersonaCmd::Op::CREATE:
        case PersonaCmd::Op::READ:
        case PersonaCmd::Op::UPDATE:
        case PersonaCmd::Op::REMOVE:
            return true;
    }
    return false;
}

// Checks the arguments of the command; made by the client, and again by the server
void check_arguments(PersonaCmd::Op op, const std::string& path, const std::string& user) {
    if (!is_valid(op)) {
        throw std::runtime_error("PersonaCmd: unknown operation " + std::to_string(static_cast<int>(op)) +
                                 ", expected one of [create | read | update | remove]");
    }
    const std::string name = PersonaCmd::to_string(op);
    if (path.empty() || path.front() != '/') {
        throw std::runtime_error("PersonaCmd: the path must be absolute, but found '" + path + "'");
    }
    if (needs_user(op)) {
        if (user.empty()) {
            throw std::runtime_error("PersonaCmd: '" + name + "' requires a user");
        }
        (void)PersonaAttr::create(user); // throws when the user is not a valid user name
    }
    else if (!user.empty()) {
        throw std::runtime_error("PersonaCmd: '" + name + "' does not take a user, but found '" + user + "'");
    }
}

// Returns the node found at the path, checking that it is a suite, a family or a task
node_ptr find_target(const node_ptr& node, const std::string& path) {
    if (node->isAlias()) {
        throw std::runtime_error(
            "PersonaCmd: the path '" + path +
            "' names an alias, which cannot hold a Persona; an alias uses the Persona of its task");
    }
    return node;
}

std::string user_or_absent(const PersonaAttr* persona) {
    return persona ? persona->user() : std::string(PersonaCmd::absent);
}

} // namespace

PersonaCmd::PersonaCmd(Op op, const std::string& path, const std::string& user)
    : op_(op),
      path_(path),
      user_(user) {
    check_arguments(op_, path_, user_);
}

PersonaCmd PersonaCmd::make_unchecked(Op op, const std::string& path, const std::string& user) {
    PersonaCmd cmd;
    cmd.op_   = op;
    cmd.path_ = path;
    cmd.user_ = user;
    return cmd;
}

const char* PersonaCmd::to_string(Op op) {
    switch (op) {
        case Op::CREATE:
            return "create";
        case Op::READ:
            return "read";
        case Op::UPDATE:
            return "update";
        case Op::REMOVE:
            return "remove";
    }
    return "unknown";
}

std::optional<PersonaCmd::Op> PersonaCmd::to_op(const std::string& name) {
    for (auto op : {Op::CREATE, Op::READ, Op::UPDATE, Op::REMOVE}) {
        if (name == to_string(op)) {
            return op;
        }
    }
    return std::nullopt;
}

const char* PersonaCmd::minimum_server_version() {
    static const std::string version = std::to_string(std::get<0>(minimum_version)) + "." +
                                       std::to_string(std::get<1>(minimum_version)) + "." +
                                       std::to_string(std::get<2>(minimum_version));
    return version.c_str();
}

std::optional<std::string> PersonaCmd::explain_older_server(const std::string& error) {
    // A server that cannot decode a request replies " ->Server:<host>@<port> (<version>) replied with: Invalid
    // argument" (TcpBaseServer::handle_read_error), which ends the error reported by the client, after the text of the
    // request: only a match at the end counts. Each component has 1 to 9 digits, so that its conversion cannot fail.
    static const std::regex decoding_error(
        R"(->Server:\S+ \((\d{1,9})\.(\d{1,9})\.(\d{1,9})(?![0-9])[^)]*\) replied with: Invalid argument\s*$)");
    std::smatch match;
    if (!std::regex_search(error, match, decoding_error)) {
        return std::nullopt;
    }
    return explain_older_server_version(match.str(1) + "." + match.str(2) + "." + match.str(3), error);
}

std::optional<std::string> PersonaCmd::explain_older_server_version(const std::string& version,
                                                                    const std::string& error) {
    // Each component has 1 to 9 digits, so that its conversion cannot fail
    static const std::regex version_format(R"(^\s*(\d{1,9})\.(\d{1,9})\.(\d{1,9})(?![0-9]))");
    std::smatch match;
    if (!std::regex_search(version, match, version_format)) {
        return std::nullopt;
    }
    const std::array<long, 3> server_version{std::stol(match.str(1)), std::stol(match.str(2)), std::stol(match.str(3))};
    if (!(server_version < minimum_version)) {
        return std::nullopt;
    }
    return "Error: the server (" + match.str(1) + "." + match.str(2) + "." + match.str(3) +
           ") does not support the persona command, which requires an ecFlow server " + minimum_server_version() +
           " or later.\n" + error;
}

void PersonaCmd::print(std::string& os) const {
    user_cmd(os, CtsApi::to_string(CtsApi::persona(to_string(op_), path_, user_)));
}

void PersonaCmd::print_only(std::string& os) const {
    os += CtsApi::to_string(CtsApi::persona(to_string(op_), path_, user_));
}

bool PersonaCmd::equals(ClientToServerCmd* rhs) const {
    auto* the_rhs = dynamic_cast<PersonaCmd*>(rhs);
    if (!the_rhs) {
        return false;
    }
    if (op_ != the_rhs->op() || path_ != the_rhs->path() || user_ != the_rhs->user()) {
        return false;
    }
    return UserCmd::equals(rhs);
}

ecf::authentication_t PersonaCmd::authenticate(AbstractServer& server) const {
    return implementation::do_authenticate(*this, server);
}

ecf::authorisation_t PersonaCmd::authorise(const ecf::RequestContext& context) const {
    return implementation::do_authorise(*this, context);
}

const char* PersonaCmd::arg() {
    return CtsApi::personaArg();
}

void PersonaCmd::addOption(boost::program_options::options_description& desc) const {
    desc.add_options()(PersonaCmd::arg(), boost::program_options::value<std::vector<std::string>>()->multitoken());
}

void PersonaCmd::create(Cmd_ptr& cmd, boost::program_options::variables_map& vm, AbstractClientEnv* clientEnv) const {
    auto args = vm.at(arg()).as<std::vector<std::string>>();
    if (clientEnv->debug()) {
        dumpVecArgs(PersonaCmd::arg(), args);
    }

    if (args.empty()) {
        throw std::runtime_error("PersonaCmd: expected an operation, one of [create | read | update | remove]");
    }
    auto op = to_op(args.front());
    if (!op) {
        throw std::runtime_error(
            "PersonaCmd: expected an operation, one of [create | read | update | remove], but found '" + args.front() +
            "'");
    }
    const std::size_t expected = needs_user(*op) ? 3 : 2;
    if (args.size() != expected) {
        throw std::runtime_error(std::string("PersonaCmd: '") + to_string(*op) + "' expects " +
                                 (needs_user(*op) ? "a path and a user" : "a path only") + ", but found " +
                                 std::to_string(args.size() - 1) + " argument(s)");
    }

    cmd = std::make_shared<PersonaCmd>(*op, args.at(1), expected == 3 ? args.at(2) : std::string());
}

STC_Cmd_ptr PersonaCmd::doHandleRequest(AbstractServer* as) const {
    // The command records its own edit history, for an accepted change only: the generic mechanism would record a read
    // or a refused change on the root when another command of the group changes the definitions, and would record
    // nothing for a group holding a task command
    use_EditHistoryMgr_ = false;

    check_arguments(op_, path_, user_); // the request may come from any client

    Defs* defs = as->defs().get();

    if (op_ == Op::READ) {
        node_ptr node  = find_target(find_node(defs, path_), path_);
        auto effective = persona::resolve(*node);
        std::string reply;
        reply += "persona=" + user_or_absent(node->get_persona()) + "\n";
        reply += "effective=" + (effective ? effective->persona.user() : std::string(absent)) + "\n";
        reply += "origin=" + (effective ? effective->origin_path() : std::string(absent));
        // A reply of its own: the preallocated one is shared, and a group holding several reads keeps every reply
        return std::make_shared<SStringCmd>(reply);
    }

    // Every check is made before the change, so that a refusal changes nothing
    node_ptr node = find_target(find_node(defs, path_), path_);
    if (op_ == Op::CREATE && node->get_persona()) {
        throw std::runtime_error("PersonaCmd: the node '" + path_ + "' already has a Persona ('" +
                                 node->get_persona()->user() + "'); use 'update' to change it");
    }
    if ((op_ == Op::UPDATE || op_ == Op::REMOVE) && !node->get_persona()) {
        throw std::runtime_error("PersonaCmd: the node '" + path_ + "' has no Persona to " + to_string(op_));
    }

    SuiteChangedPtr changed(node.get());
    switch (op_) {
        case Op::CREATE:
            node->addPersona(PersonaAttr::create(user_));
            break;
        case Op::UPDATE:
            node->changePersona(PersonaAttr::create(user_));
            break;
        case Op::REMOVE:
            node->deletePersona();
            break;
        case Op::READ: // handled above
            break;
    }
    node->get_flag().set(ecf::Flag::MESSAGE); // as for any edit recorded in the history of a node
    add_edit_history(defs, node->absNodePath());
    return PreAllocatedReply::ok_cmd();
}

std::ostream& operator<<(std::ostream& os, const PersonaCmd& c) {
    std::string ret;
    c.print(ret);
    os << ret;
    return os;
}

CEREAL_REGISTER_TYPE(PersonaCmd)
CEREAL_REGISTER_DYNAMIC_INIT(PersonaCmd)
