// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/client/ClientInvoker.hpp"

#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "ecflow/base/Client.hpp"
#include "ecflow/base/PermissionDenied.hpp"
#include "ecflow/base/ServerProtocolProbe.hpp"
#include "ecflow/base/cts/task/AbortCmd.hpp"
#include "ecflow/base/cts/task/CompleteCmd.hpp"
#include "ecflow/base/cts/task/CtsWaitCmd.hpp"
#include "ecflow/base/cts/task/EventCmd.hpp"
#include "ecflow/base/cts/task/InitCmd.hpp"
#include "ecflow/base/cts/task/LabelCmd.hpp"
#include "ecflow/base/cts/task/MeterCmd.hpp"
#include "ecflow/base/cts/task/QueueCmd.hpp"
#include "ecflow/base/cts/user/AlterCmd.hpp"
#include "ecflow/base/cts/user/BeginCmd.hpp"
#include "ecflow/base/cts/user/CFileCmd.hpp"
#include "ecflow/base/cts/user/CSyncCmd.hpp"
#include "ecflow/base/cts/user/CheckPtCmd.hpp"
#include "ecflow/base/cts/user/ClientHandleCmd.hpp"
#include "ecflow/base/cts/user/CtsCmd.hpp"
#include "ecflow/base/cts/user/CtsNodeCmd.hpp"
#include "ecflow/base/cts/user/DeleteCmd.hpp"
#include "ecflow/base/cts/user/EditScriptCmd.hpp"
#include "ecflow/base/cts/user/ForceCmd.hpp"
#include "ecflow/base/cts/user/FreeDepCmd.hpp"
#include "ecflow/base/cts/user/GroupCTSCmd.hpp"
#include "ecflow/base/cts/user/LoadDefsCmd.hpp"
#include "ecflow/base/cts/user/LogCmd.hpp"
#include "ecflow/base/cts/user/LogMessageCmd.hpp"
#include "ecflow/base/cts/user/OrderNodeCmd.hpp"
#include "ecflow/base/cts/user/PathsCmd.hpp"
#include "ecflow/base/cts/user/PermissionsCmd.hpp"
#include "ecflow/base/cts/user/PersonaCmd.hpp"
#include "ecflow/base/cts/user/PlugCmd.hpp"
#include "ecflow/base/cts/user/QueryCmd.hpp"
#include "ecflow/base/cts/user/ReplaceNodeCmd.hpp"
#include "ecflow/base/cts/user/RequeueNodeCmd.hpp"
#include "ecflow/base/cts/user/RunNodeCmd.hpp"
#include "ecflow/base/cts/user/ServerVersionCmd.hpp"
#include "ecflow/base/cts/user/UserCmd.hpp"
#include "ecflow/base/cts/user/ZombieCmd.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/ErrorCode.hpp"
#include "ecflow/core/Identity.hpp"
#include "ecflow/core/User.hpp"

#ifdef ECF_OPENSSL
    #include "ecflow/base/SslClient.hpp"
#endif
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/Rtt.hpp"
#include "ecflow/core/CommandLine.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/core/TimeStamp.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/node/Defs.hpp"
#ifdef DEBUG_PERF
    #include "ecflow/core/DebugPerf.hpp"
#endif

#include "ecflow/base/HttpClient.hpp"

#if defined(ADD)
// undefine to avoid conflict with /usr/include/arpa/nameser_compat.h #define ADD ns_uop_add
    #undef ADD
#endif
#if defined(STATUS)
// undefine to avoid conflict with /usr/include/arpa/nameser_compat.h #define STATUS ns_o_status
    #undef STATUS
#endif

using namespace ecf;

namespace ecf {

///
/// @brief Configures the HTTP client's token and reports an explicit file error once per request.
///
/// @param[in] env The client environment.
/// @param[in,out] client The HTTP client to configure.
/// @param[in,out] token_file_error_reported The report state shared by retry attempts; nullptr for a version probe.
///
void cfg(const ClientEnvironment& env, HttpClient& client, bool* token_file_error_reported = nullptr) {

    try {
        auto token = env.get_token(client.url());

        if (env.debug()) {
            std::cerr << "Found token for URL: " << client.url() << ", in tokens file: " << token.source << std::endl;
        }

        if (token.type == "bearer") {
            auto key = token.key;
            client.set_authorisation_bearer(key);
        }
        else if (token.type == "basic") {
            auto username = token.username;
            auto password = token.password;
            client.set_authorisation_basic(username, password);
        }
        else {
            throw std::runtime_error("Unsupported token type: " + token.type);
        }
    }
    catch (const UnavailableToken& e) {
        bool report = env.debug();
        if (e.report_without_debug()) {
            report = token_file_error_reported && !std::exchange(*token_file_error_reported, true);
        }
        if (report) {
            std::cerr << e.what() << std::endl;
        }
    }
}

} // namespace ecf

namespace {

///
/// @brief Converts the most recent reply into a compatible exception without inventing a local error code.
///
/// @param[in] reply Reply containing a formatted diagnostic and optional server classification.
/// @throws ecf::GroupError for grouped child failures.
/// @throws ecf::PermissionDenied for a request denied by the authorisation of the server.
/// @throws ecf::FileHandlingError for recognised file failures.
/// @throws ecf::CodedError for unclassified or unknown server codes.
/// @throws std::runtime_error for failures without a server error code.
///
[[noreturn]] void throw_reply_error(const ServerReply& reply) {
    if (reply.group_reply() && !reply.group_errors().empty()) {
        throw ecf::GroupError(reply.error_msg(), reply.group_errors());
    }
    if (reply.has_error_code()) {
        if (reply.error_code() == static_cast<int>(ecf::ErrorCode::PERMISSION_DENIED)) {
            throw ecf::PermissionDenied(reply.error_msg(), reply.raw_error_message());
        }
        if (reply.error_code() == static_cast<int>(ecf::ErrorCode::FILE_UNAVAILABLE)) {
            throw ecf::FileHandlingError(
                reply.error_msg(), ecf::ErrorCode::FILE_UNAVAILABLE, reply.raw_error_message());
        }
        if (reply.error_code() == static_cast<int>(ecf::ErrorCode::EMPTY_CONTENT)) {
            throw ecf::EmptyContentError(reply.error_msg(), reply.raw_error_message());
        }
        throw ecf::CodedError(reply.error_msg(), reply.error_code(), reply.raw_error_message());
    }
    throw std::runtime_error(reply.error_msg());
}

} // namespace

// ==================================================================================
// class ClientInvoker
ClientInvoker::ClientInvoker()
    : clientEnv_(false),
      retry_connection_period_(RETRY_CONNECTION_PERIOD) {
    if (clientEnv_.debug()) {
        std::cout << TimeStamp::now() << "ClientInvoker::ClientInvoker(): 1=================start=================\n";
    }
}

ClientInvoker::ClientInvoker(const std::string& host_port)
    : clientEnv_(false),
      retry_connection_period_(RETRY_CONNECTION_PERIOD) {
    if (clientEnv_.debug()) {
        std::cout << TimeStamp::now() << "ClientInvoker::ClientInvoker(): 2=================start=================\n";
    }
    set_hostport(host_port);
}

ClientInvoker::ClientInvoker(bool gui, const std::string& host, const std::string& port)
    : clientEnv_(gui, host, port),
      retry_connection_period_(RETRY_CONNECTION_PERIOD) {
    if (clientEnv_.debug()) {
        std::cout << TimeStamp::now() << "ClientInvoker::ClientInvoker(): 3=================start=================\n";
    }
}

ClientInvoker::ClientInvoker(const std::string& host, const std::string& port)
    : clientEnv_(false, host, port),
      retry_connection_period_(RETRY_CONNECTION_PERIOD) {
    if (clientEnv_.debug()) {
        std::cout << TimeStamp::now() << "ClientInvoker::ClientInvoker(): 3=================start=================\n";
    }
}

ClientInvoker::ClientInvoker(const std::string& host, int port)
    : clientEnv_(false, host, ecf::convert_to<std::string>(port)),
      retry_connection_period_(RETRY_CONNECTION_PERIOD) {
    if (clientEnv_.debug()) {
        std::cout << TimeStamp::now() << "ClientInvoker::ClientInvoker(): 4=================start=================\n";
    }
}

#ifdef ECF_OPENSSL
std::string ClientInvoker::get_certificate() const {
    return clientEnv_.openssl().selected_crt();
}
#endif

void ClientInvoker::set_host_port(const std::string& host, const std::string& port) {
    // Allow host and port to be overridden.
    // o Override environment setting
    // o For child commands will override opening of ecf_hosts file
    clientEnv_.set_host_port(host, port);
}

void ClientInvoker::set_hostport(const std::string& host_port) {
    // assume format <host>:<port> || <host>@<port>
    size_t colonPos = host_port.find_first_of(':');
    if (colonPos == std::string::npos) {
        colonPos = host_port.find_first_of('@');
        if (colonPos == std::string::npos) {
            throw std::runtime_error("ClientInvoker::set_host_port: expected <host>:<port> || <host>@<port> in " +
                                     host_port);
        }
    }
    std::string host = host_port.substr(0, colonPos);
    std::string port = host_port.substr(colonPos + 1);
    set_host_port(host, port);
}

const std::string& ClientInvoker::host() const {
    return clientEnv_.host();
}
const std::string& ClientInvoker::port() const {
    return clientEnv_.port();
}

void ClientInvoker::set_user_name(const std::string& user) {
    clientEnv_.set_user_name(user);
    clientEnv_.clear_user_password(); // force re-check of password
}

void ClientInvoker::set_password(const std::string& password) {
    clientEnv_.set_password(password);
}

void ClientInvoker::taskPath(const std::string& s) {
    test_ = true;
    clientEnv_.taskPath(s);
}
void ClientInvoker::set_jobs_password(const std::string& djp) {
    test_ = true;
    clientEnv_.set_jobs_password(djp);
}

