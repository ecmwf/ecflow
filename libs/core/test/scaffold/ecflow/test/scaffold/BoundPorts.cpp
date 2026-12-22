// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/test/scaffold/BoundPorts.hpp"

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#if defined(__APPLE__)
    #include <libproc.h>

    #include <arpa/inet.h>
    #include <sys/proc_info.h>
    #include <sys/socket.h>
#endif

namespace ecf::test::scaffold {

namespace {

enum class Protocol { TCP, UDP };

#if defined(__APPLE__)

[[noreturn]] void refuse(const std::string& what) {
    throw std::runtime_error("The ports of a process cannot be read: " + what + ": " + std::strerror(errno));
}

std::set<int> ports_of(int pid, Protocol protocol) {
    // The first call returns the size of the table, with room for files opened meanwhile; a table that fills it may be
    // incomplete, and is read again with more room
    errno    = 0;
    int size = ::proc_pidinfo(pid, PROC_PIDLISTFDS, 0, nullptr, 0);
    std::vector<proc_fdinfo> files;
    for (int used = size; size > 0 && used == size;) {
        size *= 2;
        files.resize(static_cast<std::size_t>(size) / sizeof(proc_fdinfo));
        errno = 0;
        used  = ::proc_pidinfo(pid, PROC_PIDLISTFDS, 0, files.data(), size);
        if (used <= 0) {
            size = used;
            break;
        }
        files.resize(static_cast<std::size_t>(used) / sizeof(proc_fdinfo));
    }
    if (size <= 0) {
        if (errno == ESRCH || errno == 0) {
            return {}; // the process has exited, or has no open file
        }
        refuse("proc_pidinfo");
    }

    std::set<int> ports;
    for (const auto& file : files) {
        socket_fdinfo info{};
        if (file.proc_fdtype != PROX_FDTYPE_SOCKET) {
            continue;
        }
        if (::proc_pidfdinfo(pid, file.proc_fd, PROC_PIDFDSOCKETINFO, &info, sizeof(info)) !=
            static_cast<int>(sizeof(info))) {
            if (errno == ESRCH) {
                return {}; // the process has exited
            }
            if (errno == EBADF) {
                continue; // closed meanwhile
            }
            refuse("proc_pidfdinfo");
        }
        // NOLINTBEGIN(cppcoreguidelines-pro-type-union-access): the system describes a socket by a union
        const auto& socket = info.psi;
        int port           = 0;
        if (protocol == Protocol::TCP && socket.soi_kind == SOCKINFO_TCP &&
            socket.soi_proto.pri_tcp.tcpsi_state == TSI_S_LISTEN) {
            port = socket.soi_proto.pri_tcp.tcpsi_ini.insi_lport;
        }
        else if (protocol == Protocol::UDP && socket.soi_kind == SOCKINFO_IN && socket.soi_type == SOCK_DGRAM) {
            port = socket.soi_proto.pri_in.insi_lport;
        }
        // NOLINTEND(cppcoreguidelines-pro-type-union-access)
        if (port != 0) {
            ports.insert(ntohs(static_cast<std::uint16_t>(port)));
        }
    }
    return ports;
}

#elif defined(__linux__)

// Returns true only when the process is known to be gone, or to have exited without being waited for yet
bool has_exited(const std::filesystem::path& process) {
    std::error_code error;
    if (!std::filesystem::exists(process, error)) {
        return !error; // an error says nothing about the process
    }
    // The state follows the name of the program, which is in parentheses and can itself hold any character
    std::ifstream in(process / "stat");
    std::ostringstream content;
    content << in.rdbuf(); // a read error, as when the process goes meanwhile, leaves the content without the state
    const std::string record = content.str();
    const auto name_end      = record.rfind(')');
    if (name_end == std::string::npos || name_end + 2 >= record.size()) {
        return !std::filesystem::exists(process, error) && !error;
    }
    return record[name_end + 2] == 'Z' || record[name_end + 2] == 'X';
}

// Throws std::runtime_error when anything cannot be read, also because the process exits meanwhile
std::set<int> inspect(const std::filesystem::path& process, Protocol protocol) {

    // Each socket of the process is a link such as `socket:[12345]`, which holds its inode
    std::set<std::string> inodes;
    std::error_code error;
    for (std::filesystem::directory_iterator file(process / "fd", error), end; !error && file != end;
         file.increment(error)) {
        std::error_code unread;
        const auto target = std::filesystem::read_symlink(file->path(), unread).string();
        if (unread == std::errc::no_such_file_or_directory) {
            continue; // closed meanwhile
        }
        if (unread) {
            throw std::runtime_error("Cannot read " + file->path().string() + ": " + unread.message());
        }
        const std::string prefix = "socket:[";
        if (target.compare(0, prefix.size(), prefix) == 0) {
            inodes.insert(target.substr(prefix.size(), target.size() - prefix.size() - 1));
        }
    }
    if (error) {
        throw std::runtime_error("Cannot read " + (process / "fd").string() + ": " + error.message());
    }

    // Each table has a line per socket: number, local address and port in hexadecimal, remote address, state, queues,
    // timer, retransmissions, user, timeout, inode
    std::set<int> ports;
    const std::string name = protocol == Protocol::TCP ? "tcp" : "udp";
    for (const auto& table : {name, name + "6"}) {
        const auto path = process / "net" / table;
        if (table != name && !std::filesystem::exists(path)) {
            continue; // the system has no IPv6
        }
        std::ifstream in(path);
        std::string line;
        if (!std::getline(in, line)) { // the header
            throw std::runtime_error("Cannot read " + path.string());
        }
        while (std::getline(in, line)) {
            std::istringstream fields(line);
            std::string number, local, remote, state, queues, timer, retransmissions, user, timeout, inode;
            fields >> number >> local >> remote >> state >> queues >> timer >> retransmissions >> user >> timeout >>
                inode;
            if (!fields) {
                throw std::runtime_error("Unexpected line in " + path.string() + ": " + line);
            }
            const bool listens = protocol == Protocol::UDP || state == "0A";
            if (listens && inodes.count(inode) != 0) {
                if (const int port = std::stoi(local.substr(local.rfind(':') + 1), nullptr, 16); port != 0) {
                    ports.insert(port);
                }
            }
        }
        if (in.bad()) {
            throw std::runtime_error("Cannot read " + path.string() + " to its end");
        }
    }
    return ports;
}

std::set<int> ports_of(int pid, Protocol protocol) {
    const auto process = std::filesystem::path("/proc") / std::to_string(pid);
    try {
        return inspect(process, protocol);
    }
    catch (const std::runtime_error&) {
        if (has_exited(process)) {
            return {};
        }
        throw;
    }
}

#else

std::set<int> ports_of(int, Protocol) {
    throw std::runtime_error("The ports of a process can be read on Linux and macOS only");
}

#endif

} // namespace

std::set<int> listening_tcp_ports(int pid) {
    return ports_of(pid, Protocol::TCP);
}

std::set<int> bound_udp_ports(int pid) {
    return ports_of(pid, Protocol::UDP);
}

} // namespace ecf::test::scaffold
