// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/base/cts/user/CFileCmd.hpp"

#include <sstream>
#include <stdexcept>

#include "ecflow/base/AbstractClientEnv.hpp"
#include "ecflow/base/AbstractServer.hpp"
#include "ecflow/base/AuthenticationDetails.hpp"
#include "ecflow/base/AuthorisationDetails.hpp"
#include "ecflow/base/HelpCatalog.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/base/stc/PreAllocatedReply.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/FileFailure.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/EcfFile.hpp"
#include "ecflow/node/Submittable.hpp"

using namespace ecf;

CFileCmd::CFileCmd(const std::string& pathToNode, const std::string& file_type, const std::string& input_max_lines)
    : pathToNode_(pathToNode),
      max_lines_(File::MAX_LINES()) {
    // std::cout << "CFileCmd::CFileCmd the_max_lines " << the_max_lines << "\n";

    if (file_type == "script") {
        file_ = CFileCmd::ECF;
    }
    else if (file_type == "job") {
        file_ = CFileCmd::JOB;
    }
    else if (file_type == "jobout") {
        file_ = CFileCmd::JOBOUT;
    }
    else if (file_type == "manual") {
        file_ = CFileCmd::MANUAL;
    }
    else if (file_type == "kill") {
        file_ = CFileCmd::KILL;
    }
    else if (file_type == "stat") {
        file_ = CFileCmd::STAT;
    }
    else {
        throw std::runtime_error(MESSAGE("CFileCmd::CFileCmd: Unrecognised file type "
                                         << file_type
                                         << " expected one of [script | job | jobout | manual | kill | stat] \n"));
    }

    if (!input_max_lines.empty()) {
        try {
            // Note: max_lines_ if type size_t, hence we cast to int to check for negative numbers
            auto the_max_lines = ecf::convert_to<int>(input_max_lines);
            if (the_max_lines <= 0) {
                the_max_lines = File::MAX_LINES();
            }
            max_lines_ = the_max_lines;
        }
        catch (const ecf::bad_conversion&) {
            throw std::runtime_error(MESSAGE("CFileCmd::CFileCmd: The third argument("
                                             << input_max_lines << ") must be convertible to an integer\n"));
        }
    }
}

std::vector<CFileCmd::File_t> CFileCmd::fileTypesVec() {
    std::vector<CFileCmd::File_t> vec;
    vec.reserve(5);
    vec.push_back(CFileCmd::ECF);
    vec.push_back(CFileCmd::JOB);
    vec.push_back(CFileCmd::JOBOUT);
    vec.push_back(CFileCmd::MANUAL);
    vec.push_back(CFileCmd::KILL);
    vec.push_back(CFileCmd::STAT);
    return vec;
}

std::string CFileCmd::toString(CFileCmd::File_t ft) {
    switch (ft) {
        case CFileCmd::ECF:
            return "script";
        case CFileCmd::MANUAL:
            return "manual";
        case CFileCmd::JOB:
            return "job";
        case CFileCmd::JOBOUT:
            return "jobout";
        case CFileCmd::KILL:
            return "kill";
        case CFileCmd::STAT:
            return "stat";
        default:
            break;
    }
    return "script";
}

bool CFileCmd::equals(ClientToServerCmd* rhs) const {
    auto* the_rhs = dynamic_cast<CFileCmd*>(rhs);
    if (!the_rhs) {
        return false;
    }
    if (file_ != the_rhs->fileType()) {
        return false;
    }
    if (max_lines_ != the_rhs->max_lines()) {
        return false;
    }
    if (pathToNode_ != the_rhs->pathToNode()) {
        return false;
    }
    return UserCmd::equals(rhs);
}

ecf::authentication_t CFileCmd::authenticate(AbstractServer& server) const {
    return implementation::do_authenticate(*this, server);
}

ecf::authorisation_t CFileCmd::authorise(const ecf::RequestContext& context) const {
    return implementation::do_authorise(*this, context);
}

