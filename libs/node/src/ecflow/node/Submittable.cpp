// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/Submittable.hpp"

#include <algorithm>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include "ecflow/core/Base64.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/Extract.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/FileFailure.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/MaskCredentials.hpp"
#include "ecflow/core/Passwd.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/chrono/Chrono.hpp"
#include "ecflow/node/DefsDelta.hpp"
#include "ecflow/node/EcfFile.hpp"
#include "ecflow/node/JobCreationCtrl.hpp"
#include "ecflow/node/JobsParam.hpp"
#include "ecflow/node/Memento.hpp"
#include "ecflow/node/Persona.hpp"
#include "ecflow/node/System.hpp"

using namespace ecf;

namespace {
constexpr std::string_view command_failure_prefix = "cmd_failure:";

///
/// @brief Masks credentials and keeps a command failure summary on one line.
///
/// @param[in] reason The summary to display.
/// @return The sanitised summary.
///
std::string command_failure_summary(const std::string& reason) {
    auto summary = ecf::mask_credentials(reason);
    ecf::algorithm::replace_all(summary, "\r\n", " ");
    ecf::algorithm::replace_all(summary, "\r", " ");
    ecf::algorithm::replace_all(summary, "\n", " ");
    return summary;
}
} // namespace

// #define DEBUG_TASK_LOCATION 1

/////////////////////////////////////////////////////////////////////////////////////////////////////
// init static
const std::string& Submittable::DUMMY_JOBS_PASSWORD() {
    static const std::string DUMMY_JOBS_PASSWORD = "_DJP_";
    return DUMMY_JOBS_PASSWORD;
}
const std::string& Submittable::FREE_JOBS_PASSWORD() {
    static const std::string FREE_JOBS_PASSWORD = "FREE";
    return FREE_JOBS_PASSWORD;
}
const std::string& Submittable::DUMMY_PROCESS_OR_REMOTE_ID() {
    static const std::string DUMMY_PROCESS_OR_REMOTE_ID = "_RID_";
    return DUMMY_PROCESS_OR_REMOTE_ID;
}

Submittable& Submittable::operator=(const Submittable& rhs) {
    if (this != &rhs) {
        Node::operator=(rhs);
        reset_command_failures();
        paswd_            = rhs.paswd_;
        rid_              = rhs.rid_;
        abr_              = rhs.abr_;
        command_failures_ = rhs.command_failures_;
        tryNo_            = rhs.tryNo_;

        delete sub_gen_variables_;
        sub_gen_variables_ = nullptr;

        state_change_no_ = Ecf::incr_state_change_no();
    }
    return *this;
}

Submittable::~Submittable() {
    delete sub_gen_variables_;
}

bool Submittable::check_defaults() const {
    if (tryNo_ != 0) {
        throw std::runtime_error("Submittable::check_defaults(): tryNo_ != 0");
    }
    if (state_change_no_ != 0) {
        throw std::runtime_error("Submittable::check_defaults(): state_change_no_ != 0");
    }
    if (sub_gen_variables_ != nullptr) {
        throw std::runtime_error("Submittable::check_defaults(): sub_gen_variables_ != nullptr");
    }
    return Node::check_defaults();
}

void Submittable::init(const std::string& the_process_or_remote_id) {
    set_state(NState::ACTIVE);
    set_process_or_remote_id(the_process_or_remote_id);

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::init\n";
#endif
}

void Submittable::complete() {

    //
    // When the node state becomes `complete`, the Aviso background thread is terminated.
    //
    AvisoAttr::finish(avisos());

    set_state(NState::COMPLETE);
    get_flag().clear(ecf::Flag::ZOMBIE);

    /// Should we clear paswd_ & process_id? It can be argued that
    /// we should keep this. In case it is needed. i.e. The job may not really be
    /// complete. However keeping, this means the memory usage will continue to rise
    /// Dependent on number of tasks. This can affect network bandwidth as well.
    /// Hence to reduce network bandwidth we chose to clear the strings
    clear(); // jobs password, process_id, aborted_reason

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::complete()\n";
#endif
}

void Submittable::aborted(const std::string& reason) {

    //
    // When the node state becomes `aborted`, the Aviso background thread is terminated.
    //
    AvisoAttr::finish(avisos());

    // Called during *abnormal* child termination
    // This will bubble the state, and decrement any limits
    set_aborted_only(reason);
}

void Submittable::set_process_or_remote_id(const std::string& id) {
    rid_ = id;
    set_genvar_ecfrid(rid_);
    state_change_no_ = Ecf::incr_state_change_no();

#ifdef DEBUG
    if (tryNo_ == 0 && rid_ != Submittable::DUMMY_PROCESS_OR_REMOTE_ID()) {
        LogToCout logToCout;
        LOG(Log::ERR,
            "Submittable::set_process_or_remote_id: " << absNodePath() << " process_id(" << id
                                                      << ") tryNo == 0, how can this be ???");
    }
#endif

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::set_process_or_remote_id\n";
#endif
}

void Submittable::reset() {
    tryNo_ = 0; // reset try number
    clear();    // jobs password, process_id, aborted_reason
    reset_command_failures();
    Node::reset();
}

void Submittable::begin() {
    /// It is *very* important that we reset the passwords. This allows us to detect zombies.
    tryNo_ = 0; // reset try number
    clear();    // jobs password, process_id, aborted_reason
    reset_command_failures();

    Node::begin(); // see  Notes in: Node::begin() about update_generated_variables()

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::begin()\n";
#endif
}

void Submittable::requeue(Requeue_args& args) {
    /// It is *very* important that we reset the passwords. This allows us to detect zombies.
    tryNo_ = 0; // reset try number
    clear();    // jobs password, process_id, aborted_reason
    reset_command_failures();

    Node::requeue(args);
    update_generated_variables();

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::requeue\n";
#endif
}

bool Submittable::calendarChanged(const ecf::Calendar& c,
                                  Node::Calendar_args& cal_args,
                                  const ecf::LateAttr* inherited_late,
                                  bool holding_parent_day_or_date) {
    (void)Node::calendarChanged(c, cal_args, nullptr, holding_parent_day_or_date);

    // Late flag should ONLY be set on Submittable
    check_for_lateness(c, inherited_late);
    return false;
}

void Submittable::write_state(std::string& ret, bool& added_comment_char) const {
    // *IMPORTANT* we *CANNOT* use ';' character, since is used in the parser, when we have
    //             multiple statement on a single line i.e.
    //                 `task a; task b;`
    if (!paswd_.empty() && paswd_ != Submittable::DUMMY_JOBS_PASSWORD()) {
        add_comment_char(ret, added_comment_char);
        ret += " passwd:";
        ret += paswd_;
    }
    if (!rid_.empty()) {
        add_comment_char(ret, added_comment_char);
        ret += " rid:";
        ret += rid_;
    }
    if (!command_failures_.empty()) {
        std::string encoded;
        ecf::save_as_string(encoded, command_failures_);
        add_comment_char(ret, added_comment_char);
        ret += ' ';
        ret += command_failure_prefix;
        ret += ecf::encode_base64(encoded);
    }

    // The abr_, can contain user generated messages, including \n and ;, hence remove these
    // as they can mess up the parsing on reload.
    if (!abr_.empty()) {
        add_comment_char(ret, added_comment_char);
        std::string the_abort_reason = abr_;
        ecf::algorithm::replace_all(the_abort_reason, "\n", "\\n");
        ecf::algorithm::replace_all(the_abort_reason, ";", " ");
        ret += " abort<:";
        ret += the_abort_reason;
        ret += ">abort";
    }
    if (tryNo_ != 0) {
        add_comment_char(ret, added_comment_char);
        ret += " try:";
        ret += ecf::convert_to<std::string>(tryNo_);
    }
    Node::write_state(ret, added_comment_char);
}

