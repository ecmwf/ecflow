// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <array>
#include <chrono>
#include <fcntl.h>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <unistd.h>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <sys/stat.h>

#include "InvokeServer.hpp"
#include "SCPort.hpp"
#include "ecflow/client/ClientEnvironment.hpp"
#include "ecflow/client/ClientInvoker.hpp"
#include "ecflow/core/CheckPt.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/Host.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/User.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(S_Client)

BOOST_AUTO_TEST_SUITE(T_PersonaCmd)

namespace {

// Custom users, authenticated by the custom password file; none of them is an account of the host
const std::string writer   = "ecfpersonawriter";   // write access
const std::string reader   = "ecfpersonareader";   // read access only (white list)
const std::string stranger = "ecfpersonastranger"; // no access (neither in the white list nor in PERMISSIONS)
const std::string limited  = "ecfpersonalimited";  // write access to the suite /open only (white list)

std::string as_content(const std::vector<std::string>& lines) {
    std::string content;
    for (const auto& line : lines) {
        content += line + "\n";
    }
    return content;
}

///
/// @brief The custom password file of a test server, authenticating the login and the custom users.
///
struct Credentials
{
    Host host;
    std::string port  = SCPort::next();
    std::string login = get_login_name();

    std::string passwd_content() const {
        std::vector<std::string> lines{"4.5.0"};
        for (const auto& user : {login, writer, reader, stranger, limited}) {
            lines.push_back(user + " " + host.name() + " " + port + " xxxx");
            lines.push_back(user + " localhost " + port + " xxxx");
        }
        return as_content(lines);
    }
};

std::string server_defs(ClientInvoker& client, const std::string& login) {
    client.set_user_name(login);
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    return ecf::as_string(*client.defs(), PrintStyle::MIGRATE);
}

/// Checks that the server accepts a read by the user, with the expected reply
void check_read(ClientInvoker& client, const std::string& user, const std::string& path, const std::string& expected) {
    client.set_user_name(user);
    BOOST_REQUIRE_MESSAGE(client.persona("read", path) == 0, user << " read " << path << ": " << client.errorMsg());
    BOOST_CHECK_EQUAL(client.get_string(), expected);
}

/// Checks that the server refuses the operation for the expected reason, leaving its definitions unchanged
void check_refused(ClientInvoker& client,
                   const std::string& login,
                   const std::string& user,
                   const std::string& op,
                   const std::string& path,
                   const std::string& value,
                   const std::string& expected_in_reason) {
    const std::string before = server_defs(client, login);
    client.set_user_name(user);
    BOOST_CHECK_MESSAGE(client.persona(op, path, value) == 1, "Expected " << user << " " << op << " to be refused");
    BOOST_CHECK_MESSAGE(client.errorMsg().find(expected_in_reason) != std::string::npos,
                        "Unexpected error for " << user << " " << op << ": " << client.errorMsg());
    BOOST_CHECK_EQUAL(server_defs(client, login), before);
}

/// Returns the server log
std::string server_log(ClientInvoker& client, const std::string& login) {
    client.set_user_name(login);
    BOOST_REQUIRE_MESSAGE(client.getLog() == 0, client.errorMsg());
    return client.get_string();
}

/// Returns the edit history of the node, one entry per line
std::vector<std::string> history_of(ClientInvoker& client, const std::string& login, const std::string& path) {
    client.set_user_name(login);
    BOOST_REQUIRE_MESSAGE(client.edit_history(path) == 0, client.errorMsg());
    return client.server_reply().get_string_vec();
}

/// Returns the number of entries of the edit history of the node that mention the Persona command
std::size_t persona_entries(ClientInvoker& client, const std::string& login, const std::string& path) {
    auto history = history_of(client, login, path);
    return std::count_if(history.begin(), history.end(), [](const std::string& entry) {
        return entry.find("--persona") != std::string::npos;
    });
}

/// Returns the Persona of a node of the server, or <n/a>
std::string persona_on_server(ClientInvoker& client, const std::string& login, const std::string& path) {
    client.set_user_name(login);
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    auto node = client.defs()->findAbsNode(path);
    BOOST_REQUIRE_MESSAGE(node, path);
    return node->get_persona() ? node->get_persona()->user() : std::string("<n/a>");
}

/// Returns whether the message flag of a node of the server is set
bool message_flag_on_server(ClientInvoker& client, const std::string& login, const std::string& path) {
    client.set_user_name(login);
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    auto node = client.defs()->findAbsNode(path);
    BOOST_REQUIRE_MESSAGE(node, path);
    return node->get_flag().is_set(ecf::Flag::MESSAGE);
}

/// Checks that the server refuses the group as a whole, leaving its definitions unchanged
void check_group_refused(ClientInvoker& client,
                         const std::string& login,
                         const std::string& user,
                         const std::string& group,
                         const std::string& expected_in_reason) {
    const std::string before = server_defs(client, login);
    client.set_user_name(user);
    BOOST_CHECK_MESSAGE(client.group(group) == 1, "Expected " << user << " --group=" << group << " to be refused");
    BOOST_CHECK_MESSAGE(client.errorMsg().find(expected_in_reason) != std::string::npos,
                        "Unexpected error for " << user << " --group=" << group << ": " << client.errorMsg());
    BOOST_CHECK_EQUAL(server_defs(client, login), before);
}

} // namespace