void CFileCmd::print(std::string& os) const {
    user_cmd(os,
             CtsApi::to_string(CtsApi::file(pathToNode_, toString(file_), ecf::convert_to<std::string>(max_lines_))));
}
void CFileCmd::print_only(std::string& os) const {
    os += CtsApi::to_string(CtsApi::file(pathToNode_, toString(file_), ecf::convert_to<std::string>(max_lines_)));
}

STC_Cmd_ptr CFileCmd::doHandleRequest(AbstractServer* as) const {
    // cout << "CFileCmd::doHandleRequest " << toString(file_) << " =======================================\n";
    switch (file_) {
        case CFileCmd::ECF:
            as->update_stats().file_ecf_++;
            break;
        case CFileCmd::MANUAL:
            as->update_stats().file_manual_++;
            break;
        case CFileCmd::JOB:
            as->update_stats().file_job_++;
            break;
        case CFileCmd::JOBOUT:
            as->update_stats().file_jobout_++;
            break;
        case CFileCmd::KILL:
            as->update_stats().file_cmdout_++;
            break;
        case CFileCmd::STAT:
            as->update_stats().file_cmdout_++;
            break;
    }

    node_ptr node = find_node(as->defs().get(), pathToNode_); // will throw if defs not defined, or node not found

    std::string fileContents;
    Submittable* submittable = node->isSubmittable();
    if (submittable) {

        switch (file_) {
            case CFileCmd::ECF: {
                EcfFile ecf_file = submittable->locatedEcfFile(); // will throw std::runtime_error for errors
                ecf_file.script(fileContents);                    // will throw std::runtime_error for errors
                break;
            }

            case CFileCmd::MANUAL: {
                EcfFile ecf_file = submittable->locatedEcfFile(); // will throw std::runtime_error for errors
                ecf_file.manual(fileContents);                    // will throw std::runtime_error for errors
                break;
            }

            case CFileCmd::JOB: {
                std::string ecf_job_file;
                submittable->findParentVariableValue(ecf::environment::ECF_JOB, ecf_job_file);
                if (!File::open(ecf_job_file, fileContents)) {
                    auto message =
                        MESSAGE("CFileCmd::doHandleRequest: Failed to open the job file('"
                                << ecf_job_file << "') for task " << pathToNode_ << " (" << strerror(errno) << ")");
                    if (ecf::file_is_absent(ecf_job_file)) {
                        throw ecf::FileHandlingError(message, ecf::ErrorCode::FILE_UNAVAILABLE);
                    }
                    throw std::runtime_error(message);
                }
                break;
            }

            case CFileCmd::JOBOUT: {

                // ECF_JOBOUT is either constructed from:
                // - (generated variable) ECF_HOME/ECF_NAME.ECF_TRYNO (common/default)
                // - (generated variable) ECF_OUT/ECF_NAME.ECF_TRYNO  (common, user must create any directories)
                // - (user variable)                                  (if defined try first,user must create any
                // directories) See: Submittable.cpp: SubGenVariables::update_generated_variables()
                //
                // Typically if ECF_OUT is specified, we should only look at that location
                // however SMS also looked at the alternate location (and RD relied on this ECFLOW-177 )

                // First try user variable, if defined this has priority ECFLOW-999
                std::ostringstream ss;
                std::string user_jobout;
                bool all_absent = true;
                if (submittable->findParentUserVariableValue(ecf::environment::ECF_JOBOUT, user_jobout)) {
                    if (File::open(user_jobout, fileContents)) {
                        break;
                    }
                    all_absent &= ecf::file_is_absent(user_jobout);
                    ss << "Failed to open user specified job-out(ECF_JOBOUT='" << user_jobout << "') ";
                }

                const Variable& ecf_jobout_gen_var = submittable->findGenVariable(ecf::environment::ECF_JOBOUT);
                if (!File::open(ecf_jobout_gen_var.value(), fileContents)) {
                    std::string open_error = strerror(errno);
                    all_absent &= ecf::file_is_absent(ecf_jobout_gen_var.value());

                    // If that fails as a backup, look under ECF_HOME/ECF_NAME.ECF_TRYNO,   ECFLOW-177 preserve old SMS
                    // behaviour
                    std::string ecfhome_jobout;
                    submittable->findParentUserVariableValue(ecf::environment::ECF_HOME, ecfhome_jobout);
                    const bool home_root_valid = ecf::valid_file_root(ecfhome_jobout);
                    ecfhome_jobout += submittable->absNodePath();
                    ecfhome_jobout += ".";
                    ecfhome_jobout += submittable->tryNo();

                    if (ecfhome_jobout != ecf_jobout_gen_var.value()) {
                        // Implies ECF_OUT was specified, hence *ALSO* look in ECF_HOME/ECF_NAME.ECF_TRYNO
                        if (!File::open(ecfhome_jobout, fileContents)) {
                            open_error = strerror(errno);
                            all_absent &= ecf::file_is_absent(ecfhome_jobout);
                            ss << "Failed to open the job-out (ECF_JOBOUT=ECF_OUT/ECF_NAME.ECF_TRYNO='"
                               << ecf_jobout_gen_var.value() << "') ";
                            ss << "*AND* (ECF_JOBOUT=ECF_HOME/ECF_NAME.ECF_TRYNO='" << ecfhome_jobout << "')";
                            ss << " for task " << pathToNode_ << " (" << open_error << ")";
                            if (all_absent && home_root_valid) {
                                throw ecf::FileHandlingError(ss.str(), ecf::ErrorCode::FILE_UNAVAILABLE);
                            }
                            throw std::runtime_error(ss.str());
                        }
                    }
                    else {
                        // ECF_OUT *not* specified implies ECF_JOBOUT = ECF_HOME/ECF_NAME.ECF_TRYNO
                        ss << "Failed to open the job-out(ECF_JOBOUT=ECF_HOME/ECF_NAME.ECF_TRYNO='"
                           << ecf_jobout_gen_var.value() << "') ";
                        ss << " for task " << pathToNode_ << " (" << open_error << ")";
                        if (all_absent && home_root_valid) {
                            throw ecf::FileHandlingError(ss.str(), ecf::ErrorCode::FILE_UNAVAILABLE);
                        }
                        throw std::runtime_error(ss.str());
                    }
                }

                break;
            }

            case CFileCmd::KILL: {
                std::string ecf_job_file;
                submittable->findParentVariableValue(ecf::environment::ECF_JOB, ecf_job_file);
                std::string file = ecf_job_file + ".kill";
                if (!File::open(file, fileContents)) {
                    auto message = MESSAGE("CFileCmd::doHandleRequest: Failed to open the kill output file('"
                                           << file << "') for task " << pathToNode_ << " (" << strerror(errno) << ")");
                    if (ecf::file_is_absent(file)) {
                        throw ecf::FileHandlingError(message, ecf::ErrorCode::FILE_UNAVAILABLE);
                    }
                    throw std::runtime_error(message);
                }
                break;
            }

            case CFileCmd::STAT: {
                std::string ecf_job_file;
                submittable->findParentVariableValue(ecf::environment::ECF_JOB, ecf_job_file);
                std::string file = ecf_job_file + ".stat";
                if (!File::open(file, fileContents)) {
                    auto message = MESSAGE("CFileCmd::doHandleRequest: Failed to open the status output file('"
                                           << file << "') for task " << pathToNode_ << " (" << strerror(errno) << ")");
                    if (ecf::file_is_absent(file)) {
                        throw ecf::FileHandlingError(message, ecf::ErrorCode::FILE_UNAVAILABLE);
                    }
                    throw std::runtime_error(message);
                }
                break;
            }

            default:
                assert(false);
                break;
        }
    }
    else {

        if (file_ == CFileCmd::MANUAL) {
            // The only valid option for Suite or Family is Manual

            // First look for .man files in ECF_FILES and then ECF_HOME
            std::string ecf_files;
            node->findParentUserVariableValue(ecf::environment::ECF_FILES, ecf_files);
            const bool invalid_files_root = !ecf_files.empty() && !ecf::valid_file_root(ecf_files);
            bool found_empty_manual       = false;
            bool candidates_absent        = true;
            if (!ecf_files.empty() && fs::is_directory(ecf_files)) {

                std::string manFile =
                    File::backwardSearch(ecf_files, node->absNodePath(), File::MAN_EXTN(), &candidates_absent);
                if (!manFile.empty()) {
                    EcfFile the_file(node.get(), manFile);
                    the_file.manual(
                        fileContents); // pre-process & extract manual: will throw std::runtime_error for errors
                    found_empty_manual = fileContents.empty();
                }
            }

            if (fileContents.empty()) {
                // Try under ECF_HOME
                std::string ecf_home;
                node->findParentUserVariableValue(ecf::environment::ECF_HOME, ecf_home);
                if (!ecf_home.empty() && fs::is_directory(ecf_home)) {

                    std::string manFile =
                        File::backwardSearch(ecf_home, node->absNodePath(), File::MAN_EXTN(), &candidates_absent);
                    EcfFile the_file(node.get(), manFile);
                    if (manFile.empty()) {
                        try {
                            the_file.manual(fileContents); // retain the historical failure text
                        }
                        catch (const std::runtime_error& error) {
                            if (!invalid_files_root && candidates_absent) {
                                if (found_empty_manual) {
                                    throw ecf::EmptyContentError(error.what());
                                }
                                throw ecf::FileHandlingError(error.what(), ecf::ErrorCode::FILE_UNAVAILABLE);
                            }
                            throw;
                        }
                    }
                    else {
                        the_file.manual(fileContents);
                    }
                }
                else {
                    std::string errorMsg = "Failed to find the manual for Suite/Family  ";
                    errorMsg += pathToNode_;
                    errorMsg +=
                        " ECF_HOME directory does not exist and/or ECF_FILES not defined or directory does not exist.";
                    throw std::runtime_error(errorMsg);
                }
            }
        }
        else {
            throw std::runtime_error(MESSAGE("Option " << CFileCmd::toString(file_) << " is only valid for tasks"));
        }
    }

    /// The file could get very large, hence truncate at the start
    if (ecf::algorithm::tail(fileContents, max_lines_)) {
        fileContents += MESSAGE("\n# >>>>>>>> File truncated down to "
                                << max_lines_ << ". Truncated from the end of the file <<<<<<<<<\n");
    }

    return PreAllocatedReply::string_cmd(fileContents);
}