void Submittable::read_state(const std::string& line, const std::vector<std::string>& lineTokens) {
    //  0    1   2
    // task name #
    reset_command_failures();
    bool before_abort_reason = true;
    size_t line_tokens_size  = lineTokens.size();
    for (size_t i = 3; i < line_tokens_size; i++) {
        const std::string& line_token_i = lineTokens[i];
        if (line_token_i.compare(0, 7, "abort<:") == 0) {
            before_abort_reason = false;
        }

        if (before_abort_reason &&
            line_token_i.compare(0, command_failure_prefix.size(), command_failure_prefix) == 0) {
            ecf::restore_from_string(
                ecf::decode_base64(std::string_view(line_token_i).substr(command_failure_prefix.size())),
                command_failures_);
            for (auto& [flag, reason] : command_failures_) {
                if (flag != Flag::JOBCMD_FAILED && flag != Flag::KILLCMD_FAILED && flag != Flag::STATUSCMD_FAILED) {
                    throw std::runtime_error("Invalid command failure flag for task " + name());
                }
                reason = command_failure_summary(reason);
            }
        }
        else if (line_token_i.find("passwd:") != std::string::npos) {
            if (!Extract::split_get_second(line_token_i, paswd_)) {
                throw std::runtime_error("Submittable::read_state failed for jobs password : " + name());
            }
        }
        else if (line_token_i.find("rid:") != std::string::npos) {
            if (!Extract::split_get_second(line_token_i, rid_)) {
                throw std::runtime_error("Submittable::read_state failed for rid : " + name());
            }
        }
        else if (line_token_i.find("try:") != std::string::npos) {
            std::string try_number;
            if (!Extract::split_get_second(line_token_i, try_number)) {
                throw std::runtime_error("Submittable::read_state failed for try number : " + name());
            }
            tryNo_ = Extract::value<int>(try_number, "Submittable::read_state failed for try number");
        }
    }

    // extract aborted reason
    // The line tokens will truncate multiple spaces into a single space chars
    // Hence use the line to extract the abort reason: This will preserve spaces
    size_t first_pos = line.find("abort<:");
    size_t last_pos  = line.find(">abort");
    if (first_pos != std::string::npos) {
        if (last_pos != std::string::npos) {
            abr_ = line.substr(first_pos + 7, (last_pos - first_pos - 7));
        }
        else {
            throw std::runtime_error(
                "Submittable::read_state failed for abort reason. Expected abort reason to on single line;");
        }
    }

    Node::read_state(line, lineTokens);
}

bool Submittable::operator==(const Submittable& rhs) const {
    if (paswd_ != rhs.paswd_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "Submittable::operator==  paswd_(" << paswd_ << ") != rhs.paswd_(" << rhs.paswd_ << ") "
                      << debugNodePath() << "\n";
            std::cout << "Submittable::operator==  state(" << NState::toString(state()) << ")  rhs.state("
                      << NState::toString(rhs.state()) << ") \n";
            // No point dumping out change numbers, since we do not persist them, hence values will always be zero on
            // client side.
        }
#endif
        return false;
    }

    if (rid_ != rhs.rid_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "Submittable::operator==  rid_(" << rid_ << ") != rhs.rid_(" << rhs.rid_ << ") "
                      << debugNodePath() << "\n";
        }
#endif
        return false;
    }

    if (tryNo_ != rhs.tryNo_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "Submittable::operator==  tryNo_(" << tryNo_ << ") != rhs.tryNo_(" << rhs.tryNo_ << ") "
                      << debugNodePath() << "\n";
        }
#endif
        return false;
    }

    if (abr_ != rhs.abr_) {
#ifdef DEBUG
        if (Ecf::debug_equality()) {
            std::cout << "Submittable::operator==  abr_(" << abr_ << ") != rhs.abr_(" << rhs.abr_ << ") "
                      << debugNodePath() << "\n";
        }
#endif
        return false;
    }

    return command_failures_ == rhs.command_failures_ && Node::operator==(rhs);
}

std::string Submittable::tryNo() const {
    try {
        return ecf::convert_to<std::string>(tryNo_);
    }
    catch (const ecf::bad_conversion&) {
    }

    LOG_ASSERT(false, "Submittable::tryNo() corrupt?");
    return std::string{};
}

