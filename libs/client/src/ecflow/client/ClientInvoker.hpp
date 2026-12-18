// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <optional>

#include "ecflow/base/Cmd.hpp"
#include "ecflow/base/ServerReply.hpp"
#include "ecflow/base/cts/task/TaskApi.hpp"
#include "ecflow/base/cts/user/CtsApi.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientOptions.hpp"
#include "ecflow/core/Chrono.hpp"
#include "ecflow/core/NOrder.hpp"
#include "ecflow/node/NodeFwd.hpp"

class CommandLine;

/// Invokes the client depending on the arguments
/// This has been separated from main, to allow us to invoke the client
/// from a test suite.
/// Important: We can make *many* calls with the same ClientInvoker.
/// This is more efficient than creating a ClientInvoker for each request
class ClientInvoker {
public:
    ///
    /// @brief The type used to configure a specific amount of time (e.g. for timeouts or time between retries).
    ///
    using time_duration_t = std::chrono::milliseconds;

    /// Will create the *ClientEnvironment* once on construction
    /// By default will throw exception std::runtime_error for errors
    ClientInvoker();
    explicit ClientInvoker(const std::string& host_port);
    ClientInvoker(bool GUI, const std::string& host, const std::string& port);
    ClientInvoker(const std::string& host, const std::string& port);
    ClientInvoker(const std::string& host, int port);

    ClientInvoker(const ClientInvoker&)            = delete;
    ClientInvoker& operator=(const ClientInvoker&) = delete;
    ClientInvoker(ClientInvoker&&)                 = delete;
    ClientInvoker& operator=(ClientInvoker&&)      = delete;

    ~ClientInvoker() = default;

    ClientEnvironment& environment() { return clientEnv_; }
    const ClientEnvironment& environment() const { return clientEnv_; }

    ///
    /// @brief Provides the protocol of the transport that actually ran on the most recent request.
    ///
    /// This is not necessarily ClientEnvironment::protocol(): the transport is selected from the
    /// SSL setting first, so an environment that both enables SSL and requests HTTP runs the SSL
    /// transport. Diagnosing a failure requires the transport that ran, not the one configured.
    ///
    /// @return The protocol of the transport used by the most recent request
    ///
    ecf::Protocol effective_protocol() const { return effective_protocol_; }

    ///
    /// @brief Provides the structured diagnosis of the most recent request.
    ///
    /// The diagnosis records "no failure" when the most recent request succeeded. It remains valid
    /// after a request that failed by throwing.
    ///
    /// @return The diagnosis of the most recent request
    ///
    const ecf::ConnectionDiagnosis& connection_diagnosis() const { return diagnosis_; }

    ///
    /// @brief Returns the failure class of the most recent request, and forgets it.
    ///
    /// A caller that classifies each error it catches reads the class once, so that an error raised later without a
    /// request (e.g. an invalid argument, refused before anything is sent) is not given the class of an earlier
    /// request.
    ///
    /// @return The failure class; ConnectionFailure::None when there is none, or when it was already taken.
    ///
    ecf::ConnectionFailure take_connection_failure() const {
        const auto failure = diagnosis_.failure;
        diagnosis_.failure = ecf::ConnectionFailure::None;
        return failure;
    }

    ///
    /// @brief Determines which protocol the configured server endpoint appears to speak, and
    ///        records the outcome in the diagnosis of the most recent request.
    ///
    /// The probe is intended to be called after a request has failed, to resolve a failure whose
    /// class alone does not identify the cause. It is never part of the normal path, and is
    /// deliberately not invoked automatically: it opens further connections to a server that has
    /// just failed to answer.
    ///
    /// @param[in] timeout The per-attempt timeout
    /// @return The protocol determined; an empty optional when no attempt succeeded
    ///
    std::optional<ecf::Protocol> probe_protocol(std::chrono::milliseconds timeout = std::chrono::seconds{3}) const;

    /// for debug allow the current client environment to be printed
    std::string to_string() const { return clientEnv_.toString(); }

