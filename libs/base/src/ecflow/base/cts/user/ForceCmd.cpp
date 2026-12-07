// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/user/ForceCmd.hpp"

#include <stdexcept>

#include "ecflow/base/AbstractClientEnv.hpp"
#include "ecflow/base/AbstractServer.hpp"
#include "ecflow/base/AuthenticationDetails.hpp"
#include "ecflow/base/AuthorisationDetails.hpp"
#include "ecflow/base/HelpCatalog.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Extract.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/node/SuiteChanged.hpp"

using namespace ecf;

// ===================================================================================

bool ForceCmd::equals(ClientToServerCmd* rhs) const {
    auto* the_rhs = dynamic_cast<ForceCmd*>(rhs);
    if (!the_rhs) {
        return false;
    }
    if (paths_ != the_rhs->paths()) {
        return false;
    }
    if (stateOrEvent_ != the_rhs->stateOrEvent()) {
        return false;
    }
    if (recursive_ != the_rhs->recursive()) {
        return false;
    }
    if (setRepeatToLastValue_ != the_rhs->setRepeatToLastValue()) {
        return false;
    }
    return UserCmd::equals(rhs);
}

ecf::authentication_t ForceCmd::authenticate(AbstractServer& server) const {
    return implementation::do_authenticate(*this, server);
}

ecf::authorisation_t ForceCmd::authorise(const ecf::RequestContext& context) const {
    return implementation::do_authorise(*this, context);
}

void ForceCmd::print(std::string& os) const {
    user_cmd(os, CtsApi::to_string(CtsApi::force(paths_, stateOrEvent_, recursive_, setRepeatToLastValue_)));
}

std::string ForceCmd::print_short() const {
    std::vector<std::string> paths;
    if (!paths_.empty()) {
        paths.emplace_back(paths_[0]);
    }

    std::string os;
    my_print_only(os, paths);

    if (paths_.size() > 1) {
        os += " : truncated : ";
        os += ecf::convert_to<std::string>(paths_.size() - 1);
        os += " paths *not* shown";
    }
    return os;
}

void ForceCmd::print_only(std::string& os) const {
    my_print_only(os, paths_);
}

void ForceCmd::print(std::string& os, const std::string& path) const {
    std::vector<std::string> paths(1, path);
    my_print(os, paths);
}

void ForceCmd::my_print(std::string& os, const std::vector<std::string>& paths) const {
    user_cmd(os, CtsApi::to_string(CtsApi::force(paths, stateOrEvent_, recursive_, setRepeatToLastValue_)));
}

void ForceCmd::my_print_only(std::string& os, const std::vector<std::string>& paths) const {
    os += CtsApi::to_string(CtsApi::force(paths, stateOrEvent_, recursive_, setRepeatToLastValue_));
}

STC_Cmd_ptr ForceCmd::doHandleRequest(AbstractServer* as) const {
    as->update_stats().force_++;

    assert(isWrite()); // isWrite used in handleRequest() to control check pointing

    bool is_event_state = Event::isValidState(stateOrEvent_);
    bool is_node_state  = NState::isValid(stateOrEvent_);
    if (!is_node_state && !is_event_state) {
        throw std::runtime_error(
            MESSAGE("ForceCmd: failed. Invalid node state or event "
                    << stateOrEvent_ << " expected one of "
                    << "[ unknown | complete | queued | submitted | active | aborted | clear | set ]"));
    }

    use_EditHistoryMgr_ =
        false; // will add edit history ourselves. Quicker than EditHistoryMgr when we have > 200000 paths

    Defs* defs = as->defs().get();
    std::string the_path;
    std::string the_event;
    std::ostringstream ss;
    for (const auto& path : paths_) {

        the_path = path;
        the_event.clear();
        if (is_event_state) {
            Extract::pathAndName(path, the_path, the_event);
            if (the_path.empty() || the_event.empty()) {
                ss << "ForceCmd: When 'set' or 'clear' is specified the path needs to include name of the event "
                      "i.e --force=/path/to_task:event_name set\n";
                continue;
            }
        }

        node_ptr node = defs->findAbsNode(the_path);
        if (!node.get()) {
            ss << "ForceCmd: Could not find node at path " << the_path << "\n";
            continue;
        }

        SuiteChangedPtr changed(node.get()); // Cater for suites in handles
        node->get_flag().set(ecf::Flag::MESSAGE);
        add_edit_history(defs, the_path);

        if (is_node_state) {
            /// We want this to have side effects. i.e bubble up state and re-queue if complete and has repeat's
            /// **** However if state is SET to complete, we want to MISS the next time slot.
            /// **** we need to mark the time dependency as *expired*, otherwise, it will be automatically reset to
            /// QUEUED state
            NState::State new_state = NState::toState(stateOrEvent_);

            // Forcing complete (as a run that completes at once) or queued (to run again) starts a new run of the
            // node, and of the nodes below when recursive: forget any run across midnight
            if (new_state == NState::COMPLETE || new_state == NState::QUEUED) {
                node->reset_midnight_guards(recursive_);
            }

            if (new_state == NState::COMPLETE) {
                node->miss_next_time_slot();
            }

            if (new_state != NState::ACTIVE && new_state != NState::SUBMITTED) {
                as->zombie_ctrl().add_user_zombies(node.get(), CtsApi::forceArg());
            }

            if (recursive_) {
                node->set_state_hierarchically(new_state, true /* force */);
            }
            else {
                node->set_state(new_state, true /* force */);
            }

            // force queued allows a job to re-run preserving job output.
            // However other nodes may reference this nodes events/meters/late in trigger expression, hence
            // reset events,meters and late flag ECFLOW-1617
            if (new_state == NState::QUEUED) {
                node->reset_late_event_meters();
            }
        }
        else {
            // The recursive option is *NOT* applicable to events, hence ignore. According to Axel !!!!
            if (stateOrEvent_ == Event::SET()) {
                if (!node->set_event(the_event)) {
                    ss << "ForceCmd: force set: failed for node(" << node->absNodePath() << ") cannot find event("
                       << the_event << ")\n";
                    continue;
                }
            }
            else if (stateOrEvent_ == Event::CLEAR()) {
                if (!node->clear_event(the_event)) {
                    ss << "ForceCmd: force clear: failed for node(" << node->absNodePath() << ") cannot find event("
                       << the_event << ")\n";
                    continue;
                }
            }
            else {
                throw std::runtime_error("ForceCmd: Invalid parameter");
            }
        }

        if (recursive_ && setRepeatToLastValue_) {
            node->setRepeatToLastValueHierarchically();
        }
    }

    std::string error_msg = ss.str();
    if (!error_msg.empty()) {
        throw std::runtime_error(error_msg);
    }

    /// Change of state, do immediate job generation
    return doJobSubmission(as);
}

