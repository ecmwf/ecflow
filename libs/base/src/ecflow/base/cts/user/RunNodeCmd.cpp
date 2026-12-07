// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/user/RunNodeCmd.hpp"

#include <stdexcept>

#include "ecflow/base/AbstractClientEnv.hpp"
#include "ecflow/base/AbstractServer.hpp"
#include "ecflow/base/AuthenticationDetails.hpp"
#include "ecflow/base/AuthorisationDetails.hpp"
#include "ecflow/base/HelpCatalog.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/base/stc/PreAllocatedReply.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/SuiteChanged.hpp"

using namespace ecf;

bool RunNodeCmd::equals(ClientToServerCmd* rhs) const {
    auto* the_rhs = dynamic_cast<RunNodeCmd*>(rhs);
    if (!the_rhs) {
        return false;
    }
    if (paths_ != the_rhs->paths()) {
        return false;
    }
    if (force_ != the_rhs->force()) {
        return false;
    }
    return UserCmd::equals(rhs);
}

ecf::authentication_t RunNodeCmd::authenticate(AbstractServer& server) const {
    return implementation::do_authenticate(*this, server);
}

ecf::authorisation_t RunNodeCmd::authorise(const ecf::RequestContext& context) const {
    return implementation::do_authorise(*this, context);
}

void RunNodeCmd::print(std::string& os) const {
    user_cmd(os, CtsApi::to_string(CtsApi::run(paths_, force_)));
}
void RunNodeCmd::print_only(std::string& os) const {
    os += CtsApi::to_string(CtsApi::run(paths_, force_));
}
void RunNodeCmd::print(std::string& os, const std::string& path) const {
    user_cmd(os, CtsApi::to_string(CtsApi::run(std::vector<std::string>(1, path), force_)));
}

STC_Cmd_ptr RunNodeCmd::doHandleRequest(AbstractServer* as) const {
    as->update_stats().run_node_++;
    assert(isWrite()); // isWrite used in handleRequest() to control check pointing

    Defs* defs = as->defs().get();
    std::ostringstream ss;
    size_t vec_size = paths_.size();
    for (size_t i = 0; i < vec_size; i++) {
        node_ptr node = find_node_for_edit_no_throw(defs, paths_[i]);
        if (!node.get()) {
            ss << "RunNodeCmd: Could not find node at path " << paths_[i] << "\n";
            LOG(Log::ERR, "RunNodeCmd: Could not find node at path " << paths_[i]);
            continue;
        }

        if (!node->suite()->begun()) {
            throw std::runtime_error(MESSAGE("RunNodeCmd failed: For " << paths_[i] << ". The suite "
                                                                       << node->suite()->name()
                                                                       << " must be 'begun' first\n"));
        }

        if (node->isSubmittable() && (node->isMirror() || (node->isAlias() && node->parent()->isMirror()))) {
            ss << "RunNodeCmd failed: Cannot run a local job for a mirrored task or its alias " << paths_[i] << "\n";
            continue;
        }

        SuiteChangedPtr changed(node.get());

        // Please note: that if any tasks under theNode are in
        // active or submitted states, then we will have created zombies jobs
        // The GUI: that calls this command should call a separate request
        // the returns the active/submitted tasks first. This can then be
        // presented to the user, who can elect to kill them if required.
        bool createJobs = true;
        if (test_) {
            createJobs = false;
        }

        /// This will *NOT* timeout, unlike server Job generation
        JobsParam jobsParam(as->poll_interval(),
                            createJobs); // default here is to spawn jobs , spawn jobs = true
                                         // At the task level, if create jobs is false, we will not spawn jobs
#ifdef DEBUG_JOB_SUBMISSION
        jobsParam.logDebugMessage(" from RunNodeCmd::doHandleRequest");
#endif

        if (force_) {
            as->zombie_ctrl().add_user_zombies(node.get(), CtsApi::runArg());
        }

        // An explicit run starts a new run of the node and of every task below it: forget any run across midnight.
        // Without force, a task already submitted or active is not run again, and keeps its run across midnight
        node->reset_midnight_guards(true /* include below */, !force_ /* keep runs in flight */);

        // Avoid re-running the task again on the same time slot
        node->miss_next_time_slot();

        if (!node->run(jobsParam, force_)) {
            LOG(Log::ERR, "RunNodeCmd: Failed for " << paths_[i] << " : " << jobsParam.getErrorMsg());
            if (jobsParam.getErrorMsg().find("mirrored task or alias") != std::string::npos) {
                ss << "RunNodeCmd failed for " << paths_[i] << ": " << jobsParam.getErrorMsg();
            }
        }
    }

    std::string error_msg = ss.str();
    if (!error_msg.empty()) {
        throw std::runtime_error(error_msg);
    }

    return PreAllocatedReply::ok_cmd();
}

// bool RunNodeCmd::authenticate(AbstractServer* as, STC_Cmd_ptr& cmd) const {
//     return do_authenticate(as, cmd, paths_);
// }

const char* RunNodeCmd::arg() {
    return CtsApi::runArg();
}

void RunNodeCmd::addOption(boost::program_options::options_description& desc) const {
    desc.add_options()(RunNodeCmd::arg(), boost::program_options::value<std::vector<std::string>>()->multitoken());
}
void RunNodeCmd::create(Cmd_ptr& cmd, boost::program_options::variables_map& vm, AbstractClientEnv* ace) const {
    auto args = vm[RunNodeCmd::arg()].as<std::vector<std::string>>();

    if (ace->debug()) {
        dumpVecArgs(RunNodeCmd::arg(), args);
    }

    std::vector<std::string> options, paths;
    split_args_to_options_and_paths(args, options, paths); // relative order is still preserved
    if (paths.empty()) {
        throw std::runtime_error(
            MESSAGE("RunNodeCmd: No paths specified. Paths must begin with a leading '/' character\n"
                    << HelpCatalog::description_for("run").value_or(HelpCatalog::not_provided) << "\n"));
    }

    bool force = false;
    if (!options.empty()) {
        if (options.size() != 1) {
            throw std::runtime_error(MESSAGE("RunNodeCmd: Invalid arguments. Expected a single optional 'force'\n"
                                             << HelpCatalog::description_for("run").value_or(HelpCatalog::not_provided)
                                             << "\n"));
        }
        if (options[0].find("force") != std::string::npos) {
            force = true;
        }
        else {
            throw std::runtime_error(MESSAGE("RunNodeCmd: Expected force <path(s)>\n"
                                             << HelpCatalog::description_for("run").value_or(HelpCatalog::not_provided)
                                             << "\n"));
        }
    }
    cmd = std::make_shared<RunNodeCmd>(paths, force);
}

std::ostream& operator<<(std::ostream& os, const RunNodeCmd& c) {
    std::string ret;
    c.print(ret);
    os << ret;
    return os;
}

CEREAL_REGISTER_TYPE(RunNodeCmd)
CEREAL_REGISTER_DYNAMIC_INIT(RunNodeCmd)