BOOST_AUTO_TEST_CASE(test_persona_operations_with_the_white_list) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_persona_operations_with_the_white_list ignored when HOST specified\n";
        return; // the password and white list files must be set up for the server
    }

    Credentials credentials;
    const auto& login = credentials.login;
    ecf::test::scaffold::WithTestFile passwd(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_custom_passwd_file(credentials.port)},
        credentials.passwd_content());
    ecf::test::scaffold::WithTestFile lists(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_lists_file(credentials.port)},
        as_content({"4.4.14", login, writer, "-" + reader, limited + " /open"}));
    ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", passwd.path().string());

    InvokeServer invokeServer("Client:: ...test_persona_operations_with_the_white_list", credentials.port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    client.set_user_name(login);

    defs_ptr defs = Defs::create();
    defs->add_suite("s")->add_family("f")->add_task("t");
    defs->add_suite("open")->add_family("f");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());

    // Each operation, by a user with write access; a user without an OS account is accepted (R-MOD-0050)
    check_read(client, writer, "/s/f/t", "persona=<n/a>\neffective=<n/a>\norigin=<n/a>");
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s", "ecfnosuchaccount1958") == 0, client.errorMsg());
    check_read(client, writer, "/s/f/t", "persona=<n/a>\neffective=ecfnosuchaccount1958\norigin=/s");
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("update", "/s", "alice") == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s/f/t", "bob") == 0, client.errorMsg());
    check_read(client, writer, "/s", "persona=alice\neffective=alice\norigin=/s");
    check_read(client, writer, "/s/f", "persona=<n/a>\neffective=alice\norigin=/s");
    check_read(client, writer, "/s/f/t", "persona=bob\neffective=bob\norigin=/s/f/t");
    BOOST_CHECK(server_defs(client, login).find("persona bob") != std::string::npos);
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("remove", "/s/f/t") == 0, client.errorMsg());
    check_read(client, writer, "/s/f/t", "persona=<n/a>\neffective=alice\norigin=/s");

    // Refusals of the server, reported to the client
    check_refused(client, login, writer, "create", "/s", "bob", "already");
    check_refused(client, login, writer, "remove", "/s/f", "", "no Persona");
    check_refused(client, login, writer, "read", "/s/nosuchnode", "", "Cannot find node");

    // Wrong credentials of a user with write access: the server refuses to authenticate the request
    for (const auto& [op, path, value] : std::initializer_list<std::tuple<std::string, std::string, std::string>>{
             {"read", "/s", ""}, {"create", "/s/f", "bob"}, {"update", "/s", "bob"}, {"remove", "/s", ""}}) {
        const std::string before = server_defs(client, login);
        client.set_user_name(writer);
        client.set_password("wrong");
        BOOST_CHECK_MESSAGE(client.persona(op, path, value) == 1, "Expected " << op << " to be refused");
        BOOST_CHECK_MESSAGE(client.errorMsg().find("Command not accepted") != std::string::npos &&
                                client.errorMsg().find("uthentication") != std::string::npos,
                            "Unexpected error for " << op << ": " << client.errorMsg());
        client.set_user_name(login); // reloads the password of the login
        BOOST_CHECK_EQUAL(server_defs(client, login), before);
    }

    // R-CMD-0300 and R-CMD-0310 with the white list: read needs read access, the changes write access
    check_read(client, reader, "/s/f", "persona=<n/a>\neffective=alice\norigin=/s");
    check_refused(client, login, reader, "create", "/s/f", "bob", "Insufficient permissions");
    check_refused(client, login, reader, "update", "/s", "bob", "Insufficient permissions");
    check_refused(client, login, reader, "remove", "/s", "", "Insufficient permissions");
    check_refused(client, login, stranger, "read", "/s", "", "Insufficient permissions");
    check_refused(client, login, stranger, "create", "/s/f", "bob", "Insufficient permissions");

    // R-CMD-0360 with the white list: within --group as when alone. A grouped change and a grouped read, its output
    // returned to the client
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.group("persona create /s/f charlie; persona read /s/f") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(client.get_string(), "persona=charlie\neffective=charlie\norigin=/s/f");
    BOOST_CHECK_EQUAL(persona_on_server(client, login, "/s/f"), "charlie");
    client.set_user_name(reader);
    BOOST_REQUIRE_MESSAGE(client.group("persona read /s/f") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(client.get_string(), "persona=charlie\neffective=charlie\norigin=/s/f");
    check_group_refused(client, login, reader, "persona update /s/f bob", "Insufficient permissions");
    check_group_refused(client, login, stranger, "persona read /s/f", "Insufficient permissions");
    // A group mixing an allowed change with a forbidden target is refused as a whole, before any command runs
    check_group_refused(
        client, login, limited, "persona create /open/f bob; persona update /s/f bob", "Insufficient permissions");
    BOOST_CHECK_EQUAL(persona_on_server(client, login, "/open/f"), "<n/a>");
    client.set_user_name(limited);
    BOOST_REQUIRE_MESSAGE(client.group("persona create /open/f bob") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(persona_on_server(client, login, "/open/f"), "bob");

    client.set_user_name(login);
}

BOOST_AUTO_TEST_CASE(test_persona_operations_with_permissions) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_persona_operations_with_permissions ignored when HOST specified\n";
        return; // the password file must be set up for the server
    }

    // No white list: the PERMISSIONS of the nodes apply
    Credentials credentials;
    const auto& login = credentials.login;
    ecf::test::scaffold::WithTestFile passwd(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_custom_passwd_file(credentials.port)},
        credentials.passwd_content());
    ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", passwd.path().string());

    InvokeServer invokeServer("Client:: ...test_persona_operations_with_permissions", credentials.port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    client.set_user_name(login);

    defs_ptr defs = Defs::create();
    auto s        = defs->add_suite("s");
    s->addVariable(Variable("PERMISSIONS", login + "," + writer));
    s->add_family("f");
    defs->add_suite("open")->add_family("f");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());

    // A user listed in PERMISSIONS reads and changes
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s/f", "alice") == 0, client.errorMsg());
    check_read(client, writer, "/s/f", "persona=alice\neffective=alice\norigin=/s/f");

    // A user not listed can neither read nor change, there
    check_refused(client, login, stranger, "read", "/s/f", "", "Insufficient permissions");
    check_refused(client, login, stranger, "create", "/s", "bob", "Insufficient permissions");
    check_refused(client, login, stranger, "update", "/s/f", "bob", "Insufficient permissions");
    check_refused(client, login, stranger, "remove", "/s/f", "", "Insufficient permissions");

    // ... but can on a suite without PERMISSIONS
    client.set_user_name(stranger);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/open/f", "bob") == 0, client.errorMsg());
    check_read(client, stranger, "/open/f", "persona=bob\neffective=bob\norigin=/open/f");

    // R-CMD-0360 with PERMISSIONS: within --group as when alone
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.group("persona update /s/f charlie; persona read /s/f") == 0, client.errorMsg());
    BOOST_CHECK_EQUAL(client.get_string(), "persona=charlie\neffective=charlie\norigin=/s/f");
    check_group_refused(client, login, stranger, "persona read /s/f", "Insufficient permissions");
    check_group_refused(
        client, login, stranger, "persona remove /open/f; persona remove /s/f", "Insufficient permissions");
    BOOST_CHECK_EQUAL(persona_on_server(client, login, "/open/f"), "bob");

    client.set_user_name(login);
}