void ClientInvoker::setEnv(const std::vector<std::pair<std::string, std::string>>& e) {
    assert(!e.empty());
    test_ = true;
    clientEnv_.setEnv(e); // For test allow env variable to be set on defs
}

void ClientInvoker::testInterface() {
    testInterface_ = true;
    clientEnv_.set_test();
}

const std::string& ClientInvoker::process_or_remote_id() const {
    return clientEnv_.process_or_remote_id();
}

void ClientInvoker::enable_logging(const std::string& log_file_name) {
    Rtt::create(log_file_name);
}

void ClientInvoker::disable_logging() {
    Rtt::destroy();
}

void ClientInvoker::set_connect_timeout(time_duration_t timeout) {
    clientEnv_.set_connect_timeout(timeout);
}

void ClientInvoker::set_connect_timeout(int timeout) {
    set_connect_timeout(std::chrono::seconds{timeout});
}

void ClientInvoker::set_connection_attempts(unsigned int attempts) {
    connection_attempts_ = std::max(1u, attempts);
}

std::optional<Cmd_ptr> ClientInvoker::get_cmd_from_args(const CommandLine& cl) const {
    Cmd_ptr cts_cmd;
    if (get_cmd_from_args(cl, cts_cmd) == 1) {
        return std::nullopt;
    }
    return cts_cmd;
}

bool ClientInvoker::is_not_retrying(const ClientToServerCmd& cmd) const {
    // Connecting to multiple hosts is _NOT_ attempted when:

    // 1/ Testing
    bool is_testing = test_;
    // 2/ Executing Ping command _AND_ HostFile policy is set to "task"
    bool is_ping_cmd = cmd.ping_cmd();
    // 3/ Environment variable ECF_DENIED is set
    bool is_denied = clientEnv_.denied();
    // 4/ Executing any User command _AND_ HostFile policy is set to "task"
    bool is_user_cmd              = !cmd.connect_to_different_servers();
    bool is_host_file_policy_task = clientEnv_.host_file_policy_is_task();

    return is_testing || (is_ping_cmd && is_user_cmd && is_host_file_policy_task) || is_denied ||
           (is_user_cmd && is_host_file_policy_task);
}

int ClientInvoker::get_cmd_from_args(const CommandLine& cl, Cmd_ptr& cts_cmd) const {
    try {
        // read in program option, and construct the client to server commands from them.
        // This will extract host/port from the environment/ args
        // This will throw std::runtime_error for invalid arguments or options
        cts_cmd = args_.parse(cl, &clientEnv_);

        // For --help and --debug, --load defs check_only no command is created
        // When testInterface avoid writing to standard out.
        if (!cts_cmd.get()) {
            if (!testInterface_ && clientEnv_.debug()) {
                std::cout << "args: ";
                for (const auto& token : cl.tokens()) {
                    std::cout << token << " ";
                }
                std::cout << "\n";
            }
        }
        return 0;
    }
    catch (std::exception& e) {
        std::ostringstream ss;
        if (cl.size() == 1) {
            ss << Ecf::CLIENT_NAME() << ": No options specified\n";
            ss << "Usage: " << Ecf::CLIENT_NAME() << " [OPTION]...\n";
            ss << "Try '" << Ecf::CLIENT_NAME() << " --help' for list of options\n";
        }
        else {
            ss << Ecf::CLIENT_NAME() << ": Caught exception whilst parsing arguments:\n" << e.what() << "\n";
            ss << cl << "\n";
        }
        server_reply_.set_error_msg(ss.str());
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
    }
    catch (...) {
        server_reply_.set_error_msg("ClientInvoker: caught exception: Parsing arguments: unknown type!\n");
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
    }
    return 1;
}

void ClientInvoker::explain_older_server(const Cmd_ptr& cts_cmd) const {
    auto is_persona = [](const Cmd_ptr& cmd) { return dynamic_cast<const PersonaCmd*>(cmd.get()) != nullptr; };
    bool concerned  = is_persona(cts_cmd);
    if (auto group = dynamic_cast<const GroupCTSCmd*>(cts_cmd.get()); group) {
        for (const auto& cmd : group->cmdVec()) {
            concerned = concerned || is_persona(cmd);
        }
    }
    if (!concerned) {
        return;
    }

    // Over TCP, a server that cannot decode the request replies with an error holding its version
    if (auto explained = PersonaCmd::explain_older_server(server_reply_.error_msg()); explained) {
        server_reply_.set_error_msg(*explained);
        return;
    }

    // Over HTTP, it closes the connection without a reply: its version is asked in a request of its own, known to
    // every version, which changes nothing; the request that failed is not sent again
    if (!ecf::is_any_variation_of_http(effective_protocol_) ||
        diagnosis_.failure != ecf::ConnectionFailure::ClosedWithoutReply) {
        return;
    }
    // One exchange with the endpoint that failed, into a reply of its own: no retry, no other host, and the reply and
    // the diagnosis of the failed request left as they are
    std::string version;
    try {
        auto version_cmd = std::make_shared<ServerVersionCmd>();
        if (version_cmd->setup_user_authentification(clientEnv_)) {
            ecf::ConnectionDiagnosis version_diagnosis;
            HttpClient version_client(version_cmd,
                                      ecf::scheme_for(effective_protocol_),
                                      diagnosis_.host,
                                      diagnosis_.port,
                                      clientEnv_.connect_timeout(),
                                      &version_diagnosis);
            cfg(clientEnv_, version_client);
            version_client.run();
            ServerReply version_reply;
            version_reply.clear_for_invoke(false); // the version is returned, not printed
            if (version_client.handle_server_response(version_reply, false)) {
                version = version_reply.get_string();
            }
        }
    }
    catch (const std::exception&) {
        // The version stays unknown (for example, refused to the user): the failure is reported as it is
    }
    if (auto explained = PersonaCmd::explain_older_server_version(version, server_reply_.error_msg()); explained) {
        server_reply_.set_error_msg(*explained);
    }
}

int ClientInvoker::invoke(const CommandLine& cl) const {
    server_reply_.clear_error_codes();
    // Enable logging of request, and allow logging of round trip time.
    // RequestLogger must be placed *before* RoundTripRecorder.
    RequestLogger request_logger(this);

    // initialise start_time_ and rtt_,
    RoundTripRecorder round_trip_recorder(this);

    /// If NO_ECF set then abort immediately. returning success. Useful in testing  jobs stand-alone.
    if (clientEnv_.no_ecf()) {
        std::cout << ecf::environment::NO_ECF << "\n";
        return 0;
    } // success

    // Clear error message. For test. Do not keep previous error.
    // i.e. if next test passes when it should not the wrong message is output
    server_reply_.get_error_msg().clear();
    reset_diagnosis(); // the arguments can be refused before anything is sent

    Cmd_ptr cts_cmd;
    if (get_cmd_from_args(cl, cts_cmd) == 1) {
        return 1;
    }
    if (!cts_cmd) {
        return 0; // For --help and --debug, --load defs check_only,  no command is created
    }

    // Under debug, we display round trip time for each request
    request_logger.set_cts_cmd(cts_cmd);

    int res = do_invoke_cmd(cts_cmd);
    if (res == 1) {
        explain_older_server(cts_cmd);
    }

    // A denial is a failure of its own kind
    if (res == 1 && server_reply_.permission_denied()) {
        diagnosis_.failure = ecf::ConnectionFailure::PermissionDenied;
    }

    // Every request converges here, including the paths that give up before a reply is handled.
    // Mirroring the diagnosis onto the reply keeps the two views identical, so that a caller
    // handed only the reply -- the ecFlow UI, for one -- sees the same failure as the invoker.
    server_reply_.set_diagnosis(diagnosis_);

    if (res == 1 && on_error_throw_exception_) {
        throw_reply_error(server_reply_);
    }
    return res;
}

int ClientInvoker::invoke(const std::string& arg) const {
    std::vector<std::string> args = {"ClientInvoker", arg};
    return invoke(args);
}

int ClientInvoker::invoke(const std::vector<std::string>& args) const {
    return invoke(CommandLine(args));
}

int ClientInvoker::invoke(const Cmd_ptr& cts_cmd) const {
    server_reply_.clear_error_codes();
    // assumes clients of Cmd_ptr constructor has caught exceptions

    // Allow request to be logged & allow logging of round trip time, Hence must be placed *before* RoundTripRecorder
    RequestLogger request_logger(this);

    // initialise start_time_ and rtt_,
    RoundTripRecorder round_trip_recorder(this);

    // allow display of round trip time for each request
    request_logger.set_cts_cmd(cts_cmd);

    int res = do_invoke_cmd(cts_cmd);
    if (res == 1) {
        explain_older_server(cts_cmd);
    }

    // A denial is a failure of its own kind
    if (res == 1 && server_reply_.permission_denied()) {
        diagnosis_.failure = ecf::ConnectionFailure::PermissionDenied;
    }

    // Every request converges here, including the paths that give up before a reply is handled.
    // Mirroring the diagnosis onto the reply keeps the two views identical, so that a caller
    // handed only the reply -- the ecFlow UI, for one -- sees the same failure as the invoker.
    server_reply_.set_diagnosis(diagnosis_);

    if (res == 1 && on_error_throw_exception_) {
        throw_reply_error(server_reply_);
    }
    return res;
}

std::string ClientInvoker::failure_message(const Cmd_ptr& cts_cmd, const std::exception& e) const {
    // The structured explanation is preferred over the raw transport message, which names internal
    // functions and does not say what the user is expected to do about the failure.
    std::string message = cts_cmd ? failed_request_prefix(*cts_cmd) : std::string{};
    if (auto explanation = ecf::explain(diagnosis_); !explanation.empty()) {
        message += explanation;
    }
    else {
        message += e.what();
    }
    return message;
}

