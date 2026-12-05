// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/user/ReplaceNodeCmd.hpp"

#include <stdexcept>
#include <utility>

#include "ecflow/base/AbstractClientEnv.hpp"
#include "ecflow/base/AbstractServer.hpp"
#include "ecflow/base/AuthenticationDetails.hpp"
#include "ecflow/base/AuthorisationDetails.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/PermissionsChange.hpp"
#include "ecflow/node/Suite.hpp"

using namespace ecf;

ReplaceNodeCmd::ReplaceNodeCmd(const std::string& node_path,
                               bool createNodesAsNeeded,
                               const defs_ptr& client_defs,
                               bool force)
    : createNodesAsNeeded_(createNodesAsNeeded),
      force_(force),
      pathToNode_(node_path) {
    if (!client_defs.get()) {
        throw std::runtime_error("ReplaceNodeCmd::ReplaceNodeCmd: client definition is empty");
    }

    // Client defs has been created in memory.
    // warn about naff expression and unresolved in-limit references to Limit's
    std::string errMsg, warningMsg;
    if (!client_defs->check(errMsg, warningMsg)) {
        throw std::runtime_error(errMsg);
    }

    // Make sure pathToNode exists in the client defs
    node_ptr nodeToReplace = client_defs->findAbsNode(node_path);
    if (!nodeToReplace.get()) {
        throw std::runtime_error(MESSAGE("ReplaceNodeCmd::ReplaceNodeCmd: Cannot replace child since path "
                                         << node_path << ", does not exist in the client definition "));
    }

    client_defs->write_to_string(clientDefs_, PrintStyle::NET);

    // Out put any warning's to standard output
    std::cout << warningMsg;
}

ReplaceNodeCmd::ReplaceNodeCmd(const std::string& node_path,
                               bool createNodesAsNeeded,
                               const std::string& path_to_defs,
                               bool force)
    : createNodesAsNeeded_(createNodesAsNeeded),
      force_(force),
      pathToNode_(node_path),
      path_to_defs_(path_to_defs) {
    // Parse the file and load the defs file into memory.
    std::string errMsg, warningMsg;
    defs_ptr client_defs = Defs::create();
    bool ok              = false;
    if (path_to_defs.find("suite") != std::string::npos && path_to_defs.find("endsuite") != std::string::npos) {
        ok = client_defs->restore_from_string(path_to_defs, errMsg, warningMsg);
    }
    else {
        ok = client_defs->restore(path_to_defs, errMsg, warningMsg);
    }
    if (!ok) {
        throw std::runtime_error(
            MESSAGE("ReplaceNodeCmd::ReplaceNodeCmd: Could not parse file " << path_to_defs << " : " << errMsg));
    }

    // Make sure pathToNode exists in the client defs
    node_ptr nodeToReplace = client_defs->findAbsNode(node_path);
    if (!nodeToReplace.get()) {
        throw std::runtime_error(MESSAGE("ReplaceNodeCmd::ReplaceNodeCmd: Cannot replace child since path "
                                         << node_path << ", does not exist in the client definition " << path_to_defs));
    }

    client_defs->write_to_string(clientDefs_, PrintStyle::NET);

    // Out put any warning's to standard output
    std::cout << warningMsg;
}

bool ReplaceNodeCmd::equals(ClientToServerCmd* rhs) const {
    auto* the_rhs = dynamic_cast<ReplaceNodeCmd*>(rhs);
    if (!the_rhs) {
        return false;
    }
    if (!UserCmd::equals(rhs)) {
        return false;
    }
    if (createNodesAsNeeded_ != the_rhs->createNodesAsNeeded()) {
        return false;
    }
    if (force_ != the_rhs->force()) {
        return false;
    }
    if (pathToNode_ != the_rhs->pathToNode()) {
        return false;
    }
    if (path_to_defs_ != the_rhs->path_to_defs()) {
        return false;
    }
    if (clientDefs_ != the_rhs->the_client_defs()) {
        return false;
    }
    return true;
}

ecf::authentication_t ReplaceNodeCmd::authenticate(AbstractServer& server) const {
    return implementation::do_authenticate(*this, server);
}

ecf::authorisation_t ReplaceNodeCmd::authorise(const ecf::RequestContext& context) const {
    return implementation::do_authorise(*this, context);
}

defs_ptr ReplaceNodeCmd::client_definitions() const {
    if (!parsed_ && !clientDefs_.empty()) {
        std::string errMsg, warningMsg;
        auto defs = Defs::create();
        if (defs->restore_from_string(clientDefs_, errMsg, warningMsg)) {
            parsed_ = defs;
        }
    }
    return parsed_;
}

ReplaceNodeCmd::Target ReplaceNodeCmd::target(const Defs& server, const node_ptr& client_node, bool create) {
    Target result;
    result.existing = server.findAbsNode(client_node->absNodePath());
    result.imported = client_node.get();
    if (result.existing) {
        if (Node* parent = result.existing->parent(); parent) {
            result.parent = server.findAbsNode(parent->absNodePath());
        }
        return result;
    }
    if (create) {
        for (const Node* parent = result.imported->parent(); parent != nullptr; parent = parent->parent()) {
            result.parent = server.findAbsNode(parent->absNodePath());
            if (result.parent) {
                break;
            }
            result.imported = parent;
        }
    }
    return result;
}

