// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "ecflow/base/cts/user/UserCmd.hpp"

// The group command allows a series of commands to be executed:
//
// Client---(GroupCTSCmd)---->Server-----(GroupSTCCmd | StcCmd(OK) | Error )--->client:
//
// If client->server contains GetDefs cmd and log file commands, then a group
// command will be created for returning to the client
//
// If group command contains multiple [ CtsNodeCmd(GET) | LogCmd --get ] commands then
// all the results are returned back to the client, HOWEVER when client calls
// Cmd::defs() | Cmd::get_string() only the first data is returned.
//
class GroupCTSCmd final : public UserCmd {
public:
    ///
    /// @brief Creates a group command from a ';'-separated series of commands.
    ///
    /// Each sub-command is parsed on its own, with the same options and rules as on the command line; the
    /// leading '--' of a sub-command is optional, and an option of the sub-command (such as --evaluate) may
    /// follow its arguments.
    ///
    /// @param[in] list_of_commands the sub-commands, separated by ';'
    /// @param[in] clientEnv the client environment
    /// @throws std::runtime_error when a sub-command is not recognised or rejects its arguments
    ///
    GroupCTSCmd(const std::string& list_of_commands, AbstractClientEnv* clientEnv);
    explicit GroupCTSCmd(Cmd_ptr cmd)
        : cli_(false) {
        addChild(cmd);
    }
    GroupCTSCmd() = default;

    bool isWrite() const override;
    bool cmd_updates_defs() const override;

    void set_identity(ecf::Identity identity) override;

    PrintStyle::Type_t show_style() const override;
    bool get_cmd() const override;
    bool task_cmd() const override;
    bool terminate_cmd() const override;
    bool why_cmd(std::string&) const override;
    bool group_cmd() const override { return true; }

    void set_client_handle(int client_handle) const override; // used in group sync with client register

    using UserCmd::print;
    void print(std::string&) const override;
    std::string print_short() const override;
    bool equals(ClientToServerCmd*) const override;

    [[nodiscard]] ecf::authentication_t authenticate(AbstractServer& server) const override;
    [[nodiscard]] ecf::authorisation_t authorise(const ecf::RequestContext& context) const override;

    void addChild(const Cmd_ptr& childCmd);
    const std::vector<Cmd_ptr>& cmdVec() const { return cmdVec_; }

    const char* theArg() const override { return arg(); }
    void addOption(boost::program_options::options_description& desc) const override;
    void create(Cmd_ptr& cmd, boost::program_options::variables_map& vm, AbstractClientEnv* clientEnv) const override;

    void add_edit_history(Defs*) const override;

private:
    static const char* arg(); // used for argument parsing

    void setup_user_authentification(const std::string& user, const std::string& passwd) override;
    bool setup_user_authentification(AbstractClientEnv&) override;
    void setup_user_authentification() override;

    ///
    /// @copydoc ClientToServerCmd::doHandleRequest
    ///
    /// Coded child failures retain their numeric classification in independent response snapshots.
    ///
    STC_Cmd_ptr doHandleRequest(AbstractServer*) const override;
    void cleanup() override; // cleanup all children

private:
    std::vector<Cmd_ptr> cmdVec_;
    bool cli_{true};

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar, std::uint32_t const /*version*/) {
        ar(cereal::base_class<UserCmd>(this), CEREAL_NVP(cmdVec_), CEREAL_NVP(cli_));
    }
};

std::ostream& operator<<(std::ostream& os, const GroupCTSCmd&);

CEREAL_FORCE_DYNAMIC_INIT(GroupCTSCmd)