int ClientInvoker::do_invoke_cmd(Cmd_ptr cts_cmd) const {
#ifdef DEBUG_PERF
    ecf::ScopedDurationTimer timer("  ClientInvoker::do_invoke_cmd");
#endif

    if (clientEnv_.debug()) {
        std::cout << "\n"
                  << TimeStamp::now() << "ClientInvoker::do_invoke_cmd : on_error_throw_exception_("
                  << on_error_throw_exception_ << ")" << std::endl;
    }
    if (clientEnv_.no_ecf()) {
        std::cout << ecf::environment::NO_ECF << "\n";
        return 0;
    } // success If NO_ECF set then abort immediately. returning success. Useful in testing  jobs stand-alone.
    if (testInterface_) {
        return 0; // The testInterface_ flag allows testing of client interface, parsing of args, without needing to
                  // contact server
    }
    assert(!clientEnv_.host().empty()); // make sure host is NOT empty.

    // The user name of a request follows the user name model; an invalid name is refused before anything is
    // sent. The name is the one given (ECF_USER, --user, set_user_name()), else the login name
    if (dynamic_cast<const UserCmd*>(cts_cmd.get()) != nullptr) {
        const auto& given = clientEnv_.get_user_name();
        const auto name   = given.empty() ? ecf::get_login_name() : given;
        if (std::string error; !ecf::is_valid_user_name(name, error)) {
            // The outcome of a previous request does not carry over to this one, which is never sent
            server_reply_.clear_for_invoke(cli());
            reset_diagnosis();
            server_reply_.set_error_msg(failed_request_prefix(*cts_cmd) + "invalid " + error);
            return 1;
        }
    }

    // Add support for AUTO sync(using the group command), used by GUI and python *ONLY*
    // only add to group those commands that actually update the defs
    if (auto_sync_ && !cli() && cts_cmd->cmd_updates_defs() && !cts_cmd->group_cmd()) {

        std::shared_ptr<GroupCTSCmd> grp_cmd = std::make_shared<GroupCTSCmd>(cts_cmd);
        defs_ptr defs                        = server_reply_.client_defs();

        if (defs.get()) {
            grp_cmd->addChild(std::make_shared<CSyncCmd>(
                CSyncCmd::SYNC, server_reply_.client_handle(), defs->state_change_no(), defs->modify_change_no()));
        }
        else {
            grp_cmd->addChild(std::make_shared<CSyncCmd>(server_reply_.client_handle()));
        }

        cts_cmd = grp_cmd;
    }

    /// retry_connection_period_ specifies the time to wait, before retrying to connect to server.
    /// Added to get round glitches in the network.
    /// However for ping() always default to 1 second. This avoids 10 second wait in release mode.
    /// We do this both for the CLI(command level interface) and python api
    auto retry_connection_period = retry_connection_period_;
    if (cts_cmd->ping_cmd()) {
        retry_connection_period = std::chrono::seconds(1);
    }

    try {
        /// report this message at least once. So client has a clue what is going on
        bool report_block_client_on_home_server  = false;
        bool report_block_client_server_halted   = false;
        bool report_block_client_zombie_detected = false;
        bool token_file_error_reported           = false;
        // We do not want to loop over the sms host list indefinitely hence we use a timer.
        // The timeout period is supplied via ClientEnvironment
        bool never_polled = true; // do not wait for the first host only subsequent ones

        while (true) {
            // for each host try connecting several times. To compensate for network glitches.
            int no_of_tries = connection_attempts_;
            while (no_of_tries > 0) {
                try {
                    /// *** Each call to io_context::run(); is a *REQUEST* to the server ***
                    /// *** Hence we *MUST* clear the server_reply before each call *******
                    /// *** Found during zombie test. i.e when blocking, we were responding to previous, reply, since
                    /// server_reply was not being reset *Note* server_reply_.client_handle_ is kept until the next call
                    /// to register a new client_handle The client invoker can be used multiple times, hence keep value
                    /// of defs, and client handle in server reply However this is only done, if we are not using the
                    /// Command Level Interface(cli)
                    server_reply_.clear_for_invoke(cli());
                    diagnosis_.clear();

                    bool authenticated = false;
                    try {
                        authenticated = cts_cmd->setup_user_authentification(clientEnv_);
                    }
                    catch (std::exception& e) {
                        // A password file that cannot be read or parsed is not a connection error: no retry, and no
                        // other host, can succeed
                        server_reply_.set_error_msg(e.what());
                        return 1;
                    }
                    if (!authenticated) {
                        server_reply_.set_error_msg("Invalid custom user(ECF_USER || --user <user>) or authentication "
                                                    "failed for ECF_CUSTOM_PASSWD | ECF_PASSWD");
                        return 1;
                    }

                    if (clientEnv_.debug()) {
                        std::cout << TimeStamp::now() << "ClientInvoker: >>> " << cts_cmd->print_short();
                        std::cout << " on " << client_env_host_port() << " : retry_connection_period("
                                  << retry_connection_period.count() << "ms) no_of_tries(" << no_of_tries
                                  << ") cmd_connect_timeout(" << cts_cmd->timeout().count()
                                  << "ms) ECF_CONNECT_TIMEOUT(" << clientEnv_.connect_timeout().count() << "ms)"
#ifdef ECF_OPENSSL
                                  << " SSL(" << clientEnv_.ssl()
#endif
                                  << ")<<<" << std::endl;
                    }

                    boost::asio::io_context io;
#ifdef ECF_OPENSSL

                    if (clientEnv_.ssl()) {

                        if (clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker: >>> Using TCP/IP client (with SSL) <<<"
                                      << std::endl;
                        }

                        clientEnv_.openssl().init_for_client();

                        effective_protocol_ = ecf::Protocol::Ssl;

                        SslClient theClient(io,
                                            clientEnv_.openssl().context(),
                                            cts_cmd,
                                            clientEnv_.host(),
                                            clientEnv_.port(),
                                            clientEnv_.connect_timeout(),
                                            &diagnosis_);
                        {
    #ifdef DEBUG_PERF
                            ecf::ScopedDurationTimer my_timer("   io.run()");
    #endif
                            io.run();
                        }
                        if (clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker: >>> After: io_context::run() <<<"
                                      << std::endl;
                        }

                        /// Let see how the server responded if at all.
                        try {
                            /// will return false if further action required
                            if (theClient.handle_server_response(server_reply_, clientEnv_.debug())) {
                                // The normal response.  RoundTripRecorder will record in rtt_
                                return 0; // the normal exit path
                            }
                        }
                        catch (std::exception& e) {
                            server_reply_.set_error_msg(failure_message(cts_cmd, e));
                            return 1;
                        }
                    }
                    else {
#endif
                        if (ecf::is_any_variation_of_http(clientEnv_.protocol())) {
                            if (clientEnv_.debug()) {
                                std::cout << TimeStamp::now() << "ClientInvoker: >>> Using HTTP client <<<"
                                          << std::endl;
                            }

                            effective_protocol_ = clientEnv_.protocol();

                            const std::string scheme = ecf::scheme_for(clientEnv_.protocol());
                            HttpClient theClient(cts_cmd,
                                                 scheme,
                                                 clientEnv_.host(),
                                                 clientEnv_.port(),
                                                 clientEnv_.connect_timeout(),
                                                 &diagnosis_);
                            try {
                                cfg(clientEnv_, theClient, &token_file_error_reported);
                            }
                            catch (UnavailableToken& e) {
                                server_reply_.set_error_msg(e.what());
                                return 1;
                            }

                            theClient.run();

                            if (clientEnv_.debug()) {
                                std::cout << TimeStamp::now() << "ClientInvoker: >>> After: io_service.run() <<<"
                                          << std::endl;
                            }

                            /// Let see how the server responded if at all.
                            try {
                                /// will return false if further action required
                                if (theClient.handle_server_response(server_reply_, clientEnv_.debug())) {
                                    // The normal response.  RoundTriprecorder will record in rtt_
                                    return 0; // the normal exit path
                                }
                            }
                            catch (std::exception& e) {
                                server_reply_.set_error_msg(failure_message(cts_cmd, e));
                                return 1;
                            }
                        }
                        else {
                            if (clientEnv_.debug()) {
                                std::cout << TimeStamp::now()
                                          << "ClientInvoker: >>> Using TCP/IP client (without SSL) <<<" << std::endl;
                            }

                            effective_protocol_ = ecf::Protocol::Plain;

                            Client theClient(io,
                                             cts_cmd,
                                             clientEnv_.host(),
                                             clientEnv_.port(),
                                             clientEnv_.connect_timeout(),
                                             &diagnosis_);

                            {
#ifdef DEBUG_PERF
                                ecf::ScopedDurationTimer my_timer("   io.run()");
#endif
                                io.run();
                            }

                            if (clientEnv_.debug()) {
                                std::cout << TimeStamp::now() << "ClientInvoker: >>> After: io_context::run() <<<"
                                          << std::endl;
                            }

                            /// Let see how the server responded if at all.
                            try {
                                /// will return false if further action required
                                if (theClient.handle_server_response(server_reply_, clientEnv_.debug())) {
                                    // The normal response.  RoundTripRecorder will record in rtt_
                                    return 0; // the normal exit path
                                }
                            }
                            catch (std::exception& e) {
                                server_reply_.set_error_msg(failure_message(cts_cmd, e));
                                return 1;
                            }
                        }
#ifdef ECF_OPENSSL
                    }
#endif

                    if (server_reply_.block_client_on_home_server()) {
                        // Valid reply from server, typically waiting on an expression
                        // Ok _Block_ on _current_ server, and continue waiting, until server reply is ok
                        if (!report_block_client_on_home_server || clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker: " << cts_cmd->print_short() << " : "
                                      << client_env_host_port() << " : WAITING on home server, continue waiting\n";
                            report_block_client_on_home_server = true;
                        }
                        no_of_tries++;
                    }
                    else if (server_reply_.block_client_server_halted()) {
                        // Valid reply from server.
                        // fall through try again, then try other hosts
                        if (!report_block_client_server_halted || clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker: " << cts_cmd->print_short() << " : "
                                      << client_env_host_port() << " : blocking : server is HALTED, continue waiting\n";
                            report_block_client_server_halted = true;
                        }
                    }
                    else if (server_reply_.block_client_zombie_detected()) {
                        // Valid reply from server.
                        // fall through try again, then try other hosts
                        if (!report_block_client_zombie_detected || clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker: " << cts_cmd->print_short() << " : "
                                      << client_env_host_port() << " : blocking : zombie detected, continue waiting\n";
                            report_block_client_zombie_detected = true;
                        }
                    }
                    else if (server_reply_.invalid_argument()) {
                        // Server could not decode client message and/or client could not decode server reply
                        if (clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker:";
                            std::cout << " failed : " << client_env_host_port() << " : " << server_reply_.error_msg()
                                      << "\n";
                        }
                        return 1;
                    }
                    else if (server_reply_.eof()) {
                        // Server did not reply or mixing ssl and non ssl
                        if (clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker:";
                            std::cout << " failed : " << client_env_host_port() << " : " << server_reply_.error_msg()
                                      << "\n";
                        }
                        return 1;
                    }
                    else if (server_reply_.client_request_failed()) {
                        // Valid reply from server
                        // This error is ONLY valid if we got a real reply from the server
                        // as opposed to some kind of connection errors. For connections errors
                        // we fall through and try again.
                        if (clientEnv_.debug()) {
                            std::cout << TimeStamp::now() << "ClientInvoker: " << cts_cmd->print_short()
                                      << " failed : " << client_env_host_port() << " : " << server_reply_.error_msg()
                                      << "\n";
                        }
                        return 1;
                    }
                    else {
                        std::cout << TimeStamp::now() << "ClientInvoker: missed response? for request "
                                  << cts_cmd->print_short() << " oops" << std::endl;
                    }
                }
                catch (std::exception& e) {
                    // *Some kind of connection error*: fall through and try again. Avoid this message when pinging,
                    // i.e. to see if server is alive.
                    server_reply_.clear_error_codes();
                    if (clientEnv_.debug()) {
                        std::cerr << TimeStamp::now() << "ClientInvoker: Connection error: (" << e.what() << ")"
                                  << std::endl;
                    }
                    if (!cts_cmd->ping_cmd()) {
                        // The wording "Connection error" is matched on by T_ClientRetryAgainstServer, which waits for
                        // a failed attempt on the standard error; keep it verbatim.
                        std::cerr << TimeStamp::now() << "ClientInvoker: Connection error: (" << e.what() << ")"
                                  << std::endl;
                    }
                }

                // A peer that is listening, but is not speaking the expected protocol, will not
                // start speaking it on a retry. Report immediately, rather than waiting out the
                // remaining attempts.
                if (diagnosis_.is_protocol_mismatch()) {
                    if (clientEnv_.debug()) {
                        std::cout << TimeStamp::now() << "ClientInvoker: " << ecf::explain(diagnosis_) << std::endl;
                    }
                    no_of_tries = 1; // the decrement below ends the loop
                }

                // Wait a bit before trying to connect again, but only if no_of_tries > 0
                no_of_tries--;
                if (no_of_tries > 0) {
                    std::this_thread::sleep_for(retry_connection_period);
                }
            }

            //
            // The ecFlow client may try to connect to multiple hosts, as specified in the ECF_HOSTFILE
            // See ClientEnvironment::is_not_retrying() to see when this is not done.
            //
            if (is_not_retrying(*cts_cmd)) {
                std::ostringstream ss;
                ss << TimeStamp::now() << failed_request_prefix(*cts_cmd);
                if (clientEnv_.denied()) {
                    ss << "ECF_DENIED ";
                }
                // The wording "Failed to connect to " is matched on by the REST front end (see
                // ApiV1.cpp), which maps it to a Bad Gateway status; keep it verbatim.
                ss << "Failed to connect to " << client_env_host_port() << ". ";
                if (auto explanation = ecf::explain(diagnosis_); !explanation.empty()) {
                    ss << explanation << "\n";
                }
                else {
                    ss << "After " << connection_attempts_ << " attempts. Is the server running ?\n";
                }
                // Only print client environment if not pinging
                if (!cts_cmd->ping_cmd()) {
                    ss << clientEnv_.toString() << std::endl;
                }
                server_reply_.set_error_msg(ss.str());
                return 1;
            }

            auto duration = boost::posix_time::microsec_clock::universal_time() - start_time_;
            if (clientEnv_.debug()) {
                std::cout << "ClientInvoker: Time duration = " << duration.total_seconds()
                          << " clientEnv_.max_child_cmd_timeout() = " << clientEnv_.max_child_cmd_timeout()
                          << std::endl;
            }

            // The ecFlow client will continue to retry connecting to the server, until it reaches the timeout limit
            if (duration.total_seconds() >= clientEnv_.max_child_cmd_timeout()) {
                std::string msg = MESSAGE(TimeStamp::now() << "ClientInvoker: Timed out after ECF_TIMEOUT("
                                                           << clientEnv_.max_child_cmd_timeout() << ") seconds : for "
                                                           << client_env_host_port() << "\n");
                std::cout << msg;
                server_reply_.set_error_msg(msg);
                return 1;
            }
            if (server_reply_.block_client_zombie_detected() &&
                duration.total_seconds() >= clientEnv_.max_zombie_child_cmd_timeout()) {
                std::string msg =
                    MESSAGE(TimeStamp::now() << "ClientInvoker: *ZOMBIE* Timed out after ECF_ZOMBIE_TIMEOUT("
                                             << clientEnv_.max_zombie_child_cmd_timeout() << ") seconds : for "
                                             << client_env_host_port() << "\n");
                std::cout << msg;
                server_reply_.set_error_msg(msg);
                return 1;
            }

            // The host is not playing ball, try the next host, will *restart* with home server, if end reached
            // *get_next_host* *only* returns false if host exists, and parsing it fails
            std::string current_host_port = client_env_host_port();

            std::string local_error_msg;
            if (!clientEnv_.get_next_host(local_error_msg)) {
                /// Instead of exiting, Just spit out a warning
                std::cout << TimeStamp::now() << "ClientInvoker: " << cts_cmd->print_short()
                          << " get next host failed because: " << local_error_msg << std::endl;
            }

            std::cout << TimeStamp::now() << "ClientInvoker: " << cts_cmd->print_short() << " current host("
                      << current_host_port << ") trying next host(" << client_env_host_port() << ")" << std::endl;

            if (never_polled) {
                never_polled = false; // To avoid the first wait
            }
            else {
                sleep(NEXT_HOST_POLL_PERIOD);
            }
        }
    }
    catch (std::exception& e) {
        std::ostringstream ss;
        ss << TimeStamp::now() << "ClientInvoker: caught exception: " << e.what() << "\n";
        server_reply_.set_error_msg(ss.str());
    }
    catch (...) {
        std::ostringstream ss;
        ss << TimeStamp::now() << "ClientInvoker: Caught Exception of unknown type!\n";
        server_reply_.set_error_msg(ss.str());
    }
    return 1;
}