STC_Cmd_ptr ReplaceNodeCmd::doHandleRequest(AbstractServer* as) const {
    as->update_stats().replace_++;
    assert(isWrite()); // isWrite used in handleRequest() to control check pointing
    Defs* defs = as->defs().get();

    // Parsed by the authorisation, or here
    std::string errMsg, warningMsg;
    defs_ptr client_defs = std::exchange(parsed_, nullptr);
    if (!client_defs) {
        client_defs = Defs::create();
        if (!client_defs->restore_from_string(clientDefs_, errMsg, warningMsg)) {
            throw std::runtime_error(
                MESSAGE("ReplaceNodeCmd::doHandleRequest : Could not create client defs : " << errMsg));
        }
    }

    // The subject and the attributes brought are validated where the subtree goes, before anything changes
    ecf::PermissionsChange permissions(*defs);
    const auto client_node = client_defs->findAbsNode(pathToNode_);
    if (!client_node) {
        throw std::runtime_error(
            MESSAGE("Cannot replace node since path " << pathToNode_ << " does not exist on the client definition"));
    }
    if (std::string reason; !defs->is_replaceable(pathToNode_, *client_node, reason)) {
        throw std::runtime_error(reason);
    }
    if (const auto where = target(*defs, client_node, createNodesAsNeeded_); where.existing || createNodesAsNeeded_) {
        ecf::check_permissions_entries(*where.imported, as->limits().permissions_entries);
        permissions.validate_transfer(*where.imported, where.parent.get());
    }

    // Zombies only once the replace is accepted
    if (force_) {
        node_ptr node = defs->findAbsNode(pathToNode_);
        as->zombie_ctrl().add_user_zombies(node.get(), CtsApi::replace_arg());
    }

    // If we return a node_ptr then we have changed the data model, and therefore must flag node as changed.
    std::string errorMsg;
    node_ptr client_node_to_add = defs->replaceChild(pathToNode_, client_defs, createNodesAsNeeded_, force_, errorMsg);
    if (!client_node_to_add) {
        throw std::runtime_error(errorMsg);
    }
    permissions.log(identity().username().value() + "@" + hostname());

    // ECFLOW-835, flag node as changed, before check for trigger expressions.
    add_node_for_edit_history(defs, pathToNode_);

    // Although we have change the data model, Check if the trigger expressions are still valid.
    // Note:: trigger AST are not copied. If you use trigger in the test environment
    //        then copying the nodes will copy the trigger reference, which will be out of sync
    std::string warning_msg;
    if (!client_node_to_add->suite()->check(errorMsg, warning_msg)) {
        throw std::runtime_error(errorMsg);
    }

    return doJobSubmission(as);
}

// bool ReplaceNodeCmd::authenticate(AbstractServer* as, STC_Cmd_ptr& cmd) const {
//     return do_authenticate(as, cmd, pathToNode_);
// }

void ReplaceNodeCmd::print(std::string& os) const {
    std::string path_to_client_defs = path_to_defs_;
    if (path_to_client_defs.empty()) {
        path_to_client_defs = "<empty>"; // defs must have been loaded in memory via python api
    }
    user_cmd(os, CtsApi::to_string(CtsApi::replace(pathToNode_, path_to_client_defs, createNodesAsNeeded_, force_)));
}
void ReplaceNodeCmd::print_only(std::string& os) const {
    std::string path_to_client_defs = path_to_defs_;
    if (path_to_client_defs.empty()) {
        path_to_client_defs = "<empty>"; // defs must have been loaded in memory via python api
    }
    os += CtsApi::to_string(CtsApi::replace(pathToNode_, path_to_client_defs, createNodesAsNeeded_, force_));
}

const char* ReplaceNodeCmd::arg() {
    return CtsApi::replace_arg();
}

void ReplaceNodeCmd::addOption(boost::program_options::options_description& desc) const {
    desc.add_options()(ReplaceNodeCmd::arg(), boost::program_options::value<std::vector<std::string>>()->multitoken());
}
void ReplaceNodeCmd::create(Cmd_ptr& cmd,
                            boost::program_options::variables_map& vm,
                            AbstractClientEnv* clientEnv) const {
    auto args = vm[arg()].as<std::vector<std::string>>();

    if (clientEnv->debug()) {
        dumpVecArgs(ReplaceNodeCmd::arg(), args);
    }

    if (args.size() < 2) {
        throw std::runtime_error(MESSAGE(
            "ReplaceNodeCmd: At least two arguments expected, found "
            << args.size() << " Please specify <path-to-Node>  <defs files> parent(optional) force(optional), i.e\n"
            << "--" << arg() << "=/suite/fa/t AdefsFile.def  parent force\n"));
    }

    std::string pathToNode     = args[0];
    std::string pathToDefsFile = args[1];
    bool createNodesAsNeeded   = true; // parent arg
    bool force                 = false;
    if (args.size() == 3 && args[2] == "false") {
        createNodesAsNeeded = false;
    }
    if (args.size() == 4 && args[3] == "force") {
        force = true;
    }

    cmd = std::make_shared<ReplaceNodeCmd>(pathToNode, createNodesAsNeeded, pathToDefsFile, force);
}

std::ostream& operator<<(std::ostream& os, const ReplaceNodeCmd& c) {
    std::string ret;
    c.print(ret);
    os << ret;
    return os;
}

CEREAL_REGISTER_TYPE(ReplaceNodeCmd)
CEREAL_REGISTER_DYNAMIC_INIT(ReplaceNodeCmd)