// bool CFileCmd::authenticate(AbstractServer* as, STC_Cmd_ptr& cmd) const {
//     return do_authenticate(as, cmd, pathToNode_);
// }

const char* CFileCmd::arg() {
    return CtsApi::fileArg();
}

void CFileCmd::addOption(boost::program_options::options_description& desc) const {
    desc.add_options()(CFileCmd::arg(), boost::program_options::value<std::vector<std::string>>()->multitoken());
}
void CFileCmd::create(Cmd_ptr& cmd, boost::program_options::variables_map& vm, AbstractClientEnv* ac) const {
    auto args = vm[arg()].as<std::vector<std::string>>();

    if (ac->debug()) {
        dumpVecArgs(CFileCmd::arg(), args);
    }

    if (args.size() < 1) {
        throw std::runtime_error(MESSAGE("CFileCmd: At least one arguments expected for File. Found "
                                         << args.size() << "\n"
                                         << HelpCatalog::description_for("file").value_or(HelpCatalog::not_provided)
                                         << "\n"));
    }

    std::string pathToNode = args[0];

    std::string file_type = "script";
    if (args.size() >= 2) {
        file_type = args[1];
    }

    std::string max_lines;
    if (args.size() == 3) {
        max_lines = args[2];
    }

    cmd = std::make_shared<CFileCmd>(pathToNode, file_type, max_lines);
}

std::ostream& operator<<(std::ostream& os, const CFileCmd& c) {
    std::string ret;
    c.print(ret);
    os << ret;
    return os;
}

CEREAL_REGISTER_TYPE(CFileCmd)
CEREAL_REGISTER_DYNAMIC_INIT(CFileCmd)
