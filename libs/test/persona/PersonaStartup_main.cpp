// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "ecflow/core/os/Privileges.hpp"

#if defined(__linux__)
    #include <unistd.h>
#endif

///
/// @brief A helper of the privileged Persona tests: runs the start-up checks of a server enabling Personas on its own
///        process, as the server does before listening.
///
/// @details With the argument --saved-uid=<id>, the helper first sets its saved user id, keeping its real and effective
///          ones, which needs CAP_SETUID in its effective set. Without a refusal, the capability lines and the line
///          NoNewPrivs of its own /proc/self/status are written, then the output of a command it starts through popen,
///          as a server running ECF_FETCH does, each prefixed with "self " or "popen ". The command is given by the
///          argument --popen=<command>; by default, it writes the same lines of its own status.
///
/// @param[in] argc The number of arguments.
/// @param[in] argv The arguments: the program, then optionally --saved-uid=<id> and --popen=<command>.
/// @return 0 when the checks pass and the command started through popen succeeds; 1 on a refusal, its reason written
///         to the standard error; 2 when the command cannot be started; 3 when it fails; 4 when the saved user id
///         cannot be set.
///
int main(int argc, char** argv) {
    std::string command = "grep -E '^(Cap|NoNewPrivs)' /proc/self/status";
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (const auto& arg : args) {
        const std::string saved = "--saved-uid=";
        const std::string popen = "--popen=";
        if (arg.rfind(saved, 0) == 0) {
#if defined(__linux__)
            if (::setresuid(-1, -1, static_cast<uid_t>(std::stoul(arg.substr(saved.size())))) != 0) {
                return 4;
            }
#endif
        }
        else if (arg.rfind(popen, 0) == 0) {
            command = arg.substr(popen.size());
        }
    }
    ecf::os::SystemPrivileges privileges;
    if (!ecf::os::run_startup_checks(privileges, std::cerr)) {
        return 1;
    }
    std::ifstream self("/proc/self/status");
    for (std::string line; std::getline(self, line);) {
        if (line.rfind("Cap", 0) == 0 || line.rfind("Uid", 0) == 0 || line.rfind("NoNewPrivs", 0) == 0) {
            std::cout << "self " << line << "\n";
        }
    }
    std::cout.flush();
    FILE* child = ::popen(command.c_str(), "r"); // NOLINT(bugprone-command-processor): the subject
    if (child == nullptr) {
        return 2;
    }
    std::array<char, 256> buffer{};
    while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), child) != nullptr) {
        std::cout << "popen " << buffer.data();
    }
    const int status = ::pclose(child);
    return status == 0 ? 0 : 3;
}