// bool ForceCmd::authenticate(AbstractServer* as, STC_Cmd_ptr& cmd) const {
//     return do_authenticate(as, cmd, paths_);
// }

const char* ForceCmd::arg() {
    return CtsApi::forceArg();
}

void ForceCmd::addOption(boost::program_options::options_description& desc) const {
    desc.add_options()(ForceCmd::arg(), boost::program_options::value<std::vector<std::string>>()->multitoken());
}
void ForceCmd::create(Cmd_ptr& cmd, boost::program_options::variables_map& vm, AbstractClientEnv* ac) const {
    auto args = vm[arg()].as<std::vector<std::string>>();

    if (ac->debug()) {
        dumpVecArgs(ForceCmd::arg(), args);
    }

    if (args.size() < 2) {
        throw std::runtime_error(MESSAGE("ForceCmd: At least two arguments expected for Force. Found "
                                         << args.size() << "\n"
                                         << HelpCatalog::description_for("force").value_or(HelpCatalog::not_provided)
                                         << "\n"));
    }

    std::vector<std::string> options, paths;
    split_args_to_options_and_paths(
        args, options, paths, true /*treat_colon_in_path_as_path*/); // relative order is still preserved
    if (paths.empty()) {
        throw std::runtime_error(MESSAGE("ForceCmd: No paths specified. Paths must begin with a leading '/' character\n"
                                         << HelpCatalog::description_for("force").value_or(HelpCatalog::not_provided)
                                         << "\n"));
    }
    if (options.empty()) {
        throw std::runtime_error(
            MESSAGE("ForceCmd: Invalid argument list. Expected of:\n"
                    << "[ unknown | complete | queued | submitted | active | aborted | clear | set]\n"
                    << HelpCatalog::description_for("force").value_or(HelpCatalog::not_provided) << "\n"));
    }

    bool is_valid_state       = false;
    bool is_valid_event_state = false;
    bool setRepeatToLastValue = false;
    bool recursive            = false;
    std::string stateOrEvent;
    size_t options_size = options.size();
    for (size_t i = 0; i < options_size; i++) {
        if (ecf::algorithm::case_insensitive_compare(options[i], "recursive")) {
            recursive = true;
        }
        else if (ecf::algorithm::case_insensitive_compare(options[i], "full")) {
            setRepeatToLastValue = true;
        }
        else if (NState::isValid(options[i])) {
            is_valid_state = true;
            stateOrEvent   = options[i];
        }
        else if (Event::isValidState(options[i])) {
            is_valid_event_state = true;
            stateOrEvent         = options[i];
        }
        else {
            throw std::runtime_error(
                MESSAGE("ForceCmd: Invalid argument \n"
                        << HelpCatalog::description_for("force").value_or(HelpCatalog::not_provided) << "\n"));
        }
    }

    if (!is_valid_state && !is_valid_event_state) {
        throw std::runtime_error(
            MESSAGE("ForceCmd: Invalid node state or event expected one of:\n"
                    << "[ unknown | complete | queued | submitted | active | aborted | clear | set]\n"));
    }

    if (is_valid_event_state) {
        // When set or clear used the path needs to include the name of the event:
        size_t path_size = paths.size();
        for (size_t i = 0; i < path_size; i++) {
            std::string the_event, the_path;
            Extract::pathAndName(paths[i], the_path, the_event);
            if (the_path.empty() || the_event.empty()) {
                throw std::runtime_error(MESSAGE(
                    "ForceCmd: When 'set' or 'clear' is specified the path needs to include name of the event i.e\n"
                    << " --force=/path/to_task:event_name set\n"));
            }
        }
    }
    cmd = std::make_shared<ForceCmd>(paths, stateOrEvent, recursive, setRepeatToLastValue);
}

std::ostream& operator<<(std::ostream& os, const ForceCmd& c) {
    std::string ret;
    c.print(ret);
    os << ret;
    return os;
}

CEREAL_REGISTER_TYPE(ForceCmd)
CEREAL_REGISTER_DYNAMIC_INIT(ForceCmd)