std::optional<ecf::Protocol> ClientInvoker::probe_protocol(std::chrono::milliseconds timeout) const {
    auto found = ecf::probe_server_protocol(clientEnv_.host(), clientEnv_.port(), timeout, effective_protocol_);

    diagnosis_.client_protocol = effective_protocol_;
    diagnosis_.host            = clientEnv_.host();
    diagnosis_.port            = clientEnv_.port();
    diagnosis_.peer_protocol   = found;

    // Keep the reply in step with the invoker, so that a caller reading either of the two never
    // sees a stale peer protocol.
    server_reply_.set_diagnosis(diagnosis_);

    return found;
}

void ClientInvoker::reset() const {
    server_reply_.set_client_defs(defs_ptr());
    server_reply_.set_client_node(node_ptr());
    server_reply_.set_client_handle(0);
}

//=====================================================================================
// By using the command directly, it is a lot faster than using argc/argv
// preserve old method to test api/command level interface.

int ClientInvoker::sync(defs_ptr& client_defs) const {
    if (client_defs.get()) {
        server_reply_.set_client_defs(client_defs);
        if (testInterface_) {
            return invoke(CtsApi::sync(
                server_reply_.client_handle(), client_defs->state_change_no(), client_defs->modify_change_no()));
        }
        return invoke(std::make_shared<CSyncCmd>(CSyncCmd::SYNC,
                                                 server_reply_.client_handle(),
                                                 client_defs->state_change_no(),
                                                 client_defs->modify_change_no()));
    }

    if (testInterface_) {
        return invoke(CtsApi::get());
    }
    int res = invoke(std::make_shared<CtsNodeCmd>(CtsNodeCmd::GET));
    if (res == 0) {
        client_defs = server_reply_.client_defs(); // update change number
    }
    return res;
}

int ClientInvoker::sync_local(bool sync_suite_clock) const {
    defs_ptr defs = server_reply_.client_defs();
    if (defs.get()) {

        // Prevent infinite loops in change observers.
        if (defs->in_notification()) {
            std::cout << "ClientInvoker::sync_local() called in the middle of notification. Ignoring..... \n";
            return 0;
        }

        if (testInterface_) {
            if (sync_suite_clock) {
                return invoke(CtsApi::sync_clock(
                    server_reply_.client_handle(), defs->state_change_no(), defs->modify_change_no()));
            }
            return invoke(
                CtsApi::sync(server_reply_.client_handle(), defs->state_change_no(), defs->modify_change_no()));
        }
        if (sync_suite_clock) {
            return invoke(std::make_shared<CSyncCmd>(CSyncCmd::SYNC_CLOCK,
                                                     server_reply_.client_handle(),
                                                     defs->state_change_no(),
                                                     defs->modify_change_no()));
        }
        return invoke(std::make_shared<CSyncCmd>(
            CSyncCmd::SYNC, server_reply_.client_handle(), defs->state_change_no(), defs->modify_change_no()));
    }
    // If we have a handle return the defs, with the registered suites, else returns the full defs
    if (testInterface_) {
        return invoke(CtsApi::sync_full(server_reply_.client_handle()));
    }

    return invoke(std::make_shared<CSyncCmd>(server_reply_.client_handle()));
}