    ///
    /// @brief Selects throwing or non-throwing handling for failed client requests.
    ///
    /// A non-throwing failure returns 1 and retains its diagnostic and any server code in server_reply().
    /// Throwing failures preserve the diagnostic in a std::runtime_error-compatible exception hierarchy.
    ///
    /// @param[in] f True to throw on failure; false to return a failure status.
    ///
    void set_throw_on_error(bool f) { on_error_throw_exception_ = f; }

    /// Enable auto sync on each command that can modify the Defs state in the server
    void set_auto_sync(bool f) { auto_sync_ = f; }
    bool is_auto_sync_enabled() const { return auto_sync_; }

    /// Return the time it takes to contact server and get a reply.
    const boost::posix_time::time_duration& round_trip_time() const { return rtt_; }

    /// Configure to using command line interface
    /// This affect commands like ping, log & file, so that, output is written to standard out
    /// Can also be used to check argument arguments
    void set_cli(bool f) { clientEnv_.set_cli(f); }
    bool cli() const { return clientEnv_.get_cli(); }

#ifdef ECF_OPENSSL
    /// Enable SSL if defined in the environment(ECF_SSL)
    void enable_ssl_if_defined() { clientEnv_.enable_ssl_if_defined(); }
    /// Override any ssl read from environment(ECF_SSL) or command line args(-ssl)
    void enable_ssl() { clientEnv_.enable_ssl(); }

    ///
    /// @brief Enables SSL preferring the server-specific certificate, independently of ECF_SSL.
    ///
    /// @throws std::runtime_error if neither the server-specific nor shared certificate file exists.
    ///
    void enable_ssl_prefer_specific() { clientEnv_.enable_ssl_prefer_specific(); }

    ///
    /// @brief Enables SSL with the certificate selection used by ecFlowUI.
    ///
    /// ecFlowUI ignores ECF_SSL and always prefers the server-specific certificate, falling back to the
    /// shared certificate when the specific one is absent.
    ///
    /// @return The description of the selected certificate, for the UI log.
    /// @throws std::runtime_error if neither the server-specific nor shared certificate file exists.
    ///
    std::string enable_ssl_for_ui() {
        enable_ssl_prefer_specific();
        return clientEnv_.openssl().info();
    }

    void disable_ssl() { clientEnv_.disable_ssl(); } // override environment setting for ECF_SSL
    std::string get_certificate() const;
#endif

    void enable_http() { clientEnv_.enable_http(); }
    void enable_https() { clientEnv_.enable_https(); }

    /// This will override the environment setting.
    /// In particular setting host explicitly will avoid cycling through server list,
    /// if connection fails. hence will bomb out earlier
    /// If applied to child command's will continue attempting this host/port until timeout
    /// A password read from a password file is looked up again for the new host and port;
    /// a password given by set_password() is kept.
    ///
    /// @param[in] h the host of the server
    /// @param[in] p the port of the server
    /// @throws std::runtime_error if the host or the port is empty, or the port is not a number
    void set_host_port(const std::string& h, const std::string& p);
    void set_hostport(const std::string& host_port);
    const std::string& host() const;
    const std::string& port() const;

    /// This will override the environment setting. ECF_USER or --user
    /// Clear password, so that re-validate users password from password file
    void set_user_name(const std::string& user);

    ///
    /// @brief Sets the password of the user, which takes precedence over the password files.
    ///
    /// The password is sent to every server addressed afterwards, until it is replaced or set_user_name() is called,
    /// even with the same name, which clears it.
    ///
    /// @param[in] password the password, as sent to the server
    ///
    void set_password(const std::string& password);

    ///
    /// @brief Set a custom period to wait between connection attempts.
    ///
    /// Whenever there is a connections failure, the client invoker waits a given a amount of time before retrying to
    /// get around temporary network failures.
    ///
    /// The amount of time between retries can be customised, typically by reducing the period, so that the GUI & python
    /// interface increase responsiveness.
    ///
    /// @note The default amount of time of 1 second is always used for the Ping command, regardeless of the current
    /// value of the retry connection period.
    ///
    /// @node In debug builds, the default value in set to 1 second, while in release build the default is 10 seconds
    ///
    /// @param period The period in seconds to wait between connection attempts.
    ///
    void set_retry_connection_period(time_duration_t period) { retry_connection_period_ = period; }