EcfFile Submittable::locatedEcfFile() const {
    // Look for scripts file(Task->.ecf | Alias->.usr) in the following order
    // o/ ECF_SCRIPT Generated VARIABLE  absolute path, check if files exists
    //    The variable MUST exist, but the file may not
    // o/ ECF_FETCH (user variable)
    //    if this variable exist, we need to flag it,
    //    So that that file is obtained from running the command. (Output of popen)
    // o/ ECF_SCRIPT_CMD (user variable)
    //    if this variable exist, we need to flag it,
    //    So that that file is obtained from running the command. (Output of popen)
    // o/ ECF_FILES (Typically in the definition file, defines a directory) (backward search)
    //    if ECF_FILES_LOOKUP=PRUNE_LEAF (forward_search)
    // o/ ECF_HOME (backward search)
    //    if ECF_FILES_LOOKUP=PRUNE_LEAF (forward_search)
    //    where: backward search is root_path = (ECF_FILES | ECF_HOME) (PRUNE_ROOT)
    //           <root-path>/suite/family/family2/task.ecf
    //           <root-path>/family/family2/task.ecf
    //           <root-path>/family2/task.ecf
    //           <root-path>/task.ecf
    //    where: forward search is root_path = (ECF_FILES | ECF_HOME) (PRUNE_LEAF)
    //           <root-path>/suite/family/family2/task.ecf
    //           <root-path>/suite/family/task.ecf
    //           <root-path>/suite/task.ecf
    //           <root-path>/task.ecf

    std::string reasonEcfFileNotFound;
    bool absence_confirmed     = true;
    bool invalid_root          = false;
    std::string theAbsNodePath = absNodePath();
    std::string ecf_home;
    findParentUserVariableValue(ecf::environment::ECF_HOME, ecf_home);

    /// Update local ECF_SCRIPT variable, ECF_SCRIPT is a generated variable. IT *MUST* exist
    /// Likewise generated variable like TASK and ECF_NAME as they may occur in ECF_FETCH_CMD/ECF_SCRIPT_CMD
    update_static_generated_variables(ecf_home, theAbsNodePath);

    const Variable& genvar_ecfscript = get_genvar_ecfscript();

#ifdef DEBUG_TASK_LOCATION
    std::cout << "Submittable::locatedEcfFile() Submittable " << name() << " searching ECF_SCRIPT = '"
              << genvar_ecfscript.value() << "'\n";
#endif
    if (fs::exists(genvar_ecfscript.value())) {
#ifdef DEBUG_TASK_LOCATION
        std::cout << "Submittable::locatedEcfFile() Submittable " << name() << " ECF_SCRIPT = '"
                  << genvar_ecfscript.value() << "' exists\n";
#endif
        return EcfFile(const_cast<Submittable*>(this), genvar_ecfscript.value(), EcfFile::ECF_SCRIPT);
    }
    else {
        absence_confirmed &= ecf::file_is_absent(genvar_ecfscript.value());
        reasonEcfFileNotFound += "   ECF_SCRIPT(";
        reasonEcfFileNotFound += genvar_ecfscript.value();
        reasonEcfFileNotFound += ") does not exist:\n";
    }

    // Caution: This is not used in operations or research; equally it has not been tested.
    std::string ecf_fetch_cmd;
    findParentVariableValue(ecf::environment::ECF_FETCH, ecf_fetch_cmd);
    if (!ecf_fetch_cmd.empty()) {
#ifdef DEBUG_TASK_LOCATION
        std::cout << "Submittable::locatedEcfFile() Submittable " << name() << " ECF_FETCH = '" << ecf_fetch_cmd
                  << "' variable exists\n";
#endif
        if (variableSubstitution(ecf_fetch_cmd)) {
            return EcfFile(const_cast<Submittable*>(this), ecf_fetch_cmd, EcfFile::ECF_FETCH_CMD);
        }
        else {
            reasonEcfFileNotFound += "   Variable ECF_FETCH(";
            reasonEcfFileNotFound += ecf_fetch_cmd;
            reasonEcfFileNotFound += ") defined, but variable substitution has failed:\n";
            throw std::runtime_error(reasonEcfFileNotFound);
        }
    }
    else {
        reasonEcfFileNotFound += "   Variable ECF_FETCH not defined:\n";
    }

    std::string ecf_script_cmd; // ECFLOW-427
    findParentVariableValue("ECF_SCRIPT_CMD", ecf_script_cmd);
    if (!ecf_script_cmd.empty()) {
#ifdef DEBUG_TASK_LOCATION
        std::cout << "Submittable::locatedEcfFile() Submittable " << name() << " ECF_SCRIPT_CMD = '" << ecf_script_cmd
                  << "' variable exists\n";
#endif
        if (variableSubstitution(ecf_script_cmd)) {
            return EcfFile(const_cast<Submittable*>(this), ecf_script_cmd, EcfFile::ECF_SCRIPT_CMD);
        }
        else {
            reasonEcfFileNotFound += "   Variable ECF_SCRIPT_CMD(";
            reasonEcfFileNotFound += ecf_script_cmd;
            reasonEcfFileNotFound += ") defined, but variable substitution has failed:\n";
            throw std::runtime_error(reasonEcfFileNotFound);
        }
    }
    else {
        reasonEcfFileNotFound += "   Variable ECF_SCRIPT_CMD not defined:\n";
    }

    EcfFile::EcfFileSearchAlgorithm file_search_algo = EcfFile::PRUNE_ROOT;
    std::string ecf_files_lookup;
    if (findParentUserVariableValue("ECF_FILES_LOOKUP", ecf_files_lookup)) {
        if (ecf_files_lookup == "prune_leaf" || ecf_files_lookup == "PRUNE_LEAF") {
            file_search_algo = EcfFile::PRUNE_LEAF;
        }
    }

    std::string ecf_filesDirectory;
    if (findParentUserVariableValue(ecf::environment::ECF_FILES, ecf_filesDirectory)) {
#ifdef DEBUG_TASK_LOCATION
        std::cout << "Submittable::locatedEcfFile() Submittable " << name() << " searching ECF_FILES = '"
                  << ecf_filesDirectory << "' backwards\n";
#endif
        if (!ecf_filesDirectory.empty() && fs::is_directory(ecf_filesDirectory)) {
            // If File::backwardSearch fails it returns an empty string, i.e. failure to locate script (Task/.ecf ||
            // Alias/.usr) file
            std::string searchResult;
            if (file_search_algo == EcfFile::PRUNE_ROOT) {
                searchResult =
                    File::backwardSearch(ecf_filesDirectory, theAbsNodePath, script_extension(), &absence_confirmed);
            }
            else {
                searchResult =
                    File::forwardSearch(ecf_filesDirectory, theAbsNodePath, script_extension(), &absence_confirmed);
            }
            if (searchResult.empty()) {
                reasonEcfFileNotFound += "   Search of directory ECF_FILES(";
                reasonEcfFileNotFound += ecf_filesDirectory;
                reasonEcfFileNotFound += ") failed ";
                if (file_search_algo == EcfFile::PRUNE_ROOT) {
                    reasonEcfFileNotFound += "using prune_root:\n";
                }
                else {
                    reasonEcfFileNotFound += "using prune_leaf:\n";
                }
            }
            else {
                return EcfFile(const_cast<Submittable*>(this), searchResult, EcfFile::ECF_FILES, file_search_algo);
            }
        }
        else {
            // Before failing try again but with variable Substitution. ECFLOW-788
            std::string original_ecf_filesDirectory = ecf_filesDirectory;
            variableSubstitution(ecf_filesDirectory);
            if (!ecf_filesDirectory.empty() && fs::is_directory(ecf_filesDirectory)) {
                // If search fails it returns an empty string, i.e. failure to locate script (Task/.ecf || Alias/.usr)
                // file
                std::string searchResult;
                if (file_search_algo == EcfFile::PRUNE_ROOT) {
                    searchResult = File::backwardSearch(
                        ecf_filesDirectory, theAbsNodePath, script_extension(), &absence_confirmed);
                }
                else {
                    searchResult =
                        File::forwardSearch(ecf_filesDirectory, theAbsNodePath, script_extension(), &absence_confirmed);
                }
                if (searchResult.empty()) {
                    reasonEcfFileNotFound += MESSAGE("   Search of directory ECF_FILES(variable substituted)("
                                                     << ecf_filesDirectory << ") failed:\n");
                }
                else {
                    return EcfFile(const_cast<Submittable*>(this), searchResult, EcfFile::ECF_FILES, file_search_algo);
                }
            }
            else {
                invalid_root = true;
                std::ostringstream ss;
                ss << "   Directory ECF_FILES(" << original_ecf_filesDirectory << ") does not exist:\n";
                if (original_ecf_filesDirectory != ecf_filesDirectory) {
                    ss << "   Directory ECF_FILES(" << ecf_filesDirectory
                       << ") after variable substitution does not exist:\n";
                }
                reasonEcfFileNotFound += ss.str();
            }
        }
    }
    else {
        reasonEcfFileNotFound += "   Variable ECF_FILES not defined:\n";
    }

#ifdef DEBUG_TASK_LOCATION
    std::cout << "Submittable::locatedEcfFile() Submittable " << name() << " searching ECF_HOME = '" << ecf_home
              << "' backwards\n";
#endif
    if (!ecf_home.empty() && fs::is_directory(ecf_home)) {
        // If search fails it returns an empty string, i.e. failure to locate script (Task/.ecf || Alias/.usr) file
        std::string searchResult;
        if (file_search_algo == EcfFile::PRUNE_ROOT) {
            searchResult = File::backwardSearch(ecf_home, theAbsNodePath, script_extension(), &absence_confirmed);
        }
        else {
            searchResult = File::forwardSearch(ecf_home, theAbsNodePath, script_extension(), &absence_confirmed);
        }
        if (searchResult.empty()) {
            reasonEcfFileNotFound += "   Search of directory ECF_HOME(";
            reasonEcfFileNotFound += ecf_home;
            reasonEcfFileNotFound += ") failed ";
            if (file_search_algo == EcfFile::PRUNE_ROOT) {
                reasonEcfFileNotFound += "using prune_root:\n";
            }
            else {
                reasonEcfFileNotFound += "using prune_leaf:\n";
            }
        }
        else {
            return EcfFile(const_cast<Submittable*>(this), searchResult, EcfFile::ECF_HOME, file_search_algo);
        }
    }
    else {
        invalid_root = true;
        reasonEcfFileNotFound += "   Directory ECF_HOME(";
        reasonEcfFileNotFound += ecf_home;
        reasonEcfFileNotFound += ") does not exist:\n";
    }

    // failed to find  .ecf file
    std::string error_msg = "   Script for ";
    error_msg += theAbsNodePath;
    error_msg += " cannot be found:\n";
    error_msg += reasonEcfFileNotFound;
    if (absence_confirmed && !invalid_root) {
        throw ecf::FileHandlingError(error_msg, ecf::ErrorCode::FILE_UNAVAILABLE);
    }
    throw std::runtime_error(error_msg);
}