int ClientInvoker::news(defs_ptr& client_defs) const {
    reset_diagnosis();
    if (client_defs.get()) {
        if (testInterface_) {
            return invoke(CtsApi::news(
                server_reply_.client_handle(), client_defs->state_change_no(), client_defs->modify_change_no()));
        }
        return invoke(std::make_shared<CSyncCmd>(CSyncCmd::NEWS,
                                                 server_reply_.client_handle(),
                                                 client_defs->state_change_no(),
                                                 client_defs->modify_change_no()));
    }
    server_reply_.set_error_msg("The client definition is empty.");
    if (on_error_throw_exception_) {
        throw std::runtime_error(server_reply_.error_msg());
    }
    return 1;
}

int ClientInvoker::news_local() const {
    defs_ptr defs = server_reply_.client_defs();
    if (defs.get()) {
        if (testInterface_) {
            return invoke(
                CtsApi::news(server_reply_.client_handle(), defs->state_change_no(), defs->modify_change_no()));
        }
        return invoke(std::make_shared<CSyncCmd>(
            CSyncCmd::NEWS, server_reply_.client_handle(), defs->state_change_no(), defs->modify_change_no()));
    }

    // There is no local defs, i.e. first time call, The default client handle should be 0.
    // go with defaults for state and modify change numbers
    // User is expected to call sync_local(), which will update local defs.
    if (testInterface_) {
        return invoke(CtsApi::news(server_reply_.client_handle(), 0, 0));
    }
    return invoke(std::make_shared<CSyncCmd>(CSyncCmd::NEWS, server_reply_.client_handle(), 0, 0));
}
//=====================================================================================

int ClientInvoker::getDefs() const {
    if (testInterface_) {
        return invoke(CtsApi::get());
    }
    return invoke(std::make_shared<CtsNodeCmd>(CtsNodeCmd::GET));
}

int ClientInvoker::loadDefs(const std::string& filePath,
                            bool force,      /* true means overwrite suite of same name */
                            bool check_only, /* client side, true means do not send to server, just check only */
                            bool print,      /* client side, print the defs */
                            bool stats       /* client side, print the defs statistics */
) const {
    if (testInterface_) {
        return invoke(CtsApi::loadDefs(filePath, force, check_only, print));
    }
    reset_diagnosis(); // the definitions are read and checked here, before anything is sent
    Cmd_ptr cmd = LoadDefsCmd::create(filePath, force, check_only, print, stats, &clientEnv_);
    // If check_only cmd will be empty
    if (cmd) {
        return invoke(cmd);
    }
    return 0;
}

int ClientInvoker::restartServer() const {
    if (testInterface_) {
        return invoke(CtsApi::restartServer());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::RESTART_SERVER));
}
int ClientInvoker::haltServer() const {
    if (testInterface_) {
        return invoke(CtsApi::haltServer(true /*auto_confirm*/));
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::HALT_SERVER));
}
int ClientInvoker::pingServer() const {
    if (testInterface_) {
        return invoke(CtsApi::pingServer());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::PING));
}
int ClientInvoker::shutdownServer() const {
    if (testInterface_) {
        return invoke(CtsApi::shutdownServer(true /*auto_confirm*/));
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::SHUTDOWN_SERVER));
}
int ClientInvoker::terminateServer() const {
    if (testInterface_) {
        return invoke(CtsApi::terminateServer(true /*auto_confirm*/));
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::TERMINATE_SERVER));
}
int ClientInvoker::stats() const {
    if (testInterface_) {
        return invoke(CtsApi::stats());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::STATS));
}
int ClientInvoker::stats_server() const {
    if (testInterface_) {
        return invoke(CtsApi::stats_server());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::STATS_SERVER));
}
int ClientInvoker::stats_reset() const {
    if (testInterface_) {
        return invoke(CtsApi::stats_reset());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::STATS_RESET));
}
int ClientInvoker::suites() const {
    if (testInterface_) {
        return invoke(CtsApi::suites());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::SUITES));
}
int ClientInvoker::server_version() const {
    if (testInterface_) {
        return invoke(CtsApi::server_version());
    }
    return invoke(std::make_shared<ServerVersionCmd>());
}
int ClientInvoker::debug_server_on() const {
    if (testInterface_) {
        return invoke(CtsApi::debug_server_on());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::DEBUG_SERVER_ON));
}
int ClientInvoker::debug_server_off() const {
    if (testInterface_) {
        return invoke(CtsApi::debug_server_off());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::DEBUG_SERVER_OFF));
}

//=====================================================================================

int ClientInvoker::ch_register(bool auto_add_new_suites, const std::vector<std::string>& suites) const {
    reset();
    if (testInterface_) {
        return invoke(CtsApi::ch_register(0, auto_add_new_suites, suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(0, suites, auto_add_new_suites));
}
int ClientInvoker::ch1_register(bool auto_add_new_suites, const std::vector<std::string>& suites) const {
    int client_handle = server_reply_.client_handle();
    reset();
    if (testInterface_) {
        return invoke(CtsApi::ch_register(client_handle, auto_add_new_suites, suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(client_handle, suites, auto_add_new_suites));
}

int ClientInvoker::ch_suites() const {
    if (testInterface_) {
        return invoke(CtsApi::ch_suites());
    }
    return invoke(std::make_shared<ClientHandleCmd>(ClientHandleCmd::SUITES));
}
int ClientInvoker::ch_drop(int client_handle) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_drop(client_handle));
    }
    return invoke(std::make_shared<ClientHandleCmd>(client_handle));
}
int ClientInvoker::ch_drop_user(const std::string& user) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_drop_user(user));
    }
    return invoke(std::make_shared<ClientHandleCmd>(user));
}
int ClientInvoker::ch_add(int client_handle, const std::vector<std::string>& suites) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_add(client_handle, suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(client_handle, suites, ClientHandleCmd::ADD));
}
int ClientInvoker::ch_remove(int client_handle, const std::vector<std::string>& suites) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_remove(client_handle, suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(client_handle, suites, ClientHandleCmd::REMOVE));
}
int ClientInvoker::ch_auto_add(int client_handle, bool auto_add_new_suites) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_auto_add(client_handle, auto_add_new_suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(client_handle, auto_add_new_suites));
}
int ClientInvoker::ch1_drop() const {
    if (0 == server_reply_.client_handle()) {
        return 0;
    }
    if (testInterface_) {
        return invoke(CtsApi::ch_drop(server_reply_.client_handle()));
    }
    return invoke(std::make_shared<ClientHandleCmd>(server_reply_.client_handle()));
}
int ClientInvoker::ch1_add(const std::vector<std::string>& suites) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_add(server_reply_.client_handle(), suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(server_reply_.client_handle(), suites, ClientHandleCmd::ADD));
}
int ClientInvoker::ch1_remove(const std::vector<std::string>& suites) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_remove(server_reply_.client_handle(), suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(server_reply_.client_handle(), suites, ClientHandleCmd::REMOVE));
}
int ClientInvoker::ch1_auto_add(bool auto_add_new_suites) const {
    if (testInterface_) {
        return invoke(CtsApi::ch_auto_add(server_reply_.client_handle(), auto_add_new_suites));
    }
    return invoke(std::make_shared<ClientHandleCmd>(server_reply_.client_handle(), auto_add_new_suites));
}

// ======================================================================================================

int ClientInvoker::begin(const std::string& suiteName, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::begin(suiteName, force));
    }
    return invoke(std::make_shared<BeginCmd>(suiteName, force));
}
int ClientInvoker::begin_all_suites(bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::begin("", force));
    }
    return invoke(std::make_shared<BeginCmd>("", force));
}
// ======================================================================================================

int ClientInvoker::zombieGet() const {
    if (testInterface_) {
        return invoke(CtsApi::zombieGet());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::GET_ZOMBIES));
}
int ClientInvoker::zombieFob(const Zombie& z) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieFob(
            std::vector<std::string>(1, z.path_to_task()), z.process_or_remote_id(), z.jobs_password()));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::FOB,
                                              std::vector<std::string>(1, z.path_to_task()),
                                              z.process_or_remote_id(),
                                              z.jobs_password()));
}
int ClientInvoker::zombieFail(const Zombie& z) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieFail(
            std::vector<std::string>(1, z.path_to_task()), z.process_or_remote_id(), z.jobs_password()));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::FAIL,
                                              std::vector<std::string>(1, z.path_to_task()),
                                              z.process_or_remote_id(),
                                              z.jobs_password()));
}
int ClientInvoker::zombieAdopt(const Zombie& z) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieAdopt(
            std::vector<std::string>(1, z.path_to_task()), z.process_or_remote_id(), z.jobs_password()));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::ADOPT,
                                              std::vector<std::string>(1, z.path_to_task()),
                                              z.process_or_remote_id(),
                                              z.jobs_password()));
}
int ClientInvoker::zombieBlock(const Zombie& z) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieBlock(
            std::vector<std::string>(1, z.path_to_task()), z.process_or_remote_id(), z.jobs_password()));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::BLOCK,
                                              std::vector<std::string>(1, z.path_to_task()),
                                              z.process_or_remote_id(),
                                              z.jobs_password()));
}
int ClientInvoker::zombieRemove(const Zombie& z) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieRemove(
            std::vector<std::string>(1, z.path_to_task()), z.process_or_remote_id(), z.jobs_password()));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::REMOVE,
                                              std::vector<std::string>(1, z.path_to_task()),
                                              z.process_or_remote_id(),
                                              z.jobs_password()));
}
int ClientInvoker::zombieKill(const Zombie& z) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieKill(
            std::vector<std::string>(1, z.path_to_task()), z.process_or_remote_id(), z.jobs_password()));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::KILL,
                                              std::vector<std::string>(1, z.path_to_task()),
                                              z.process_or_remote_id(),
                                              z.jobs_password()));
}
int ClientInvoker::zombieFobCli(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieFobCli(absNodePath));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::FOB, std::vector<std::string>(1, absNodePath), "", ""));
}
int ClientInvoker::zombieFailCli(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieFailCli(absNodePath));
    }
    return invoke(
        std::make_shared<ZombieCmd>(ZombieCtrlAction::FAIL, std::vector<std::string>(1, absNodePath), "", ""));
}
int ClientInvoker::zombieAdoptCli(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieAdoptCli(absNodePath));
    }
    return invoke(
        std::make_shared<ZombieCmd>(ZombieCtrlAction::ADOPT, std::vector<std::string>(1, absNodePath), "", ""));
}
int ClientInvoker::zombieBlockCli(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieBlockCli(absNodePath));
    }
    return invoke(
        std::make_shared<ZombieCmd>(ZombieCtrlAction::BLOCK, std::vector<std::string>(1, absNodePath), "", ""));
}
int ClientInvoker::zombieRemoveCli(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieRemoveCli(absNodePath));
    }
    return invoke(
        std::make_shared<ZombieCmd>(ZombieCtrlAction::REMOVE, std::vector<std::string>(1, absNodePath), "", ""));
}
int ClientInvoker::zombieKillCli(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieKillCli(absNodePath));
    }
    return invoke(
        std::make_shared<ZombieCmd>(ZombieCtrlAction::KILL, std::vector<std::string>(1, absNodePath), "", ""));
}