    ///
    /// @see ClientInvoker::set_retry_connection_period(time_duration_t)
    ///
    [[deprecated("Use set_retry_connection_period(time_duration_t) instead")]]
    void set_retry_connection_period(unsigned int period) {
        set_retry_connection_period(std::chrono::seconds{period});
    }

    ///
    /// @brief  Set a custom a number of times to attempt to connect to server, in case of failure.
    ///
    /// The value is expected to be at least 1 (if a lower value is requests it be ignored and 1 used instead).
    ///
    /// @node The default value is set to 2.
    void set_connection_attempts(unsigned int attempts);

    ///
    /// @brief Invokes a command parsed from arguments and resets the previous server error code.
    ///
    /// Connection attempts continue across configured endpoints until the request succeeds or times out.
    ///
    /// @param[in] cl Command-line tokens representing one request.
    /// @return Zero on success or one on failure when throwing is disabled.
    /// @throws ecf::CodedError for an unclassified or unknown server error when throwing is enabled.
    /// @throws ecf::FileHandlingError for a recognised file error when throwing is enabled.
    /// @throws ecf::GroupError for grouped child failures when throwing is enabled.
    /// @throws std::runtime_error for local failures when throwing is enabled.
    ///
    int invoke(const CommandLine& cl) const;
    int invoke(const std::string& arg) const;
    int invoke(const std::vector<std::string>& args) const;

    /// If testing, overwrite the task path set in the environment, required for
    /// testing the task based commands.
    /// By allowing environment to be changed, we allow `smsinit`, `smscomplete`, etc. to be replaced
    /// with ECF_CLIENT path executable
    /// The following functions are only used for testing purposes.
    /// Override task paths, environment & job creation at begin time
    void taskPath(const std::string& s);
    void set_jobs_password(const std::string&);
    void setEnv(const std::vector<std::pair<std::string, std::string>>& e);
    void testInterface(); // allow command construction to be aware that it is under test
    const std::string& process_or_remote_id() const;

    /// record each request its arguments and the round trip time to and from server
    /// If the file cannot be opened for create/append, a runtime error exception is thrown
    void enable_logging(const std::string& log_file_name);
    void disable_logging();

    void debug(bool flag) { clientEnv_.set_debug(flag); }

    ///
    /// @brief Set amount of time to wait (i.e. timeout) while establishing the client-server communication.
    ///
    /// The timeout allows the client to fail gracefully in case the server has died/crashed.
    ///
    /// The current implementation considers the timeout for each client->server communication:
    ///    connect        : timeout_ second
    ///    send request   : timeout_ second
    ///    receive reply  : timeout_ second
    ///
    /// @note The default timeout value is 0 second, which means take the timeout from the command/request
    ///
    /// @param timeout The timeout value in microseconds
    ///
    void set_connect_timeout(time_duration_t timeout);

    ///
    /// @see ClientInvoker::set_connect_timeout(time_duration_t)
    ///
    [[deprecated("Use ClientInvoker::set_connect_timeout(time_duration_t) instead")]]
    void set_connect_timeout(int timeout);

    /// ServerReply Holds the reply from the server
    void reset() const; // will clear local client definition and handle
    const ServerReply& server_reply() const { return server_reply_; }
    defs_ptr defs() const { return server_reply_.client_defs(); }
    const std::string& get_string() const { return server_reply_.get_string(); }
    bool in_sync() const { return server_reply_.in_sync(); }
    bool get_news() const { return (server_reply_.get_news() != ServerReply::NO_NEWS); }
    int client_handle() const { return server_reply_.client_handle(); }

    /// If invoke returns 1, the error message can be retrieved with this function
    const std::string& errorMsg() const { return server_reply_.error_msg(); }

