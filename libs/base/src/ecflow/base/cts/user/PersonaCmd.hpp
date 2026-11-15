// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <string>

#include "ecflow/base/cts/user/UserCmd.hpp"

///
/// @brief Creates, reads, updates or removes the Persona of a node (ecflow_client --persona).
///
/// @details A read is a read command, which replies with the Persona of the node, its effective Persona and the path of
///          the node holding the latter, as three key=value lines. A create, an update or a remove is a write command.
///          Both are authorised by the existing access rules only. The arguments are checked when the command is
///          constructed by the client, and again by the server, which cannot rely on the client. Only the syntax of
///          the user is checked: the account database is not consulted.
///
class PersonaCmd final : public UserCmd {
public:
    ///
    /// @brief The operation requested.
    ///
    enum class Op { CREATE, READ, UPDATE, REMOVE };

    ///
    /// @brief Constructs the command, checking its arguments.
    ///
    /// @param[in] op The operation.
    /// @param[in] path The absolute path of the node.
    /// @param[in] user The user of the new Persona; required for create and update, and empty otherwise.
    /// @throws std::runtime_error if the operation is unknown, the path is not absolute, or the user is missing,
    ///         unexpected or not a valid user name.
    ///
    PersonaCmd(Op op, const std::string& path, const std::string& user = "");

    ///
    /// @brief Constructs a read of no path, as needed to register the command and to decode a request.
    ///
    PersonaCmd() = default;

    ///
    /// @brief Constructs the command without checking its arguments, as a request received from any client can be.
    ///
    /// @param[in] op The operation.
    /// @param[in] path The path of the node.
    /// @param[in] user The user, as given.
    /// @return The command; its arguments are checked by the server when it handles the request.
    ///
    static PersonaCmd make_unchecked(Op op, const std::string& path, const std::string& user);

    ///
    /// @brief Returns the name of an operation, as given on the command line.
    ///
    /// @param[in] op The operation.
    /// @return One of create, read, update and remove; "unknown" for a value outside the enumeration.
    ///
    static const char* to_string(Op op);

    ///
    /// @brief Returns the operation named on the command line.
    ///
    /// @param[in] name The name of the operation.
    /// @return The operation, or no value when @p name is not one of create, read, update and remove.
    ///
    static std::optional<Op> to_op(const std::string& name);

    ///
    /// @brief The value written by a read for an absent Persona or origin; never a valid user name.
    ///
    static constexpr const char* absent = "<n/a>";

    ///
    /// @brief Returns the first ecFlow version whose server supports this command.
    ///
    /// @return The version, as major.minor.patch.
    ///
    static const char* minimum_server_version();

    ///
    /// @brief Explains the error reported when this command is sent to a server older than the first version
    ///        supporting it.
    ///
    /// @details A server that cannot decode a request replies with a generic error, holding its version. The error is
    ///          explained only when that version precedes minimum_server_version(); any other error, including a
    ///          decoding error of a server supporting the command, is left as it is.
    ///
    /// @param[in] error The error reported for the request.
    /// @return An explicit message, holding @p error, for the decoding error of an older server; no value otherwise.
    ///
    static std::optional<std::string> explain_older_server(const std::string& error);

    ///
    /// @brief Explains the failure of a request to a server, given the version that server reports.
    ///
    /// @details Over HTTP, a server that cannot decode a request closes the connection without a reply: its version is
    ///          then asked separately (ServerVersionCmd, known to every version). The failure is explained only when
    ///          that version precedes minimum_server_version().
    ///
    /// @param[in] version The version reported by the server, as "<major>.<minor>.<patch>", possibly followed by more.
    /// @param[in] error The error reported for the request.
    /// @return An explicit message, holding @p error, for a server older than minimum_server_version(); no value
    ///         otherwise, including for a version that cannot be read.
    ///
    static std::optional<std::string> explain_older_server_version(const std::string& version,
                                                                   const std::string& error);

    ///
    /// @brief Returns the operation requested.
    ///
    Op op() const { return op_; }

    ///
    /// @brief Returns the path of the node, as given.
    ///
    const std::string& path() const { return path_; }

    ///
    /// @brief Returns the user of the new Persona, as given; empty for read and remove.
    ///
    const std::string& user() const { return user_; }

    ///
    /// @brief Returns whether the command changes the definitions, as decides its authorisation.
    ///
    /// @return false for read; true for every other operation, including a value outside the enumeration.
    ///
    bool isWrite() const override { return op_ != Op::READ; }

    using UserCmd::print;
    ///
    /// @brief Appends the command line of the request, followed by the requester, as logged.
    ///
    /// @param[in,out] os The text to append to.
    ///
    void print(std::string& os) const override;
    ///
    /// @brief Appends the command line of the request only, as within a group.
    ///
    /// @param[in,out] os The text to append to.
    ///
    void print_only(std::string& os) const override;
    ///
    /// @brief Returns whether a command is the same request: operation, path, user and requester.
    ///
    /// @param[in] rhs The other command.
    /// @return true if @p rhs is a PersonaCmd with the same operation, path, user and requester.
    ///
    bool equals(ClientToServerCmd* rhs) const override;

    ///
    /// @brief Authenticates the requester by the rules of every user command.
    ///
    /// @param[in] server The server receiving the request.
    /// @return The outcome of the authentication, with its reason.
    ///
    [[nodiscard]] ecf::authentication_t authenticate(AbstractServer& server) const override;
    ///
    /// @brief Authorises the request by the read or write access rules to its path, as decides isWrite().
    ///
    /// @param[in] context The context of the request being handled.
    /// @return The outcome of the authorisation, with its reason.
    ///
    [[nodiscard]] ecf::authorisation_t authorise(const ecf::RequestContext& context) const override;

    ///
    /// @brief Returns the name of the option, persona.
    ///
    const char* theArg() const override { return arg(); }

    ///
    /// @brief Registers the --persona option (multi-token: the operation, the path and the optional user).
    ///
    /// @param[in,out] desc The description the option is added to.
    ///
    void addOption(boost::program_options::options_description& desc) const override;

    ///
    /// @brief Creates the command from the parsed command line options.
    ///
    /// @param[out] cmd The created command.
    /// @param[in] vm The parsed options.
    /// @param[in] clientEnv The client environment.
    /// @throws std::runtime_error if the operation is unknown, the number of arguments does not match the operation,
    ///         or the arguments are invalid.
    ///
    void create(Cmd_ptr& cmd, boost::program_options::variables_map& vm, AbstractClientEnv* clientEnv) const override;

private:
    static const char* arg(); // used for argument parsing

    ///
    /// @brief Checks the request again, then reads or changes the Persona of the node.
    ///
    /// @param[in] as The server.
    /// @return For a read, a reply of its own holding the three lines; otherwise the generic success reply.
    /// @throws std::runtime_error if the request is malformed, the path does not name a suite, family or task, or the
    ///         node does not hold a Persona as the operation needs.
    ///
    STC_Cmd_ptr doHandleRequest(AbstractServer* as) const override;

    Op op_{Op::READ};
    std::string path_;
    std::string user_;

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/) {
        ar(cereal::base_class<UserCmd>(this), CEREAL_NVP(op_), CEREAL_NVP(path_), CEREAL_NVP(user_));
    }
};

std::ostream& operator<<(std::ostream& os, const PersonaCmd&);

CEREAL_FORCE_DYNAMIC_INIT(PersonaCmd)