void Submittable::set_jobs_password(const std::string& p) {
    paswd_           = p;
    state_change_no_ = Ecf::incr_state_change_no();

#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::set_jobs_password\n";
#endif
}

void Submittable::increment_try_no() {
    // EVERY time we SUBMIT a job we must:
    // - generate a password, and hence updated generated variable ECF_PASS
    // - increment the try number
    //   This means we also need to regenerate the variables
    //   since ECF_TRYNO , ECF_JOB, ECF_JOBOUT depend on the try number.
    //   ALSO, ECF_RID is updated with empty string
    // - Clear the process/remote id. These will be reset by the child commands
    // *** This MUST be done before pre-processing as it uses these variables ***
    tryNo_++;
    rid_.clear();
    abr_.clear();
    reset_command_failures();
    paswd_           = Passwd::generate();
    state_change_no_ = Ecf::incr_state_change_no();
    update_generated_variables();
}

void Submittable::clear() {
    abr_.clear();   // reset reason aborted
    paswd_.clear(); // reset password, it will be regenerated before submission
    rid_.clear();   // reset process id
    state_change_no_ = Ecf::incr_state_change_no();
}

bool Submittable::submitJob(JobsParam& jobsParam) {
    if (isMirror() || (isAlias() && parent()->isMirror())) {
        jobsParam.errorMsg() +=
            MESSAGE("Cannot submit a local job for mirrored task or alias " << absNodePath() << "\n");
        return false;
    }
    increment_try_no();

    return submit_job_only(jobsParam);
}

bool Submittable::submit_job_only(JobsParam& jobsParam) {
#ifdef DEBUG_JOB_SUBMISSION
    cerr << "Submittable::submit_job_only for task " << name() << endl;
#endif

    if (state() == NState::ACTIVE || state() == NState::SUBMITTED) {
        jobsParam.errorMsg() += MESSAGE("Submittable::submit_job_only: failed: Submittable "
                                        << absNodePath() << " is already " << NState::toString(state()) << " : ");
        get_flag().set(ecf::Flag::EDIT_FAILED);
        return false;
    }

    // If the task is a dummy task, return true
    std::string theValue;
    if (findParentUserVariableValue(ecf::environment::ECF_DUMMY_TASK, theValue)) {
        return true;
    }

    // state change
    get_flag().clear(ecf::Flag::NO_SCRIPT);
    get_flag().clear(ecf::Flag::EDIT_FAILED);
    clear_command_failure(ecf::Flag::JOBCMD_FAILED);
    clear_command_failure(ecf::Flag::KILLCMD_FAILED);
    clear_command_failure(ecf::Flag::STATUSCMD_FAILED);
    get_flag().clear(ecf::Flag::KILLED);
    get_flag().clear(ecf::Flag::STATUS);
    requeue_labels(); // ECFLOW-195, requeue no longer resets labels on tasks, hence we do it at task run time.

    theValue.clear();
    if (findParentUserVariableValue(ecf::environment::ECF_NO_SCRIPT, theValue)) {
        // The script is based on the ECF_JOB_CMD
        return non_script_based_job_submission(jobsParam);
    }

    return script_based_job_submission(jobsParam);
}

bool Submittable::script_based_job_submission(JobsParam& jobsParam) {
    std::string spawn_failure;
    try {
        // Locate the ecf files corresponding to the task.
        // Assign lifetime of EcfFile to JobsParam.
        // Minimise memory allocation/de-allocation with Job lines, and allow _include file_ caching
        jobsParam.set_ecf_file(locatedEcfFile());

        // Pre-process ecf file (i.e. expand includes, remove comments,manual) and perform
        // variable substitution. This will then form the '.job' files.
        // If the job file already exists it is overridden
        // The job file SHOULD be referenced in ECF_JOB_CMD
        try {
            const std::string& job_size = jobsParam.ecf_file().create_job(jobsParam);

            //... make sure ECF_PASS is set on the task, This is substituted in <head.h> file
            //... and hence must be done before variable substitution in ECF_/JOB file
            //... This is used by client->server authentication
            if (createChildProcess(jobsParam, spawn_failure)) {
                set_state(NState::SUBMITTED, false, job_size);
                return true;
            }
            // Fall through job submission failed.
        }
        catch (std::exception& e) {
            get_flag().set(ecf::Flag::EDIT_FAILED);
            std::string reason = "Submittable::submit_job_only: Job creation failed for task ";
            reason += absNodePath();
            reason += " : \n   ";
            reason += e.what();
            reason += "\n";
            jobsParam.errorMsg() += reason;
            set_aborted_only(reason);
            return false;
        }
    }
    catch (std::exception& e) {
        get_flag().set(ecf::Flag::NO_SCRIPT);
        jobsParam.errorMsg() +=
            MESSAGE("Submittable::submit_job_only: Script location failed for task " << absNodePath() << " :\n"
                                                                                     << e.what() << "\n");
        set_aborted_only(e.what()); // remember jobsParam.errorMsg() is accumulated
        return false;
    }

    get_flag().set(ecf::Flag::JOBCMD_FAILED);
    std::string reason = " Job creation failed for task ";
    reason += absNodePath();
    reason += " could not create child process.";
    // The errors already hold why the command could not run as its Persona: only the abort reason gains it (D30)
    jobsParam.errorMsg() += reason;
    if (!spawn_failure.empty()) {
        reason += " " + spawn_failure;
    }
    set_aborted_only(reason);
    return false;
}

bool Submittable::non_script_based_job_submission(JobsParam& jobsParam) {
    // No script(i.e. .ecf file), hence it is assumed the ECF_JOB_CMD will call:
    //  ECF_PASS=%ECF_PASS%;ECF_PORT=%ECF_PORT%;ECF_HOST=%ECF_HOST%;ECF_NAME=%ECF_NAME%;ECF_TRYNO=%ECF_TRYNO%;
    //  ecflow_client --init %%;
    //     . some user script, or in-line command, should use full path.;
    //     ecflow_client (--meter,--event,--label);
    //  ecflow_client --hcomplete

    std::string spawn_failure;
    if (createChildProcess(jobsParam, spawn_failure)) {
        set_state(NState::SUBMITTED, false, ecf::string_constants::empty);
        return true;
    }

    // Fall through job submission failed.
    get_flag().set(ecf::Flag::JOBCMD_FAILED);
    std::string reason = " Job creation failed for task ";
    reason += absNodePath();
    reason += " could not create child process.";
    // The errors already hold why the command could not run as its Persona: only the abort reason gains it (D30)
    jobsParam.errorMsg() += reason;
    if (!spawn_failure.empty()) {
        reason += " " + spawn_failure;
    }
    set_aborted_only(reason);
    return false;
}

class JobCreationTimer {
public:
    explicit JobCreationTimer(Submittable* sub)
        : sub_(sub) {}