    // ***************************************************************************
    // Task/child based api. Only added here for test.
    // Relies on environment for the other args
    int initTask(const std::string& process_id) const { return invoke(TaskApi::init(process_id)); }
    int abortTask(const std::string& reason_why = "") const { return invoke(TaskApi::abort(reason_why)); }
    int eventTask(const std::string& eventName, const std::string& value = "set") const {
        return invoke(TaskApi::event(eventName, value));
    }
    int meterTask(const std::string& meterName, const std::string& new_meter_value) const {
        return invoke(TaskApi::meter(meterName, new_meter_value));
    }
    int labelTask(const std::string& labelName, const std::vector<std::string>& labels) const {
        return invoke(TaskApi::label(labelName, labels));
    }
    int waitTask(const std::string& on_expression) const { return invoke(TaskApi::wait(on_expression)); }
    int queueTask(const std::string& queue_name,
                  const std::string& action,
                  const std::string& step                    = "",
                  const std::string& path_to_node_with_queue = "") const {
        return invoke(TaskApi::queue(queue_name, action, step, path_to_node_with_queue));
    }
    int completeTask() const { return invoke(TaskApi::complete()); }

    // Support for python child commands, and python jobs
    void set_child_path(const std::string& path) { clientEnv_.set_child_path(path); }
    void set_child_password(const std::string& pass) { clientEnv_.set_child_password(pass); }
    void set_child_pid(const std::string& pid) { clientEnv_.set_child_pid(pid); }
    void set_child_try_no(unsigned int try_no) { clientEnv_.set_child_try_no(try_no); }
    void set_child_timeout(unsigned int seconds) {
        clientEnv_.set_child_cmd_timeout(seconds);
    } // ECF_TIMEOUT defaults to ClientEnvironment::DEFAULT_TIMEOUT; allow python jobs to override
    void set_child_host_file(const std::string& host_file) { clientEnv_.set_child_host_file(host_file); }
    void set_child_denied(bool denied) { clientEnv_.set_child_denied(denied); }
    void set_child_no_ecf(bool no_ecf) { clientEnv_.set_child_no_ecf(no_ecf); }

    void set_child_init_add_vars(const std::vector<Variable>& vars) { clientEnv_.set_child_init_add_vars(vars); }
    void set_child_complete_del_vars(std::vector<std::string>& vars) { clientEnv_.set_child_complete_del_vars(vars); }
    void set_zombie_child_timeout(unsigned int seconds) {
        clientEnv_.set_zombie_child_cmd_timeout(seconds);
    } // ECF_ZOMBIE_TIMEOUT defaults to ClientEnvironment::DEFAULT_ZOMBIE_TIMEOUT; allow python jobs to override

    void child_init();
    void child_abort(const std::string& reason = "");
    void child_event(const std::string& event_name_or_number, bool value = true);
    void child_meter(const std::string& meter_name, int meter_value);
    void child_label(const std::string& label_name, const std::string& label_value);
    void child_wait(const std::string& on_expression);
    std::string child_queue(const std::string& queue_name,
                            const std::string& action,
                            const std::string& step,
                            const std::string& path_to_node_with_queue = "");
    void child_complete();

    // ********************************************************************************
    // The client api. Mirrors CtsApi on the whole
    int getDefs() const;
    int loadDefs(const std::string& filePath,
                 bool force      = false, /* true means overwrite suite of same name */
                 bool check_only = false, /* client side only, true means do not send to server, just check only */
                 bool print      = false, /* client side only, print the defs */
                 bool stats      = false  /* client side only, print the defs statistics */
    ) const;
    int load(const defs_ptr& defs, bool force = false /*true means overwrite suite of same name*/) const {
        return load_in_memory_defs(defs, force);
    }
    int sync(defs_ptr& client_defs) const;
    int sync_local(bool sync_suite_clock = false) const;
    int news(defs_ptr& client_defs) const;
    int news_local() const;

    bool wait_for_server_reply(int time_out = 60) const; // wait for server reply, returning false means timed out.
    bool wait_for_server_death(
        int time_out = 60) const; // wait for server reply, returning true means server died,false means timed out.
    int restartServer() const;
    int haltServer() const;
    int shutdownServer() const;
    int terminateServer() const;
    int pingServer() const;
    int server_load(const std::string& path_to_log_file = "") const {
        return invoke(CtsApi::server_load(path_to_log_file));
    }
    int debug_server_on() const;
    int debug_server_off() const;
    int stats() const; // returns stats as string, server does formatting, & hence is free to change ECFLOW-880
    int stats_reset() const;
    int stats_server() const; // returns the Stats struct itself; used by the REST API, so the serialised
                              // form of Stats must remain backward compatible
    int server_version() const;