BOOST_AUTO_TEST_CASE(test_persona_log_and_edit_history) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_persona_log_and_edit_history ignored when HOST specified\n";
        return; // the password file must be set up for the server
    }

    Credentials credentials;
    const auto& login = credentials.login;
    ecf::test::scaffold::WithTestFile passwd(
        ecf::test::scaffold::NamedTestFile{credentials.host.ecf_custom_passwd_file(credentials.port)},
        credentials.passwd_content());
    ecf::test::scaffold::WithTestEnvironmentVariable custom_passwd("ECF_CUSTOM_PASSWD", passwd.path().string());

    InvokeServer invokeServer("Client:: ...test_persona_log_and_edit_history", credentials.port);
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    client.set_user_name(login);
    defs_ptr defs = Defs::create();
    defs->add_suite("s")->add_family("f")->add_task("t");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());
    const std::size_t root_entries = persona_entries(client, login, "/");
    BOOST_REQUIRE(!message_flag_on_server(client, login, "/s"));
    BOOST_REQUIRE(!message_flag_on_server(client, login, "/s/f"));

    // R-CMD-0320 and R-CMD-0330: a change alone, recorded with the requester, the operation, the path and the user
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s", "alice") == 0, client.errorMsg());
    BOOST_CHECK(server_log(client, login).find("--persona=create /s alice :" + writer + "@") != std::string::npos);
    BOOST_REQUIRE_EQUAL(persona_entries(client, login, "/s"), 1U);
    BOOST_CHECK(history_of(client, login, "/s").back().find("--persona=create /s alice") != std::string::npos);
    BOOST_CHECK(message_flag_on_server(client, login, "/s"));

    // A read and a rejected request leave the history as it is
    check_read(client, writer, "/s", "persona=alice\neffective=alice\norigin=/s");
    check_refused(client, login, writer, "create", "/s", "bob", "already");
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s"), 1U);

    // An update to the same value is recorded
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("update", "/s", "alice") == 0, client.errorMsg());
    BOOST_CHECK(server_log(client, login).find("--persona=update /s alice :" + writer + "@") != std::string::npos);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s"), 2U);

    // Within a group: the change is logged and recorded on its node; the read of the group is recorded nowhere
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.group("persona create /s/f bob; persona read /s") == 0, client.errorMsg());
    const std::string log = server_log(client, login);
    BOOST_CHECK_MESSAGE(log.find("--persona=create /s/f bob; --persona=read /s :" + writer + "@") != std::string::npos,
                        log);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s/f"), 1U);
    BOOST_CHECK(message_flag_on_server(client, login, "/s/f"));
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s"), 2U);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/"), root_entries);

    // Within a group in which a later command is refused: the change is recorded, the refused command nowhere
    client.set_user_name(writer);
    BOOST_CHECK(client.group("persona update /s bob; persona remove /s/f/t") == 1);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s"), 3U);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s/f/t"), 0U);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/"), root_entries);

    // A removal
    client.set_user_name(writer);
    BOOST_REQUIRE_MESSAGE(client.persona("remove", "/s/f") == 0, client.errorMsg());
    BOOST_CHECK(server_log(client, login).find("--persona=remove /s/f :" + writer + "@") != std::string::npos);
    BOOST_CHECK_EQUAL(persona_entries(client, login, "/s/f"), 2U);

    client.set_user_name(login);
}