    // Disable copy (and move) semantics
    JobCreationTimer(const JobCreationTimer&)                  = delete;
    const JobCreationTimer& operator=(const JobCreationTimer&) = delete;
    JobCreationTimer(JobCreationTimer&&)                       = delete;
    const JobCreationTimer& operator=(JobCreationTimer&&)      = delete;

    ~JobCreationTimer() {
        if (enabled_) {
            std::cout << " " << sub_->absNodePath();
            if (failed_) {
                std::cout << " (FAILED)\n";
            }
            else {
                auto duration = Calendar::second_clock_time() - start_;
                std::cout << " (" << duration.total_microseconds() << " ms)\n";
            }
        }
    }

    void set_enabled() {
        enabled_ = true;
        start_   = Calendar::second_clock_time();
    }

    void set_failed() { failed_ = true; }

private:
    bool enabled_{false};
    bool failed_{false};
    Submittable* sub_{nullptr};
    ecf::Instant start_{};
};

void Submittable::check_job_creation(job_creation_ctrl_ptr jobCtrl) {
    JobCreationTimer output_tasks_being_checked(this);
    if (jobCtrl->verbose()) {
        output_tasks_being_checked.set_enabled();
    }

    // Typically a valid try number is >=1.
    // Since check_job_creation is only used for testing/python, we will initialise tryNum to -1
    // so that when it is incremented it will be a try_no of zero. *zero is an invalid try_no *
    tryNo_ = -1;

    /// call just before job submission, reset data members, update try_no, and *** generate variable ***
    increment_try_no();

    if (!jobCtrl->dir_for_job_creation().empty()) {
        /// Override ECF_JOB, can be done by either adding a new user variable of same name
        /// or the generated variable. We choose generated, since this is automatically reset.
        /// before a real job submission
        std::string tmpLocationForJob = jobCtrl->dir_for_job_creation();
        tmpLocationForJob += absNodePath();
        tmpLocationForJob += File::JOB_EXTN();
        tmpLocationForJob += "0"; // try number of zero ( i.e. an invalid try number)
        set_genvar_ecfjob(tmpLocationForJob);
    }

    // Before we had a Local JobsParam  here
    // By using the JobsParam on job_creation_ctrl_ptr, we get the effect of USING a cache.
    // EcfFile stored on JobsParam has cache. This cache avoids opening include files more than once.
    // Since we have a Single job_creation_ctrl_ptr, hence single JobsParam, hence single EcfFile
    // the cache is applied for ALL tasks. See ECFLOW-1210
    jobCtrl->jobsParam().clear(); // allow jobsParam to be re-used by clearing
    LOG_ASSERT(!jobCtrl->jobsParam().spawnJobs(), "spawn jobs should be disabled for check job creation");
    LOG_ASSERT(!jobCtrl->jobsParam().createJobs(), "create jobs should be disabled for check job creation");
    if (submit_job_only(jobCtrl->jobsParam())) {
        return;
    }
    output_tasks_being_checked.set_failed();

    std::string errorMsg = jobCtrl->jobsParam().getErrorMsg();
    LOG_ASSERT(!errorMsg.empty(), "failing to submit must raise an error message");

    jobCtrl->error_msg() += errorMsg;
    jobCtrl->push_back_failing_submittable(std::dynamic_pointer_cast<Submittable>(shared_from_this()));
}

bool Submittable::run(JobsParam& jobsParam, bool force) {
    if (isMirror() || (isAlias() && parent()->isMirror())) {
        jobsParam.errorMsg() += MESSAGE("Cannot run a local job for mirrored task or alias " << absNodePath() << "\n");
        return false;
    }
    if (force || ((state() != NState::SUBMITTED) && (state() != NState::ACTIVE))) {

        if (jobsParam.createJobs()) {

            return submitJob(jobsParam);
        }
        else {
            /// This is only for test path. Just return true
            return true;
        }
    }
    jobsParam.errorMsg() +=
        MESSAGE("Submittable::run: Aborted for task " << absNodePath() << " because state is "
                                                      << NState::toString(state()) << " and force not set\n");
    return false;
}

void Submittable::kill(const std::string& zombie_pid) {
    // Supersede the previous command even if validation prevents this request from reaching the launcher.
    ++command_attempts_[System::ECF_KILL_CMD];
    clear_command_failure(ecf::Flag::KILLCMD_FAILED);
    get_flag().clear(ecf::Flag::KILLED);

    std::string ecf_kill_cmd;
    bool given_rid = false; // whether %ECF_RID% is replaced by the given process id
    if (zombie_pid.empty()) {
        if (state() != NState::ACTIVE && state() != NState::SUBMITTED) {
            return;
        }

        // *** Generated variables are *NOT* persisted.                                     ***
        // *** Hence if we have recovered from a check point file, then they will be empty. ***
        // *** i.e. terminate server with active jobs, restart from saved check_pt file
        // *** and then try to kill the active job, will get an exception( see below) since
        // *** Generated variable ECF_RID will be empty.
        if (!sub_gen_variables_) {
            // std::cout << "Generated variables empty, regenerating !!!!!\n";
            update_generated_variables();
        }

        /// If we are in active state, then ECF_RID must have been setup
        /// This is typically used in the KILL CMD, make sure its there
        if (state() == NState::ACTIVE && get_genvar_ecfrid().value().empty()) {
            get_flag().set(ecf::Flag::KILLCMD_FAILED);
            throw std::runtime_error(
                MESSAGE("Submittable::kill: Generated variable ECF_RID is empty for task " << absNodePath()));
        }

        if (!findParentUserVariableValue(ecf::environment::ECF_KILL_CMD, ecf_kill_cmd) || ecf_kill_cmd.empty()) {
            get_flag().set(ecf::Flag::KILLCMD_FAILED);
            throw std::runtime_error(
                MESSAGE("Submittable::kill: ECF_KILL_CMD not defined, for task " << absNodePath() << "\n"));
        }
    }
    else {
        // Use input
        if (!findParentUserVariableValue(ecf::environment::ECF_KILL_CMD, ecf_kill_cmd) || ecf_kill_cmd.empty()) {
            get_flag().set(ecf::Flag::KILLCMD_FAILED);
            throw std::runtime_error(
                MESSAGE("Submittable::kill: ECF_KILL_CMD not defined, for task " << absNodePath() << "\n"));
        }

        // replace %ECF_RID% with the input args
        given_rid = ecf_kill_cmd.find("%ECF_RID%") != std::string::npos;
        ecf::algorithm::replace(ecf_kill_cmd, "%ECF_RID%", zombie_pid);
    }

    // The substitution record is requested whatever the configuration of System: the command is logged only as
    // rendered with its credential variables masked, and that rendering is kept with the process for the records
    // written at its termination; the variables used are logged only when System is configured to log commands
    SubstitutionRecord record;
    if (!variableSubstitution(ecf_kill_cmd, &record)) {
        get_flag().set(ecf::Flag::KILLCMD_FAILED);
        // The command is reported as partially rendered with its credentials masked
        throw std::runtime_error(MESSAGE("Submittable::kill: Variable substitution failed for ECF_KILL_CMD("
                                         << ecf::mask_credentials(record.masked_command) << ") on task "
                                         << absNodePath() << "\n"));
    }

    // Please note: the command is not waited for; with Personas enabled, only its set-up is, within a bound.
    // The output of the command (ECF_KILL_CMD) should be written to %ECF_JOB%.kill, and is accessible via --file.
    // Done as two separate steps, as the kill command does not block the server.
    //   LOG(Log::DBG,"Submittable::kill " << absNodePath() << "  " << ecf_kill_cmd );
    std::string errorMsg;
    if (given_rid) {
        // The process id given replaced %ECF_RID% before the substitution, and is recorded as its value
        record.variables.emplace_back(ecf::environment::ECF_RID, zombie_pid);
    }
    // Run as the effective Persona at this time: of this task or alias, which, for a zombie, is the node held at its
    // path when the kill is spawned (D12, D27)
    const auto persona = ecf::persona::resolve(*this);
    std::string refusal;
    if (!System::instance()->spawn(System::ECF_KILL_CMD,
                                   ecf_kill_cmd,
                                   record.masked_command,
                                   record.variables,
                                   absNodePath(),
                                   errorMsg,
                                   persona ? &persona->persona : nullptr,
                                   &refusal)) {
        set_command_failure(ecf::Flag::KILLCMD_FAILED, refusal);
        throw std::runtime_error(errorMsg);
    }
    get_flag().set(ecf::Flag::KILLED);
}