    int suites() const;
    int ch_register(bool auto_add_new_suites, const std::vector<std::string>& suites) const;
    int ch_suites() const;
    int ch_drop(int client_handle) const;
    int ch_drop_user(const std::string& user = "") const;
    int ch_add(int client_handle, const std::vector<std::string>& suites) const;
    int ch_remove(int client_handle, const std::vector<std::string>& suites) const;
    int ch_auto_add(int client_handle, bool auto_add_new_suites) const;
    int ch1_register(bool auto_add_new_suites,
                     const std::vector<std::string>& suites) const; // uses existing handle on client if any
    int ch1_drop() const;                                           // uses existing handle on client
    int ch1_add(const std::vector<std::string>& suites) const;      // uses existing handle on client
    int ch1_remove(const std::vector<std::string>& suites) const;   // uses existing handle on client
    int ch1_auto_add(bool auto_add_new_suites) const;               // uses existing handle on client

    int begin(const std::string& suiteName, bool force = false) const;
    int begin_all_suites(bool force = false) const;

    int zombieGet() const;
    int zombieFob(const Zombie& z) const;
    int zombieFail(const Zombie& z) const;
    int zombieAdopt(const Zombie& z) const;
    int zombieBlock(const Zombie& z) const;
    int zombieRemove(const Zombie& z) const;
    int zombieKill(const Zombie& z) const;
    int zombieFobCli(const std::string& absNodePath) const;
    int zombieFailCli(const std::string& absNodePath) const;
    int zombieAdoptCli(const std::string& absNodePath) const;
    int zombieBlockCli(const std::string& absNodePath) const;
    int zombieRemoveCli(const std::string& absNodePath) const;
    int zombieKillCli(const std::string& absNodePath) const;
    int zombieFobCliPaths(const std::vector<std::string>& paths) const;
    int zombieFailCliPaths(const std::vector<std::string>& paths) const;
    int zombieAdoptCliPaths(const std::vector<std::string>& paths) const;
    int zombieBlockCliPaths(const std::vector<std::string>& paths) const;
    int zombieRemoveCliPaths(const std::vector<std::string>& paths) const;
    int zombieKillCliPaths(const std::vector<std::string>& paths) const;

    int job_gen(const std::string& absNodePath) const;

    int edit_history(const std::string& path) const;
    int kill(const std::vector<std::string>& paths) const;
    int kill(const std::string& absNodePath) const;
    int status(const std::vector<std::string>& paths) const;
    int status(const std::string& absNodePath) const;
    int suspend(const std::vector<std::string>& paths) const;
    int suspend(const std::string& absNodePath) const;
    int resume(const std::vector<std::string>& paths) const;
    int resume(const std::string& absNodePath) const;
    int check(const std::vector<std::string>& paths) const;
    int check(const std::string& absNodePath) const;
    int delete_nodes(const std::vector<std::string>& paths, bool force = false) const;
    int delete_node(const std::string& absNodePath, bool force = false) const;
    int delete_all(bool force = false) const;
    int archive(const std::vector<std::string>& paths, bool force = false) const;
    int archive(const std::string& absNodePath, bool force = false) const;
    int restore(const std::vector<std::string>& paths) const;
    int restore(const std::string& absNodePath) const;

    int replace(const std::string& absNodePath,
                const std::string& path_to_client_defs,
                bool create_parents_as_required = true,
                bool force                      = false) const;
    int replace_1(const std::string& absNodePath,
                  const defs_ptr& client_defs,
                  bool create_parents_as_required = true,
                  bool force                      = false) const;