int ClientInvoker::zombieFobCliPaths(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieFobCli(paths));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::FOB, paths, "", ""));
}
int ClientInvoker::zombieFailCliPaths(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieFailCli(paths));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::FAIL, paths, "", ""));
}
int ClientInvoker::zombieAdoptCliPaths(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieAdoptCli(paths));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::ADOPT, paths, "", ""));
}
int ClientInvoker::zombieBlockCliPaths(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieBlockCli(paths));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::BLOCK, paths, "", ""));
}
int ClientInvoker::zombieRemoveCliPaths(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieRemoveCli(paths));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::REMOVE, paths, "", ""));
}
int ClientInvoker::zombieKillCliPaths(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::zombieKillCli(paths));
    }
    return invoke(std::make_shared<ZombieCmd>(ZombieCtrlAction::KILL, paths, "", ""));
}

// ======================================================================================================

int ClientInvoker::job_gen(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::job_gen(absNodePath));
    }
    return invoke(std::make_shared<CtsNodeCmd>(CtsNodeCmd::JOB_GEN, absNodePath));
}

int ClientInvoker::edit_history(const std::string& path) const {
    if (testInterface_) {
        return invoke(CtsApi::edit_history(path));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::EDIT_HISTORY, path));
}
int ClientInvoker::kill(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::kill(paths));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::KILL, paths));
}
int ClientInvoker::kill(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::kill(absNodePath));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::KILL, absNodePath));
}
int ClientInvoker::status(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::status(paths));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::STATUS, paths));
}
int ClientInvoker::status(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::status(absNodePath));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::STATUS, absNodePath));
}
int ClientInvoker::suspend(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::suspend(paths));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::SUSPEND, paths));
}
int ClientInvoker::suspend(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::suspend(absNodePath));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::SUSPEND, absNodePath));
}
int ClientInvoker::resume(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::resume(paths));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::RESUME, paths));
}
int ClientInvoker::resume(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::resume(absNodePath));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::RESUME, absNodePath));
}
int ClientInvoker::check(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::check(paths));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::CHECK, paths));
}
int ClientInvoker::check(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::check(absNodePath));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::CHECK, absNodePath));
}
int ClientInvoker::delete_nodes(const std::vector<std::string>& paths, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::delete_node(paths, force, true /*auto_confirm*/));
    }
    return invoke(std::make_shared<DeleteCmd>(paths, force));
}
int ClientInvoker::delete_node(const std::string& absNodePath, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::delete_node(absNodePath, force, true /*auto_confirm*/));
    }
    return invoke(std::make_shared<DeleteCmd>(absNodePath, force));
}
int ClientInvoker::delete_all(bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::delete_node(std::vector<std::string>(), force));
    }
    return invoke(std::make_shared<DeleteCmd>(std::vector<std::string>(), force));
}

int ClientInvoker::archive(const std::vector<std::string>& paths, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::archive(paths, force));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::ARCHIVE, paths, force));
}
int ClientInvoker::archive(const std::string& absNodePath, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::archive(absNodePath, force));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::ARCHIVE, absNodePath, force));
}
int ClientInvoker::restore(const std::vector<std::string>& paths) const {
    if (testInterface_) {
        return invoke(CtsApi::restore(paths));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::RESTORE, paths));
}
int ClientInvoker::restore(const std::string& absNodePath) const {
    if (testInterface_) {
        return invoke(CtsApi::restore(absNodePath));
    }
    return invoke(std::make_shared<PathsCmd>(PathsCmd::RESTORE, absNodePath));
}

// ======================================================================================================

int ClientInvoker::replace(const std::string& absNodePath,
                           const std::string& path_to_client_defs,
                           bool create_parents_as_required,
                           bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::replace(absNodePath, path_to_client_defs, create_parents_as_required, force));
    }

    /// *Note* server_reply_.client_handle_ is kept until the next call to register_client_handle
    /// The client invoker can be used multiple times, hence keep value of defs, and client handle in server reply
    server_reply_.clear_for_invoke(cli());
    reset_diagnosis();

    /// Handle command constructors that can throw
    Cmd_ptr cts_cmd;
    try {
        // For test allow the defs environment to changed, i.e. allow us to inject  ECF_CLIENT ???
        cts_cmd = std::make_shared<ReplaceNodeCmd>(absNodePath, create_parents_as_required, path_to_client_defs, force);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(MESSAGE("ClientInvoker::replace(" << absNodePath << "," << path_to_client_defs
                                                                      << ", ...) failed: " << e.what()));
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }

    return invoke(cts_cmd);
}

int ClientInvoker::replace_1(const std::string& absNodePath,
                             const defs_ptr& client_defs,
                             bool create_parents_as_required,
                             bool force) const {
    /// *Note* server_reply_.client_handle_ is kept until the next call to register_client_handle
    /// The client invoker can be used multiple times, hence keep value of defs, and client handle in server reply
    server_reply_.clear_for_invoke(cli());
    reset_diagnosis();

    /// Handle command constructors that can throw
    Cmd_ptr cts_cmd;
    try {
        cts_cmd = std::make_shared<ReplaceNodeCmd>(absNodePath, create_parents_as_required, client_defs, force);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(
            MESSAGE("ClientInvoker::replace_1(" << absNodePath << " ...) failed: " << e.what()));
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }

    return invoke(cts_cmd);
}

int ClientInvoker::requeue(const std::vector<std::string>& paths, const std::string& option) const {
    if (testInterface_) {
        return invoke(CtsApi::requeue(paths, option));
    }

    reset_diagnosis();
    RequeueNodeCmd::Option the_option = RequeueNodeCmd::NO_OPTION;
    if (!option.empty()) {
        if (option == "abort") {
            the_option = RequeueNodeCmd::ABORT;
        }
        else if (option == "force") {
            the_option = RequeueNodeCmd::FORCE;
        }
        else {
            server_reply_.set_error_msg("ClientInvoker::requeue: Expected option = [ force | abort ]");
            if (on_error_throw_exception_) {
                throw std::runtime_error(server_reply_.error_msg());
            }
            return 1;
        }
    }
    return invoke(std::make_shared<RequeueNodeCmd>(paths, the_option));
}

int ClientInvoker::requeue(const std::string& absNodePath, const std::string& option) const {
    if (testInterface_) {
        return invoke(CtsApi::requeue(absNodePath, option));
    }

    reset_diagnosis();
    RequeueNodeCmd::Option the_option = RequeueNodeCmd::NO_OPTION;
    if (!option.empty()) {
        if (option == "abort") {
            the_option = RequeueNodeCmd::ABORT;
        }
        else if (option == "force") {
            the_option = RequeueNodeCmd::FORCE;
        }
        else {
            server_reply_.set_error_msg("ClientInvoker::requeue: Expected option = [ force | abort ]");
            if (on_error_throw_exception_) {
                throw std::runtime_error(server_reply_.error_msg());
            }
            return 1;
        }
    }
    return invoke(std::make_shared<RequeueNodeCmd>(absNodePath, the_option));
}

int ClientInvoker::run(const std::vector<std::string>& paths, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::run(paths, force));
    }
    return invoke(std::make_shared<RunNodeCmd>(paths, force));
}
int ClientInvoker::run(const std::string& absNodePath, bool force) const {
    if (testInterface_) {
        return invoke(CtsApi::run(absNodePath, force));
    }
    return invoke(std::make_shared<RunNodeCmd>(absNodePath, force));
}
int ClientInvoker::order(const std::string& absNodePath, const std::string& order) const {
    if (testInterface_) {
        return invoke(CtsApi::order(absNodePath, order));
    }

    reset_diagnosis();
    if (!NOrder::isValid(order)) {
        server_reply_.set_error_msg(
            "ClientInvoker::order: please specify one of [ top, bottom, alpha, order, up, down, runtime ]\n");
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }
    return invoke(std::make_shared<OrderNodeCmd>(absNodePath, NOrder::toOrder(order)));
}
int ClientInvoker::order(const std::string& absNodePath, NOrder::Order order) const {
    return invoke(std::make_shared<OrderNodeCmd>(absNodePath, order));
}

// ======================================================================================================