void Submittable::status() {
    // Jobs::generate will un-block SIGCHLD (by using Signal class)
    // This will allow child process termination to handled by the signal handler in System
    // Note:: Jobs::generate is called every minute *AND* when there is a state change.
    ++command_attempts_[System::ECF_STATUS_CMD];
    clear_command_failure(ecf::Flag::STATUSCMD_FAILED);
    get_flag().clear(ecf::Flag::STATUS);

    // Note: Only is active state do we have a ECF_RID
    if (state() != NState::ACTIVE && state() != NState::SUBMITTED) {
        get_flag().set(ecf::Flag::STATUSCMD_FAILED);
        throw std::runtime_error(MESSAGE("Submittable::status: To use status command on a *single* node("
                                         << absNodePath() << ") it must be active or submitted"));
    }

    // *** Generated variables are *NOT* persisted.                                     ***
    // *** Hence if we have recovered from a check point file, then they will be empty. ***
    // *** i.e. terminate server with active jobs, restart from saved check_pt file
    // *** and then try to kill/status the active job, will get an exception(see below) since
    // *** Generated variable ECF_RID will be empty.
    if (!sub_gen_variables_) {
        // std::cout << "Generated variables empty, regenerating !!!!!\n";
        update_generated_variables();
    }

    /// If we are in active state, then ECF_RID must have been setup
    if (state() == NState::ACTIVE && get_genvar_ecfrid().value().empty()) {
        get_flag().set(ecf::Flag::STATUSCMD_FAILED);
        throw std::runtime_error(
            MESSAGE("Submittable::status: Generated variable ECF_RID is empty for ACTIVE task " << absNodePath()));
    }

    std::string ecf_status_cmd;
    if (!findParentUserVariableValue(ecf::environment::ECF_STATUS_CMD, ecf_status_cmd) || ecf_status_cmd.empty()) {
        get_flag().set(ecf::Flag::STATUSCMD_FAILED);
        throw std::runtime_error(
            MESSAGE("Submittable::status: ECF_STATUS_CMD not defined, for task " << absNodePath() << "\n"));
    }

    // The substitution record is requested whatever the configuration of System: the command is logged only as
    // rendered with its credential variables masked, and that rendering is kept with the process for the records
    // written at its termination; the variables used are logged only when System is configured to log commands
    SubstitutionRecord record;
    if (!variableSubstitution(ecf_status_cmd, &record)) {
        get_flag().set(ecf::Flag::STATUSCMD_FAILED);
        // The command is reported as partially rendered with its credentials masked
        throw std::runtime_error(MESSAGE("Submittable::status: Variable substitution failed for ECF_STATUS_CMD("
                                         << ecf::mask_credentials(record.masked_command) << ") on task "
                                         << absNodePath() << "\n"));
    }

    // Please note: the command is not waited for; with Personas enabled, only its set-up is, within a bound.
    // The output of the command (ECF_STATUS_CMD) should be written to %ECF_JOB%.stat. The child is monitored through
    // SIGCHLD.
    std::string errorMsg;
    // Run as the effective Persona at this time (D12, D27)
    const auto persona = ecf::persona::resolve(*this);
    std::string refusal;
    if (!System::instance()->spawn(System::ECF_STATUS_CMD,
                                   ecf_status_cmd,
                                   record.masked_command,
                                   record.variables,
                                   absNodePath(),
                                   errorMsg,
                                   persona ? &persona->persona : nullptr,
                                   &refusal)) {
        set_command_failure(ecf::Flag::STATUSCMD_FAILED, refusal);
        throw std::runtime_error(errorMsg);
    }

    get_flag().set(ecf::Flag::STATUS);
}

bool Submittable::createChildProcess(JobsParam& jobsParam, std::string& failure) {
    failure.clear();
#ifdef DEBUG_JOB_SUBMISSION
    cout << "Submittable::createChildProcess for task " << name() << endl;
#endif
    std::string ecf_job_cmd;
    findParentUserVariableValue(ecf::environment::ECF_JOB_CMD, ecf_job_cmd);
    if (ecf_job_cmd.empty()) {
        jobsParam.errorMsg() += "Submittable::createChildProcess: Could not find ECF_JOB_CMD : ";
        return false;
    }

    // The substitution record is requested whatever the configuration of System: the command is logged only as
    // rendered with its credential variables masked, and that rendering is kept with the process for the records
    // written at its termination; the variables used are logged only when System is configured to log commands
    SubstitutionRecord record;
    if (!variableSubstitution(ecf_job_cmd, &record)) {
        // The command is reported as partially rendered with its credentials masked
        jobsParam.errorMsg() += "Submittable::createChildProcess: Variable substitution failed for ECF_JOB_CMD(" +
                                ecf::mask_credentials(record.masked_command) + ") :";
        return false;
    }

    // Keep tabs on what was submitted for testing purposes
    jobsParam.push_back_submittable(this);

    if (jobsParam.spawnJobs()) {

        // SPAWN process, attach signal to monitor process. returns true. The job runs as the effective Persona at this
        // time (D12, D27)
        const auto persona = ecf::persona::resolve(*this);
        std::string error;
        if (System::instance()->spawn(System::ECF_JOB_CMD,
                                      ecf_job_cmd,
                                      record.masked_command,
                                      record.variables,
                                      absNodePath(),
                                      error,
                                      persona ? &persona->persona : nullptr)) {
            return true;
        }
        jobsParam.errorMsg() = error; // as System reported it before Personas existed
        if (System::instance()->configuration().personas_enabled) {
            failure = error;
        }
        return false;
    }

    // Test path ONLY
    return true;
}

void Submittable::set_aborted_only(const std::string& reason) {
#ifdef DEBUG_STATE_CHANGE_NO
    std::cout << "Submittable::set_aborted_only\n";
#endif

    // The reason is kept in the definition and the checkpoint, and shown by the clients, hence any credential
    // written literally in it is masked by the fixed rules
    abr_             = ecf::mask_credentials(reason);
    state_change_no_ = Ecf::incr_state_change_no();

    // Do not use "\n" | ';' in abr_, as this can mess up, --migrate output
    // Which would then affect --load.
    ecf::algorithm::replace(abr_, "\n", "");
    ecf::algorithm::replace(abr_, ";", " ");

    // This will set the state and bubble up the most significant state
    set_state(NState::ABORTED);
}