    int requeue(const std::vector<std::string>& paths, const std::string& option = "") const;
    int requeue(const std::string& absNodePath, const std::string& option = "") const;
    int run(const std::vector<std::string>& paths, bool force = false) const;
    int run(const std::string& absNodePath, bool force = false) const;
    int order(const std::string& absNodePath, const std::string& order) const; // slow
    int order(const std::string& absNodePath, NOrder::Order) const;            // fast

    // Note: if *ALL* arguments are defaulted only then do we do an explicit save.
    int checkPtDefs(ecf::CheckPt::Mode m         = ecf::CheckPt::UNDEFINED,
                    int check_pt_interval        = 0,
                    int check_pt_save_time_alarm = 0) const;
    int restoreDefsFromCheckPt() const;

    int force(const std::string& absNodePath,
              const std::string& state_or_event,
              bool recursive                 = false,
              bool set_repeats_to_last_value = false) const;
    int force(const std::vector<std::string>& paths,
              const std::string& state_or_event,
              bool recursive                 = false,
              bool set_repeats_to_last_value = false) const;

    int freeDep(const std::vector<std::string>& paths,
                bool trigger = true,
                bool all     = false,
                bool date    = false,
                bool time    = false) const;
    int freeDep(const std::string& absNodePath,
                bool trigger = true,
                bool all     = false,
                bool date    = false,
                bool time    = false) const;

    ///
    /// @brief Retrieves a server file and resets the previous error code even if request construction fails.
    ///
    /// @param[in] absNodePath Absolute path of the requested node.
    /// @param[in] fileType Requested server file type.
    /// @param[in] max_lines Maximum number of lines to return, encoded as a decimal string.
    /// @return Zero on success or one on failure when throwing is disabled.
    /// @throws ecf::FileHandlingError for confirmed absence or an empty manual when throwing is enabled.
    /// @throws ecf::CodedError for other server failures when throwing is enabled.
    /// @throws std::runtime_error for local validation and other failures when throwing is enabled.
    ///
    int file(const std::string& absNodePath, const std::string& fileType, const std::string& max_lines = "10000") const;

    int plug(const std::string& sourcePath, const std::string& destPath) const;

    ///
    /// @brief Reads or changes the Permissions attribute of a node, or of the server (--permissions).
    ///
    /// @param[in] operation One of create, read, update, delete or effective
    /// @param[in] path The path of a node, or "/" for the server
    /// @param[in] value The attribute for create and update (command-line or JSON form), the user for effective
    ///            (the requester when empty); empty for read and delete
    /// @param[in] json When true, read and effective return the JSON form instead of the command-line form
    /// @return 0 on success, the value returned by read and effective being available via get_string(); 1 on failure,
    ///         when the client does not throw on error (see set_throw_on_error()).
    /// @throws ecf::PermissionDenied when the server refuses the request by its authorisation, and the client throws
    ///         on error.
    /// @throws std::runtime_error for any other failure, the invalid arguments included, when the client throws on
    ///         error.
    ///
    int permissions(const std::string& operation, const std::string& path, const std::string& value, bool json);

    ///
    /// @brief Queries an attribute (state, event, meter, variable, trigger expression, ...) on the server.
    ///
    /// @param[in] query_type the kind of query, e.g. state, dstate, repeat, event, meter, label, variable, trigger
    /// @param[in] path_to_attribute the path to the node holding the attribute ('/' for the server itself)
    /// @param[in] attribute the attribute name, or the trigger expression; empty for state and dstate
    /// @param[in] evaluate only valid for query type 'variable': when true, the variable value is returned with
    ///                     all variable references (e.g. %VAR%) resolved, instead of as stored
    /// @return 0 on success; the reply is available via get_string()
    ///
    int query(const std::string& query_type,
              const std::string& path_to_attribute,
              const std::string& attribute,
              bool evaluate = false);

    ///
    /// @brief Creates, reads, updates or removes the Persona of a node.
    ///
    /// @param[in] op The operation, one of [create | read | update | remove].
    /// @param[in] path The absolute path of the node.
    /// @param[in] user The user of the Persona, for create and update; empty for read and remove.
    /// @return 0 on success, 1 on failure (see errorMsg()); for read, the reply (the lines persona=, effective= and
    ///         origin=) is available through get_string() (printed instead, from the command line).
    /// @throws std::runtime_error on failure, instead of returning 1, unless set_throw_on_error(false) was called.
    ///
    int persona(const std::string& op, const std::string& path, const std::string& user = "") const;