int ClientInvoker::checkPtDefs(ecf::CheckPt::Mode m, int check_pt_interval, int check_pt_save_time_alarm) const {
    if (testInterface_) {
        return invoke(CtsApi::checkPtDefs(m, check_pt_interval, check_pt_save_time_alarm));
    }
    return invoke(std::make_shared<CheckPtCmd>(m, check_pt_interval, check_pt_save_time_alarm));
}
int ClientInvoker::restoreDefsFromCheckPt() const {
    if (testInterface_) {
        return invoke(CtsApi::restoreDefsFromCheckPt());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::RESTORE_DEFS_FROM_CHECKPT));
}

int ClientInvoker::force(const std::string& absNodePath,
                         const std::string& state_or_event,
                         bool recursive,
                         bool set_repeats_to_last_value) const {
    if (testInterface_) {
        return invoke(CtsApi::force(absNodePath, state_or_event, recursive, set_repeats_to_last_value));
    }
    return invoke(std::make_shared<ForceCmd>(absNodePath, state_or_event, recursive, set_repeats_to_last_value));
}
int ClientInvoker::force(const std::vector<std::string>& paths,
                         const std::string& state_or_event,
                         bool recursive,
                         bool set_repeats_to_last_value) const {
    if (testInterface_) {
        return invoke(CtsApi::force(paths, state_or_event, recursive, set_repeats_to_last_value));
    }
    return invoke(std::make_shared<ForceCmd>(paths, state_or_event, recursive, set_repeats_to_last_value));
}

int ClientInvoker::freeDep(const std::vector<std::string>& paths,
                           bool trigger,
                           bool all,
                           bool date,
                           bool the_time) const {
    if (testInterface_) {
        return invoke(CtsApi::freeDep(paths, trigger, all, date, the_time));
    }
    return invoke(std::make_shared<FreeDepCmd>(paths, trigger, all, date, the_time));
}
int ClientInvoker::freeDep(const std::string& absNodePath, bool trigger, bool all, bool date, bool the_time) const {
    if (testInterface_) {
        return invoke(CtsApi::freeDep(absNodePath, trigger, all, date, the_time));
    }
    return invoke(std::make_shared<FreeDepCmd>(absNodePath, trigger, all, date, the_time));
}

int ClientInvoker::file(const std::string& absNodePath,
                        const std::string& fileType,
                        const std::string& max_lines) const {
    server_reply_.clear_error_codes();
    if (testInterface_) {
        return invoke(CtsApi::file(absNodePath, fileType, max_lines));
    }
    reset_diagnosis();

    /// Handle command constructors that can throw
    Cmd_ptr cts_cmd;
    try {
        cts_cmd = std::make_shared<CFileCmd>(absNodePath, fileType, max_lines);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(MESSAGE("ClientInvoker::file(" << absNodePath << "," << fileType << "," << max_lines
                                                                   << ") failed:\n"
                                                                   << e.what()));
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }

    return invoke(cts_cmd);
}

int ClientInvoker::plug(const std::string& sourcePath, const std::string& destPath) const {
    if (testInterface_) {
        return invoke(CtsApi::plug(sourcePath, destPath));
    }
    return invoke(std::make_shared<PlugCmd>(sourcePath, destPath));
}

int ClientInvoker::query(const std::string& query_type,
                         const std::string& path_to_attribute,
                         const std::string& attribute,
                         bool evaluate) {
    if (testInterface_) {
        return invoke(CtsApi::query(query_type, path_to_attribute, attribute, evaluate));
    }
    return invoke(
        std::make_shared<QueryCmd>(query_type, path_to_attribute, attribute, clientEnv_.task_path(), evaluate));
}

int ClientInvoker::permissions(const std::string& operation,
                               const std::string& path,
                               const std::string& value,
                               bool json) {
    if (testInterface_) {
        return invoke(CtsApi::permissions(operation, path, value, json));
    }
    try {
        server_reply_.clear_for_invoke(cli()); // no state of an earlier request remains
        reset_diagnosis();
        PermissionsCmd::check_arguments(operation, path, value);
    }
    catch (const std::exception& e) {
        server_reply_.set_error_msg(e.what());
        if (on_error_throw_exception_) {
            throw std::runtime_error(e.what());
        }
        return 1;
    }
    return invoke(std::make_shared<PermissionsCmd>(
        operation, path, value, json ? PermissionsCmd::Format::Json : PermissionsCmd::Format::Cli));
}

int ClientInvoker::persona(const std::string& op, const std::string& path, const std::string& user) const {
    if (testInterface_) {
        return invoke(CtsApi::persona(op, path, user));
    }

    // Arguments refused here are diagnosed afresh, as no failure of the transport, not as the previous request
    server_reply_.clear_for_invoke(cli());
    reset_diagnosis();
    Cmd_ptr cts_cmd;
    try {
        auto the_op = PersonaCmd::to_op(op);
        if (!the_op) {
            throw std::runtime_error(
                "ClientInvoker::persona: expected an operation, one of [create | read | update | remove], but found '" +
                op + "'");
        }
        cts_cmd = std::make_shared<PersonaCmd>(*the_op, path, user);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(e.what());
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }
    return invoke(cts_cmd);
}

// ======================================================================================================

int ClientInvoker::alter(const std::vector<std::string>& paths,
                         const std::string& alterType, /* one of [ add | change | delete | set_flag | clear_flag ] */
                         const std::string& attrType,
                         const std::string& name,
                         const std::string& value) const {
    /// *Note* server_reply_.client_handle_ is kept until the next call to register_client_handle
    /// The client invoker can be used multiple times, hence keep value of defs, and client handle in server reply
    server_reply_.clear_for_invoke(cli());
    reset_diagnosis();

    /// Handle command constructors that can throw
    Cmd_ptr cts_cmd;
    try {
        cts_cmd = std::make_shared<AlterCmd>(paths, alterType, attrType, name, value);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(MESSAGE("ClientInvoker::alter failed: " << e.what()));
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }
    return invoke(cts_cmd);
}

int ClientInvoker::alter(const std::string& path,
                         const std::string& alterType, /* one of [ add | change | delete | set_flag | clear_flag ] */
                         const std::string& attrType,
                         const std::string& name,
                         const std::string& value) const {
    /// *Note* server_reply_.client_handle_ is kept until the next call to register_client_handle
    /// The client invoker can be used multiple times, hence keep value of defs, and client handle in server reply
    server_reply_.clear_for_invoke(cli());
    reset_diagnosis();

    /// Handle command constructors that can throw
    Cmd_ptr cts_cmd;
    try {
        cts_cmd = std::make_shared<AlterCmd>(std::vector<std::string>(1, path), alterType, attrType, name, value);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(MESSAGE("ClientInvoker::alter failed: " << e.what()));
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }
    return invoke(cts_cmd);
}

int ClientInvoker::alter_sort(const std::vector<std::string>& paths,
                              const std::string& sortable_attribute_name,
                              bool recursive) const {
    if (testInterface_) {
        return invoke(CtsApi::alter_sort(paths, sortable_attribute_name, recursive));
    }
    std::string value;
    if (recursive) {
        value = "recursive";
    }
    return invoke(std::make_shared<AlterCmd>(paths, sortable_attribute_name, value));
}
int ClientInvoker::alter_sort(const std::string& path,
                              const std::string& sortable_attribute_name,
                              bool recursive) const {
    if (testInterface_) {
        invoke(CtsApi::alter_sort(std::vector<std::string>(1, path), sortable_attribute_name, recursive));
    }
    std::string value;
    if (recursive) {
        value = "recursive";
    }
    return invoke(std::make_shared<AlterCmd>(std::vector<std::string>(1, path), sortable_attribute_name, value));
}

// ======================================================================================================

int ClientInvoker::reloadwsfile() const {
    if (testInterface_) {
        return invoke(CtsApi::reloadwsfile());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::RELOAD_WHITE_LIST_FILE));
}

int ClientInvoker::reloadpasswdfile() const {
    if (testInterface_) {
        return invoke(CtsApi::reloadpasswdfile());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::RELOAD_PASSWD_FILE));
}

int ClientInvoker::reloadcustompasswdfile() const {
    if (testInterface_) {
        return invoke(CtsApi::reloadcustompasswdfile());
    }
    return invoke(std::make_shared<CtsCmd>(CtsCmd::RELOAD_CUSTOM_PASSWD_FILE));
}

int ClientInvoker::group(const std::string& groupRequest) const {
    if (testInterface_) {
        return invoke(CtsApi::group(groupRequest));
    }
    reset_diagnosis(); // the command refuses an invalid series of commands before it is sent
    return invoke(std::make_shared<GroupCTSCmd>(groupRequest, &clientEnv_));
}

int ClientInvoker::logMsg(const std::string& msg) const {
    if (testInterface_) {
        return invoke(CtsApi::logMsg(msg));
    }
    return invoke(std::make_shared<LogMessageCmd>(msg));
}
int ClientInvoker::new_log(const std::string& new_path) const {
    if (testInterface_) {
        return invoke(CtsApi::new_log(new_path));
    }

    /// Handle command constructors that can throw
    Cmd_ptr cts_cmd;
    try {
        cts_cmd = std::make_shared<LogCmd>(new_path);
    }
    catch (std::exception& e) {
        server_reply_.set_error_msg(e.what());
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }
    return invoke(cts_cmd);
}
int ClientInvoker::getLog(int lastLines) const {
    if (lastLines == 0) {
        lastLines = Log::get_last_n_lines_default();
    }
    if (testInterface_) {
        return invoke(CtsApi::getLog(lastLines));
    }
    return invoke(std::make_shared<LogCmd>(LogCmd::GET, lastLines));
}
int ClientInvoker::clearLog() const {
    if (testInterface_) {
        return invoke(CtsApi::clearLog());
    }
    return invoke(std::make_shared<LogCmd>(LogCmd::CLEAR));
}
int ClientInvoker::flushLog() const {
    if (testInterface_) {
        return invoke(CtsApi::flushLog());
    }
    return invoke(std::make_shared<LogCmd>(LogCmd::FLUSH));
}
int ClientInvoker::get_log_path() const {
    if (testInterface_) {
        return invoke(CtsApi::get_log_path());
    }
    return invoke(std::make_shared<LogCmd>(LogCmd::PATH));
}