void Submittable::set_command_failure(ecf::Flag::Type flag, const std::string& reason) {
    get_flag().set(flag);
    if (reason.empty()) {
        if (command_failures_.erase(flag)) {
            state_change_no_ = Ecf::incr_state_change_no();
        }
    }
    else {
        command_failures_[flag] = command_failure_summary(reason);
        state_change_no_        = Ecf::incr_state_change_no();
    }
}

const std::string& Submittable::command_failure(ecf::Flag::Type flag) const {
    static const std::string no_failure;
    const auto found = command_failures_.find(flag);
    return get_flag().is_set(flag) && found != command_failures_.end() ? found->second : no_failure;
}

void Submittable::clear_command_failure(ecf::Flag::Type flag) {
    get_flag().clear(flag);
    if (command_failures_.erase(flag)) {
        state_change_no_ = Ecf::incr_state_change_no();
    }
}

void Submittable::reset_command_failures() {
    command_failures_.clear();
    for (auto& attempt : command_attempts_) {
        ++attempt;
    }
}

void Submittable::update_limits() {
    NState::State task_state = state();
    std::set<Limit*> limitSet; // ensure local limit have preference over parent
    if (task_state == NState::COMPLETE) {
        decrementInLimit(limitSet); // will recurse up
    }
    else if (task_state == NState::ABORTED) {
        decrementInLimit(limitSet); // will recurse up
    }
    else if (task_state == NState::SUBMITTED) {
        incrementInLimit(limitSet); // will recurse up
    }
    else if (task_state == NState::ACTIVE) {
        // Only change those LIMITs where in-limit has -s i.e. limit submission
        decrementInLimitForSubmission(limitSet); // will recurse up
    }
    else {
        // UNKNOWN, QUEUED
        // For all other states, this task should NOT be consuming a limit token.
        // During interactive use a Submittable may get re-queued. In case its consuming
        // a limit token, we decrement the limit. If we are NOT consuming
        // a token, it is still *SAFE* to call decrementInLimit
        decrementInLimit(limitSet); // will recurse up
    }
}

// Memento ==========================================================
void Submittable::incremental_changes(DefsDelta& changes, compound_memento_ptr& comp) const {
#ifdef DEBUG_MEMENTO
    std::cout << "Submittable::incremental_changes() " << debugNodePath() << "\n";
#endif

    // Create SubmittableMemento, in case the node state changes, to signal the updated submission parameters
    if (state_change_no_ > changes.client_state_change_no()) {
        if (!comp.get()) {
            comp = std::make_shared<CompoundMemento>(absNodePath());
        }
        comp->add(std::make_shared<SubmittableMemento>(paswd_, rid_, abr_, tryNo_, command_failures_));
    }

    // ** if compound memento has children base class, will add it to DefsDelta
    Node::incremental_changes(changes, comp);
}

void Submittable::set_memento(const SubmittableMemento* memento,
                              std::vector<ecf::Aspect::Type>& aspects,
                              bool aspect_only) {
#ifdef DEBUG_MEMENTO
    std::cout << "Submittable::set_memento(const SubmittableMemento*) " << debugNodePath() << "\n";
#endif

    if (aspect_only) {
        aspects.push_back(ecf::Aspect::SUBMITTABLE);
        return;
    }

    paswd_            = memento->paswd_;
    rid_              = memento->rid_;
    abr_              = memento->abr_;
    tryNo_            = memento->tryNo_;
    command_failures_ = memento->command_failures_;
}

// Generated variables ---------------------------------------------------------------------------------

void Submittable::update_generated_variables() const {
    if (!sub_gen_variables_) {
        sub_gen_variables_ = new SubGenVariables(this);
    }
    sub_gen_variables_->update_generated_variables();
    update_repeat_genvar();
}

void Submittable::update_static_generated_variables(const std::string& ecf_home,
                                                    const std::string& theAbsNodePath) const {
    if (!sub_gen_variables_) {
        sub_gen_variables_ = new SubGenVariables(this);
    }
    sub_gen_variables_->update_static_generated_variables(ecf_home, theAbsNodePath);
}

const Variable& Submittable::findGenVariable(const std::string& name) const {
    // AST can reference generated variables. Currently, integer based values
    // The task names can be integers, other valid option is try_no
    if (!sub_gen_variables_) {
        update_generated_variables();
    }

    const Variable& gen_var = sub_gen_variables_->findGenVariable(name);
    if (!gen_var.empty()) {
        return gen_var;
    }

    return Node::findGenVariable(name);
}

void Submittable::gen_variables(std::vector<Variable>& vec) const {
    if (!sub_gen_variables_) {
        update_generated_variables();
    }

    const auto existing_count = vec.size();
    vec.reserve(existing_count + 10);
    sub_gen_variables_->gen_variables(vec);
    Node::gen_variables(vec);
    if (const auto& persona = generated_persona(); !persona.empty()) {
        const auto named_persona = [&persona](const Variable& variable) { return variable.name() == persona.name(); };
        const auto conflict      = std::find_if(vec.begin() + existing_count, vec.end(), named_persona);
        if (conflict == vec.end()) {
            vec.push_back(persona);
        }
        else {
            // Keep the position of a same-name repeat while giving the selected account priority.
            *conflict = persona;
            vec.erase(std::remove_if(std::next(conflict), vec.end(), named_persona), vec.end());
        }
    }
}

const Variable& Submittable::generated_persona() const {
    if (!sub_gen_variables_) {
        update_generated_variables();
    }
    return sub_gen_variables_->findGenVariable(ecf::environment::ECF_PERSONA);
}

const Variable& Submittable::get_genvar_ecfrid() const {
    if (!sub_gen_variables_) {
        return Variable::EMPTY();
    }
    return sub_gen_variables_->genvar_ecfrid();
}

const Variable& Submittable::get_genvar_ecfscript() const {
    if (!sub_gen_variables_) {
        return Variable::EMPTY();
    }
    return sub_gen_variables_->genvar_ecfscript();
}

void Submittable::set_genvar_ecfjob(const std::string& value) {
    if (!sub_gen_variables_) {
        sub_gen_variables_ = new SubGenVariables(this);
    }
    sub_gen_variables_->set_genvar_ecfjob(value);
}

void Submittable::set_genvar_ecfrid(const std::string& value) {
    if (!sub_gen_variables_) {
        sub_gen_variables_ = new SubGenVariables(this);
    }
    sub_gen_variables_->set_genvar_ecfrid(value);
}

// Generated Variables ================================================================================================
// The false below is used as a dummy argument to call the Variable constructor that does not
// Check the variable names. i.e. we know they are valid
SubGenVariables::SubGenVariables(const Submittable* sub)
    : submittable_(sub),
      genvar_ecfjob_(Variable(ecf::environment::ECF_JOB, "")),
      genvar_ecfjobout_(Variable(ecf::environment::ECF_JOBOUT, "")),
      genvar_ecftryno_(Variable(ecf::environment::ECF_TRYNO, "")),
      genvar_task_(Variable("TASK", "")),
      genvar_dirname_(Variable("ECF_DIRNAME", "")),
      genvar_basename_(Variable("ECF_BASENAME", "")),
      genvar_ecfpass_(Variable(ecf::environment::ECF_PASS, "")),
      genvar_ecfscript_(Variable(ecf::environment::ECF_SCRIPT, "")),
      genvar_ecfname_(Variable(ecf::environment::ECF_NAME, "")),
      genvar_ecfrid_(Variable(ecf::environment::ECF_RID, "")) {
}