    int alter(const std::vector<std::string>& paths,
              const std::string& alterType, /* one of [ add | change | delete | set_flag | clear_flag ] */
              const std::string& attrType,
              const std::string& name  = "",
              const std::string& value = "") const;
    int alter(const std::string& path,
              const std::string& alterType, /* one of [ add | change | delete | set_flag | clear_flag ] */
              const std::string& attrType,
              const std::string& name  = "",
              const std::string& value = "") const;
    int alter_sort(const std::vector<std::string>& paths,
                   const std::string& sortable_attribute_name,
                   bool recursive = true) const;
    int alter_sort(const std::string& path, const std::string& sortable_attribute_name, bool recursive = true) const;

    int reloadwsfile() const;
    int reloadpasswdfile() const;
    int reloadcustompasswdfile() const;

    int group(const std::string& groupRequest) const;

    int logMsg(const std::string& msg) const;
    int new_log(const std::string& new_path = "") const;
    int getLog(int lastLines = 0) const;
    int clearLog() const;
    int flushLog() const;
    int get_log_path() const;

    int forceDependencyEval() const;

    /// The first is for use by CLI(Commend level interface), the other are for ecFlowview/Python
    int edit_script(const std::string& path_to_task,
                    const std::string& edit_type,
                    const std::string& path_to_script = "",
                    bool create_alias                 = false,
                    bool run                          = true) {
        return invoke(CtsApi::edit_script(path_to_task, edit_type, path_to_script, create_alias, run));
    }
    int edit_script_edit(const std::string& path_to_task);       // ecFlowview EDIT
    int edit_script_preprocess(const std::string& path_to_task); // ecFlowview PRE_PROCESS
    int edit_script_submit(const std::string& path_to_task, const NameValueVec& used_variables); // ecFlowview SUBMIT
    int edit_script_preprocess(const std::string& path_to_task,
                               const std::vector<std::string>& file_contents); // ecFlowview PRE_PROCESS USER File
    int edit_script_submit(const std::string& path_to_task,
                           const NameValueVec& used_variables,
                           const std::vector<std::string>& file_contents,
                           bool alias = false,
                           bool run   = true); // ecFlowview SUBMIT_FILE

    std::optional<Cmd_ptr> get_cmd_from_args(const CommandLine& cl) const;

    /**
     * @brief Check if the client is not retrying connecting to a different server to perform a given command.
     *
     * The client should not retry connecting to a different server when:
     * 1. It is in testing mode.
     * 2. It is executing a Ping command.
     * 3. The environment variable ECF_DENIED is set.
     * 4. It is executing any User command and the HostFile policy is set to "task".
     *
     * @return true if the command is not retrying connecting to a different server, false otherwise.
     */
    bool is_not_retrying(const ClientToServerCmd& cmd) const;

    const auto& changed_node_paths() const { return server_reply_.changed_nodes(); }

private:
    /**
     * @return 1 when command is selected; 0 if no command is selected (e.g. --help)
     * @throws std::runtime_error if the command could not be selected
     */
    int get_cmd_from_args(const CommandLine& cl, Cmd_ptr& cts_cmd) const;

    ///
    /// @brief Invokes a preconstructed command and resets the previous server error code.
    ///
    /// @param[in] command Preconstructed request; construction failures must be handled by the caller.
    /// @return Zero on success or one on failure when throwing is disabled.
    /// @throws ecf::CodedError for an unclassified or unknown server error when throwing is enabled.
    /// @throws ecf::FileHandlingError for a recognised file error when throwing is enabled.
    /// @throws ecf::GroupError for grouped child failures when throwing is enabled.
    /// @throws std::runtime_error for local failures when throwing is enabled.
    ///
    int invoke(const Cmd_ptr& command) const;

    int do_invoke_cmd(Cmd_ptr) const;