BOOST_AUTO_TEST_CASE(test_persona_change_is_written_by_the_next_checkpoint) {
    ECF_NAME_THIS_TEST();

    if (!ClientEnvironment::hostSpecified().empty()) {
        std::cout << "...Client:: ...test_persona_change_is_written_by_the_next_checkpoint ignored when HOST "
                     "specified\n";
        return; // the checkpoint file of the server must be local
    }

    // R-CMD-0340, in the checkpoint mode on time, with the shortest interval
    ecf::test::scaffold::WithTestEnvironmentVariable interval("ECF_CHECKINTERVAL", "1");
    // The checkpoint and its backup in a private directory of the test, whatever a configuration file says
    const auto directory      = ecf::test::scaffold::MakeDirectory{}.create();
    const std::string checkpt = (fs::absolute(directory.path()) / "persona.check").string();
    ecf::test::scaffold::WithTestEnvironmentVariable check("ECF_CHECK", checkpt);
    ecf::test::scaffold::WithTestEnvironmentVariable check_old("ECF_CHECKOLD", checkpt + ".b");
    InvokeServer invokeServer("Client:: ...test_persona_change_is_written_by_the_next_checkpoint", SCPort::next());
    BOOST_REQUIRE_MESSAGE(invokeServer.server_started(),
                          "Server failed to start on " << invokeServer.host() << ":" << invokeServer.port());

    ClientInvoker client(invokeServer.host(), invokeServer.port());
    client.set_throw_on_error(false);
    defs_ptr defs = Defs::create();
    defs->add_suite("s")->add_family("f")->add_task("t");
    BOOST_REQUIRE_MESSAGE(client.load(defs) == 0, client.errorMsg());
    // The mode is set explicitly, as a configuration file could select another; the periodic checkpoint runs while the
    // server runs, from its restart; the suite is not begun, so no job is submitted
    BOOST_REQUIRE_MESSAGE(client.checkPtDefs(ecf::CheckPt::ON_TIME, 1) == 0, client.errorMsg());
    BOOST_REQUIRE_MESSAGE(client.restartServer() == 0, client.errorMsg());

    // Each checkpoint is a new file, written aside and renamed into place: its identity tells one checkpoint from the
    // next
    using FileId = std::pair<dev_t, ino_t>;
    auto file_id = [](const std::string& path) -> std::optional<FileId> {
        struct stat st{};
        if (::stat(path.c_str(), &st) != 0) {
            return std::nullopt;
        }
        return FileId{st.st_dev, st.st_ino};
    };
    auto checkpoint_id = [&checkpt, &file_id]() { return file_id(checkpt); };

    // Waits until no checkpoint is written for longer than the interval, so that the next one follows the next change
    auto quiescent_checkpoint = [&checkpoint_id]() {
        auto id      = checkpoint_id();
        auto stable  = std::chrono::steady_clock::now();
        auto timeout = stable + std::chrono::seconds(20);
        while (std::chrono::steady_clock::now() - stable < std::chrono::milliseconds(2500)) {
            BOOST_REQUIRE_MESSAGE(std::chrono::steady_clock::now() < timeout, "The checkpoints never settle");
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (auto now = checkpoint_id(); now != id) {
                id     = now;
                stable = std::chrono::steady_clock::now();
            }
        }
        return id;
    };

    // Checks that the first checkpoint written after the given one gives each node the expected Persona. The file is
    // identified by the descriptor it is read from, not by its path. A new checkpoint renames the current one to the
    // backup, which keeps its identity: the backup must still be the given checkpoint, so that none was published
    // between it and the one read; and no other checkpoint may follow the one read for longer than the interval
    auto next_checkpoint_holds =
        [&checkpt, &checkpoint_id, &file_id](const std::optional<FileId>& before,
                                             const std::vector<std::pair<std::string, std::string>>& expected) {
            for (int attempt = 0; attempt < 100; ++attempt) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                const int fd = ::open(checkpt.c_str(), O_RDONLY);
                if (fd < 0) {
                    continue;
                }
                struct stat st{};
                std::string content;
                const bool read = ::fstat(fd, &st) == 0 && [&] {
                    std::array<char, 4096> buffer{};
                    for (ssize_t n = 0; (n = ::read(fd, buffer.data(), buffer.size())) != 0;) {
                        if (n < 0) {
                            return false;
                        }
                        content.append(buffer.data(), static_cast<std::size_t>(n));
                    }
                    return true;
                }();
                ::close(fd);
                BOOST_REQUIRE_MESSAGE(read, "Unable to read the checkpoint " << checkpt);
                const FileId read_id{st.st_dev, st.st_ino};
                if (before && read_id == *before) {
                    continue;
                }

                BOOST_CHECK_MESSAGE(
                    file_id(checkpt + ".b") == before,
                    "The backup is not the checkpoint before the change: another one was published between");

                Defs restored;
                std::string error, warning;
                BOOST_REQUIRE_MESSAGE(restored.restore_from_string(content, error, warning),
                                      "The next checkpoint does not parse: " << error);
                for (const auto& [path, user] : expected) {
                    auto node = restored.findAbsNode(path);
                    BOOST_CHECK_MESSAGE(node && node->get_persona() && node->get_persona()->user() == user,
                                        "The next checkpoint does not give " << path << " the Persona " << user << ":\n"
                                                                             << content);
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(2500));
                BOOST_CHECK_MESSAGE(checkpoint_id() == std::optional<FileId>(read_id),
                                    "Another checkpoint followed the one read: it may not have been the next one");
                return;
            }
            BOOST_ERROR("No checkpoint written after the change in " << checkpt);
        };

    // A change alone reaches the next checkpoint
    auto before = quiescent_checkpoint();
    BOOST_REQUIRE_MESSAGE(before, "No checkpoint before the change");
    BOOST_REQUIRE_MESSAGE(client.persona("create", "/s", "alice") == 0, client.errorMsg());
    next_checkpoint_holds(before, {{"/s", "alice"}});

    // A change within a group in which a later command fails: the change is kept, and reaches the next checkpoint
    before = quiescent_checkpoint();
    BOOST_REQUIRE_MESSAGE(before, "No checkpoint before the change");
    BOOST_CHECK(client.group("persona create /s/f bob; persona remove /s/f/t") == 1);
    BOOST_CHECK_MESSAGE(client.errorMsg().find("no Persona") != std::string::npos, client.errorMsg());
    next_checkpoint_holds(before, {{"/s", "alice"}, {"/s/f", "bob"}});
    BOOST_REQUIRE_MESSAGE(client.getDefs() == 0, client.errorMsg());
    BOOST_REQUIRE(client.defs()->findAbsNode("/s/f")->get_persona());
    BOOST_CHECK_EQUAL(client.defs()->findAbsNode("/s/f")->get_persona()->user(), "bob");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