void SubGenVariables::update_generated_variables() const {
    // cache strings that are used in many variables
    std::string theAbsNodePath = submittable_->absNodePath();
    std::string ecf_home;
    submittable_->findParentUserVariableValue(ecf::environment::ECF_HOME, ecf_home);
    update_static_generated_variables(ecf_home, theAbsNodePath);
    update_dynamic_generated_variables(ecf_home, theAbsNodePath);
}

void SubGenVariables::update_static_generated_variables(const std::string& ecf_home,
                                                        const std::string& theAbsNodePath) const {
    // cache strings that are used in many variables
    if (submittable_->isAlias() && submittable_->parent()) {
        genvar_task_.set_value(submittable_->parent()->name()); // does *not* modify Variable::state_change_no
    }
    else {
        genvar_task_.set_value(submittable_->name());
    }

    genvar_ecfname_.set_value(theAbsNodePath); // does *not* modify Variable::state_change_no

    genvar_dirname_.set_value(submittable_->dirname());
    genvar_basename_.set_value(submittable_->basename());

    genvar_ecfscript_.value_by_ref().reserve(ecf_home.size() + theAbsNodePath.size() + 4);
    genvar_ecfscript_.value_by_ref() = ecf_home; // does *not* modify Variable::state_change_no
    genvar_ecfscript_.value_by_ref() += theAbsNodePath;
    genvar_ecfscript_.value_by_ref() += submittable_->script_extension();
}

void SubGenVariables::update_dynamic_generated_variables(const std::string& ecf_home,
                                                         const std::string& theAbsNodePath) const {
    // cache strings that are used in many variables
    std::string the_try_no = submittable_->tryNo();

    genvar_ecfrid_.set_value(submittable_->rid_);    // does *not* modify Variable::state_change_no
    genvar_ecftryno_.set_value(the_try_no);          // does *not* modify Variable::state_change_no
    genvar_ecfpass_.set_value(submittable_->paswd_); // does *not* modify Variable::state_change_no

    /// The directory associated with ECF_JOB is automatically created if it does not exist.
    /// This is Done during Job generation. See EcfFile::doCreateJobFile()
    if (genvar_ecfjob_.value_by_ref().capacity() == 0) {
        genvar_ecfjob_.value_by_ref().reserve(ecf_home.size() + theAbsNodePath.size() + File::JOB_EXTN().size() +
                                              the_try_no.size());
    }
    genvar_ecfjob_.value_by_ref() = ecf_home; // does *not* modify Variable::state_change_no
    genvar_ecfjob_.value_by_ref() += theAbsNodePath;
    genvar_ecfjob_.value_by_ref() += File::JOB_EXTN();
    genvar_ecfjob_.value_by_ref() += the_try_no;

    /// If ECF_OUT is specified the user must ensure the directory exists, along with directories
    /// associated with Suites/Families nodes.
    /// Bottom up. Can be expensive when we have thousands of tasks.
    std::string ecf_out;
    submittable_->findParentUserVariableValue(ecf::environment::ECF_OUT, ecf_out);

    if (ecf_out.empty()) {
        genvar_ecfjobout_.value_by_ref().reserve(ecf_home.size() + theAbsNodePath.size() + 1 + the_try_no.size());
        genvar_ecfjobout_.value_by_ref() = ecf_home;
    }
    else {
        // For metabuilder, where we use %ECF_HOME% for ECF_OUT
        char micro = '%';
        if (ecf_out.find(micro) != std::string::npos) {
            NameValueMap user_edit_variables;
            submittable_->variable_substitution(ecf_out, user_edit_variables, micro);
        }
        genvar_ecfjobout_.value_by_ref().reserve(ecf_out.size() + theAbsNodePath.size() + 1 + the_try_no.size());
        genvar_ecfjobout_.value_by_ref() = ecf_out;
    }
    genvar_ecfjobout_.value_by_ref() += theAbsNodePath;
    genvar_ecfjobout_.value_by_ref() += ".";
    genvar_ecfjobout_.value_by_ref() += the_try_no;
}

const Variable& SubGenVariables::findGenVariable(const std::string& name) const {
    if (name == ecf::environment::ECF_PERSONA) {
        return persona_variable();
    }
    if (genvar_ecfjob_.name() == name) {
        return genvar_ecfjob_;
    }
    if (genvar_ecfjobout_.name() == name) {
        return genvar_ecfjobout_;
    }
    if (genvar_ecftryno_.name() == name) {
        return genvar_ecftryno_;
    }
    if (genvar_ecfname_.name() == name) {
        return genvar_ecfname_;
    }
    if (genvar_task_.name() == name) {
        return genvar_task_;
    }
    if (genvar_dirname_.name() == name) {
        return genvar_dirname_;
    }
    if (genvar_basename_.name() == name) {
        return genvar_basename_;
    }
    if (genvar_ecfpass_.name() == name) {
        return genvar_ecfpass_;
    }
    if (genvar_ecfscript_.name() == name) {
        return genvar_ecfscript_;
    }
    if (genvar_ecfrid_.name() == name) {
        return genvar_ecfrid_;
    }
    return Variable::EMPTY();
}

void SubGenVariables::gen_variables(std::vector<Variable>& vec) const {
    vec.push_back(genvar_task_);
    vec.push_back(genvar_dirname_);
    vec.push_back(genvar_basename_);
    vec.push_back(genvar_ecfjob_);
    vec.push_back(genvar_ecfscript_);
    vec.push_back(genvar_ecfjobout_);
    vec.push_back(genvar_ecftryno_);
    vec.push_back(genvar_ecfrid_);
    vec.push_back(genvar_ecfname_);
    vec.push_back(genvar_ecfpass_);
}

const Variable& SubGenVariables::persona_variable() const {
    const auto* defs = Ecf::server() ? nullptr : submittable_->defs();
    const auto* client_default =
        defs && defs->server_state().persona_default() ? &*defs->server_state().persona_default() : nullptr;
    const bool enabled_on_server = System::personas_enabled();
    if (!enabled_on_server && !client_default) {
        return Variable::EMPTY();
    }

    const auto resolved = ecf::persona::resolve(*submittable_);
    const auto* persona = resolved ? &resolved->persona : nullptr;
    const auto* user    = persona ? &persona->user() : client_default;
    if (enabled_on_server) {
        user = System::selected_persona_user(persona);
    }
    if (!user || user->empty()) {
        return Variable::EMPTY();
    }
    if (!genvar_ecfpersona_) {
        genvar_ecfpersona_ = std::make_unique<Variable>(ecf::environment::ECF_PERSONA, *user);
    }
    else {
        genvar_ecfpersona_->set_value(*user);
    }
    return *genvar_ecfpersona_;
}

template <class Archive>
void Submittable::serialize(Archive& ar, std::uint32_t const version) {
    ar(cereal::base_class<Node>(this));

    CEREAL_OPTIONAL_NVP(ar, paswd_, [this]() { return !paswd_.empty(); }); // conditionally save
    CEREAL_OPTIONAL_NVP(ar, rid_, [this]() { return !rid_.empty(); });     // conditionally save
    CEREAL_OPTIONAL_NVP(ar, abr_, [this]() { return !abr_.empty(); });     // conditionally save
    CEREAL_OPTIONAL_NVP(ar, tryNo_, [this]() { return tryNo_ != 0; });     // conditionally save
    CEREAL_OPTIONAL_NVP(ar, command_failures_, [this]() { return !command_failures_.empty(); });
}
CEREAL_TEMPLATE_SPECIALIZE_V(Submittable);