    ///
    /// @brief Replaces the error of a failed request by an explicit message when the request holds a command that the
    ///        server is too old to know (the persona command, alone or within a group).
    ///
    /// @details Over TCP, the version is read from the error of the server. Over HTTP, an older server closes the
    ///          connection without a reply: its version is then asked in one exchange of its own with the same
    ///          endpoint (no retry, no other host), which changes nothing, and the failed request is not sent again.
    ///          The reply and the diagnosis of the failed request are kept; only its error is replaced, when explained.
    ///
    /// @param[in] cts_cmd The request that failed.
    ///
    void explain_older_server(const Cmd_ptr& cts_cmd) const;

    /// Builds the message for a failed exchange, preferring the structured explanation over the
    /// raw transport message, and opening with the same prefix as every other failure report.
    std::string failure_message(const Cmd_ptr& cts_cmd, const std::exception& e) const;

    /// For clients that want to load an in-memory definition into the server.
    int load_in_memory_defs(const defs_ptr& clientDefs, bool force) const;
    std::string client_env_host_port() const;
    ///
    /// @brief Clears the connection diagnosis left by the previous request, here and in the reply.
    ///
    /// Called before the arguments of a request are checked, so that a request refused before it is sent reports no
    /// failure of the transport, rather than the failure of the previous request. The rest of the reply is kept, as
    /// the arguments of the request can refer to it (e.g. a path taken from changed_node_paths()).
    ///
    void reset_diagnosis() const;
    void check_child_parameters() const;

private:
    friend class RoundTripRecorder;
    friend class RequestLogger;

private:
#ifdef DEBUG
    inline static auto RETRY_CONNECTION_PERIOD = std::chrono::seconds{1};
    inline static auto NEXT_HOST_POLL_PERIOD   = 1;
#else
    inline static auto RETRY_CONNECTION_PERIOD = std::chrono::seconds{10};
    inline static auto NEXT_HOST_POLL_PERIOD   = 30;
#endif
    inline static auto CONNECTION_ATTEMPTS = 2u;

    mutable ClientEnvironment clientEnv_;
    // Important: the environment is loaded *once* upon construction. This *must* be before Client options
    mutable ClientOptions args_;       // Used for argument parsing & creating client request
    mutable ServerReply server_reply_; // stores the local defs, client_handle, & all server replies

    ///
    /// @brief The number of time to attempt to establish connection with the server.
    ///
    /// In practice, the number of (re)connection attempts is equal to connection_attempts_ - 1,
    /// since the first connection attempt is made immediately upon invocation.
    ///
    unsigned int connection_attempts_{CONNECTION_ATTEMPTS};

    ///
    /// @brief  The amount of time to wait before retrying to connect in case of failure.
    ///
    time_duration_t retry_connection_period_{RETRY_CONNECTION_PERIOD};

    mutable ecf::Protocol effective_protocol_{ecf::Protocol::Plain}; // transport used by the last request
    mutable ecf::ConnectionDiagnosis diagnosis_;                     // diagnosis of the last request

    mutable boost::posix_time::time_duration rtt_; // record latency for each cmd.
    mutable boost::posix_time::ptime start_time_;  // Used for time out and measuring latency

    bool on_error_throw_exception_{true};
    bool auto_sync_{false};
    bool test_{false};          // used in testing only
    bool testInterface_{false}; // used in testing only
};

// Allow logging and debug output of request round trip times
class RequestLogger {
public:
    RequestLogger(const RequestLogger&)                  = delete;
    const RequestLogger& operator=(const RequestLogger&) = delete;

    explicit RequestLogger(const ClientInvoker* ci);
    ~RequestLogger();
    void set_cts_cmd(Cmd_ptr cmd) { cmd_ = cmd; }

private:
    const ClientInvoker* ci_;
    Cmd_ptr cmd_;
};

class RoundTripRecorder {
public:
    RoundTripRecorder(const RoundTripRecorder&)                  = delete;
    const RoundTripRecorder& operator=(const RoundTripRecorder&) = delete;

    explicit RoundTripRecorder(const ClientInvoker* ci);
    ~RoundTripRecorder();

private:
    const ClientInvoker* ci_;
};