int ClientInvoker::forceDependencyEval() const {
    return invoke(CtsApi::forceDependencyEval());
}

// ======================================================================================================

int ClientInvoker::edit_script_edit(const std::string& path_to_task) {
    return invoke(std::make_shared<EditScriptCmd>(path_to_task, EditScriptCmd::EDIT));
}

int ClientInvoker::edit_script_preprocess(const std::string& path_to_task) {
    return invoke(std::make_shared<EditScriptCmd>(path_to_task, EditScriptCmd::PREPROCESS));
}

int ClientInvoker::edit_script_preprocess(const std::string& path_to_task,
                                          const std::vector<std::string>& file_contents) {
    return invoke(std::make_shared<EditScriptCmd>(path_to_task, file_contents));
}

int ClientInvoker::edit_script_submit(const std::string& path_to_task, const NameValueVec& used_variables) {
    return invoke(std::make_shared<EditScriptCmd>(path_to_task, used_variables));
}

int ClientInvoker::edit_script_submit(const std::string& path_to_task,
                                      const NameValueVec& used_variables,
                                      const std::vector<std::string>& file_contents,
                                      bool create_alias,
                                      bool run_alias) {
    return invoke(
        std::make_shared<EditScriptCmd>(path_to_task, used_variables, file_contents, create_alias, run_alias));
}

std::string ClientInvoker::client_env_host_port() const {
    std::string host_port = clientEnv_.host();
    host_port += ecf::string_constants::colon;
    host_port += clientEnv_.port();
    return host_port;
}

bool ClientInvoker::wait_for_server_reply(int time_out) const {
    DurationTimer timer;
    while (true) {
        sleep(2);

        if (on_error_throw_exception_) {
            try {
                pingServer(); // will throw exception
                return true;  // no exception, server lives
            }
            catch (...) {
            }
        }
        else {
            if (pingServer() == 0) {
                return true; // ping OK,
            }
        }
        if (timer.duration() > time_out) {
            return false;
        }
    }

    // This function must return on one of the above conditions!
}

bool ClientInvoker::wait_for_server_death(int time_out) const {
    DurationTimer timer;
    while (true) {

        if (on_error_throw_exception_) {
            try {
                pingServer(); // will throw exception
            }
            catch (...) {
                // server died
                return true;
            }
        }
        else {
            if (pingServer() == 1) {
                return true; // ping failed, server has died,
            }
        }
        if (timer.duration() > time_out) {
            return false; // server still lives
        }

        // Ping ok, server lives, continue pinging, until timeout
        sleep(2);
    }

    // This function must return on one of the above conditions!
}

int ClientInvoker::load_in_memory_defs(const defs_ptr& clientDefs, bool force) const {
    /// *Note* server_reply_.client_handle_ is kept until the next call to register_client_handle
    /// The client invoker can be used multiple times, hence keep value of defs, and client handle in server reply
    server_reply_.clear_for_invoke(cli());
    reset_diagnosis();

    if (!clientDefs.get()) {
        server_reply_.set_error_msg("The client definition is empty.");
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }

    // Client defs  has been created in memory.
    // warn about naff expression and unresolved in-limit references to Limit is
    // Do not allow defs to be loaded into server, with trigger parser errors.
    std::string warningMsg;
    if (!clientDefs->check(server_reply_.get_error_msg(), warningMsg)) {
        if (on_error_throw_exception_) {
            throw std::runtime_error(server_reply_.error_msg());
        }
        return 1;
    }

    return invoke(std::make_shared<LoadDefsCmd>(clientDefs, force /*force overwrite suite of same name*/));
}

void ClientInvoker::reset_diagnosis() const {
    diagnosis_.clear();
    server_reply_.set_diagnosis(diagnosis_);
}

void ClientInvoker::check_child_parameters() const {
    reset_diagnosis(); // a child command is refused here when its environment is incomplete
    if (clientEnv_.debug()) {
        std::cout << "  child_task_path = '" << clientEnv_.task_path() << "'\n";
        std::cout << "  child_task_password = '" << clientEnv_.jobs_password() << "'\n";
        std::cout << "  child_task_pid = '" << clientEnv_.process_or_remote_id() << "'\n";
        std::cout << "  child_task_try_no = " << clientEnv_.task_try_no() << "\n";
    }
    if (clientEnv_.task_path().empty()) {
        throw std::runtime_error("Child Path not set");
    }
    if (clientEnv_.jobs_password().empty()) {
        throw std::runtime_error("Child password not set");
    }
    if (clientEnv_.process_or_remote_id().empty()) {
        throw std::runtime_error("Child pid not set");
    }
    if (clientEnv_.task_try_no() == 0) {
        throw std::runtime_error("Child try_no not set");
    }
}

void ClientInvoker::child_init() {
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<InitCmd>(clientEnv_.task_path(),
                                     clientEnv_.jobs_password(),
                                     clientEnv_.process_or_remote_id(),
                                     clientEnv_.task_try_no(),
                                     clientEnv_.init_add_vars()));
}

void ClientInvoker::child_abort(const std::string& reason) {
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<AbortCmd>(clientEnv_.task_path(),
                                      clientEnv_.jobs_password(),
                                      clientEnv_.process_or_remote_id(),
                                      clientEnv_.task_try_no(),
                                      reason));
}

void ClientInvoker::child_event(const std::string& event_name_or_number, bool event_value) {
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<EventCmd>(clientEnv_.task_path(),
                                      clientEnv_.jobs_password(),
                                      clientEnv_.process_or_remote_id(),
                                      clientEnv_.task_try_no(),
                                      event_name_or_number,
                                      event_value));
}

void ClientInvoker::child_meter(const std::string& meter_name, int meter_value) {
    reset_diagnosis(); // the arguments are refused before anything is sent
    if (meter_name.empty()) {
        throw std::runtime_error("Meter name not set");
    }
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<MeterCmd>(clientEnv_.task_path(),
                                      clientEnv_.jobs_password(),
                                      clientEnv_.process_or_remote_id(),
                                      clientEnv_.task_try_no(),
                                      meter_name,
                                      meter_value));
}

void ClientInvoker::child_label(const std::string& label_name, const std::string& label_value) {
    reset_diagnosis(); // the arguments are refused before anything is sent
    if (label_name.empty()) {
        throw std::runtime_error("Label name not set");
    }
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<LabelCmd>(clientEnv_.task_path(),
                                      clientEnv_.jobs_password(),
                                      clientEnv_.process_or_remote_id(),
                                      clientEnv_.task_try_no(),
                                      label_name,
                                      label_value));
}

void ClientInvoker::child_wait(const std::string& expression) {
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<CtsWaitCmd>(clientEnv_.task_path(),
                                        clientEnv_.jobs_password(),
                                        clientEnv_.process_or_remote_id(),
                                        clientEnv_.task_try_no(),
                                        expression));
}

std::string ClientInvoker::child_queue(const std::string& queue_name,
                                       const std::string& action,
                                       const std::string& step,
                                       const std::string& path_to_node_with_queue) {
    reset_diagnosis(); // the arguments are refused before anything is sent
    if (queue_name.empty()) {
        throw std::runtime_error("ClientInvoker::child_queue: Queue name not set");
    }
    if (action.empty()) {
        throw std::runtime_error("ClientInvoker::child_queue: action not set");
    }
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<QueueCmd>(clientEnv_.task_path(),
                                      clientEnv_.jobs_password(),
                                      clientEnv_.process_or_remote_id(),
                                      clientEnv_.task_try_no(),
                                      queue_name,
                                      action,
                                      step,
                                      path_to_node_with_queue));
    return server_reply_.get_string();
}

void ClientInvoker::child_complete() {
    check_child_parameters();
    on_error_throw_exception_ = true; // for python always throw exception
    invoke(std::make_shared<CompleteCmd>(clientEnv_.task_path(),
                                         clientEnv_.jobs_password(),
                                         clientEnv_.process_or_remote_id(),
                                         clientEnv_.task_try_no(),
                                         clientEnv_.complete_del_vars()));
}

// ==========================================================================
// class RequestLogger:
// ==========================================================================
RequestLogger::RequestLogger(const ClientInvoker* ci)
    : ci_(ci) {
}
RequestLogger::~RequestLogger() {

    // *assumes* destructor of RoundTripRecorder was invoked first, to allow recording of the time rtt_
    if (cmd_.get()) {
        if (ci_->clientEnv_.debug() && ci_->server_reply_.error_msg().empty()) {
            std::cout << TimeStamp::now() << "ClientInvoker: " << cmd_->print_short() << " SUCCEEDED "
                      << to_simple_string(ci_->rtt_) << "\n";
        }

        if (Rtt::instance()) {
            std::string ss;
            ss += ci_->client_env_host_port();
            ss += " ";
            cmd_->print(ss);
            ss += " ";
            ss += Rtt::tag();
            ss += to_simple_string(ci_->rtt_); // Note: endl added rtt(..)
            ss += " : ";
            ss += ci_->server_reply_.error_msg();
            rtt(ss);
        }

        if (ci_->cli() && cmd_->ping_cmd() && ci_->server_reply_.error_msg().empty()) {
            std::cout << "ping server(" << ci_->client_env_host_port() << ") succeeded in "
                      << to_simple_string(ci_->rtt_) << "  ~" << ci_->rtt_.total_milliseconds() << " milliseconds\n";
        }
    }
}

// ==========================================================================
// class RoundTripRecorder:
// ==========================================================================
RoundTripRecorder::RoundTripRecorder(const ClientInvoker* ci)
    : ci_(ci) {
    // get the current time from the clock -- one second resolution
    ci_->start_time_ = boost::posix_time::microsec_clock::universal_time();
    ci_->rtt_        = boost::posix_time::time_duration();
}

RoundTripRecorder::~RoundTripRecorder() {
    ci_->rtt_ = boost::posix_time::microsec_clock::universal_time() - ci_->start_time_;
}
