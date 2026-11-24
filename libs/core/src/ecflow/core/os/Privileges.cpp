// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/os/Privileges.hpp"

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unistd.h>

#include <sys/stat.h>

#if defined(__linux__)
    #include <linux/capability.h>
    #include <sys/prctl.h>
    #include <sys/syscall.h>
    #include <sys/xattr.h>
#elif defined(__APPLE__)
    #include <sys/acl.h>

    #include <mach-o/dyld.h>
#endif

namespace ecf::os {

namespace {

#if defined(__linux__)

constexpr std::uint32_t identity_capabilities = (1U << CAP_SETUID) | (1U << CAP_SETGID); // both below 32

struct CapabilitySets
{
    __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
    std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> data{};
};

CapabilitySets get_capabilities() {
    CapabilitySets sets;
    if (::syscall(SYS_capget, &sets.header, sets.data.data()) != 0) {
        throw std::runtime_error(std::string("could not read the capabilities of the server: ") + std::strerror(errno));
    }
    return sets;
}

void set_capabilities(CapabilitySets& sets, const char* what) {
    if (::syscall(SYS_capset, &sets.header, sets.data.data()) != 0) {
        throw std::runtime_error(std::string("could not ") + what + ": " + std::strerror(errno));
    }
}

#endif

// Whether the executable carries an extended access control list (POSIX ACL on Linux, extended ACL on macOS)
bool has_extended_acl(const std::string& path) {
#if defined(__linux__)
    // A POSIX access control list, or an NFSv4 one on such a file system
    for (const auto* name : {"system.posix_acl_access", "system.nfs4_acl"}) {
        errno = 0;
        if (::getxattr(path.c_str(), name, nullptr, 0) >= 0) {
            return true;
        }
        if (errno != ENODATA && errno != ENOTSUP) {
            throw std::runtime_error("its access control list cannot be inspected: " +
                                     std::string(std::strerror(errno)));
        }
    }
    return false;
#elif defined(__APPLE__)
    errno     = 0;
    acl_t acl = ::acl_get_file(path.c_str(), ACL_TYPE_EXTENDED);
    if (acl != nullptr) {
        ::acl_free(acl);
        return true;
    }
    if (errno != ENOENT) {
        throw std::runtime_error("its access control list cannot be inspected: " + std::string(std::strerror(errno)));
    }
    return false;
#else
    throw std::runtime_error("its access control list cannot be inspected on this platform");
#endif
}

std::string executable_path() {
#if defined(__linux__)
    return "/proc/self/exe";
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    ::_NSGetExecutablePath(nullptr, &size);
    std::string path(size, '\0');
    if (::_NSGetExecutablePath(path.data(), &size) != 0) {
        throw std::runtime_error("its path cannot be found");
    }
    path.resize(std::strlen(path.c_str()));
    return path;
#else
    throw std::runtime_error("its path cannot be found on this platform");
#endif
}

} // namespace

bool SystemPrivileges::is_linux() const {
#if defined(__linux__)
    return true;
#else
    return false;
#endif
}

UserIds SystemPrivileges::user_ids() const {
#if defined(__linux__)
    uid_t real = 0, effective = 0, saved = 0;
    if (::getresuid(&real, &effective, &saved) != 0) {
        // Never approximated on Linux: a saved user id of 0 would go unnoticed
        throw std::runtime_error(std::string("the user ids of the server cannot be read: ") + std::strerror(errno));
    }
    return UserIds{real, effective, saved};
#else
    // Without getresuid (macOS), the saved user id is that of the last exec: the effective one at start-up; such a
    // platform is refused before the user ids are checked
    return UserIds{::getuid(), ::geteuid(), ::geteuid()};
#endif
}

GroupIds SystemPrivileges::group_ids() const {
#if defined(__linux__)
    gid_t real = 0, effective = 0, saved = 0;
    if (::getresgid(&real, &effective, &saved) != 0) {
        throw std::runtime_error(std::string("the group ids of the server cannot be read: ") + std::strerror(errno));
    }
    return GroupIds{real, effective, saved};
#else
    return GroupIds{::getgid(), ::getegid(), ::getegid()};
#endif
}

std::vector<gid_t> SystemPrivileges::supplementary_groups() const {
    const int count = ::getgroups(0, nullptr);
    if (count < 0) {
        throw std::runtime_error(std::string("the groups of the server cannot be read: ") + std::strerror(errno));
    }
    std::vector<gid_t> groups(static_cast<std::size_t>(count) + 1);
    const int read = ::getgroups(static_cast<int>(groups.size()), groups.data());
    if (read < 0) {
        throw std::runtime_error(std::string("the groups of the server cannot be read: ") + std::strerror(errno));
    }
    groups.resize(static_cast<std::size_t>(read));
    return groups;
}

void SystemPrivileges::forbid_privilege_gain() {
#if defined(__linux__)
    if (::prctl(static_cast<unsigned long>(PR_SET_NO_NEW_PRIVS), 1UL, 0UL, 0UL, 0UL) != 0) {
        throw std::runtime_error(std::string("could not set no_new_privs: ") + std::strerror(errno));
    }
#else
    throw std::runtime_error("no_new_privs is not supported on this platform");
#endif
}

bool SystemPrivileges::privilege_gain_forbidden() const {
#if defined(__linux__)
    const int set = ::prctl(static_cast<unsigned long>(PR_GET_NO_NEW_PRIVS), 0UL, 0UL, 0UL, 0UL);
    if (set < 0) {
        throw std::runtime_error(std::string("no_new_privs cannot be read: ") + std::strerror(errno));
    }
    return set == 1;
#else
    return false;
#endif
}

bool SystemPrivileges::identity_capabilities_permitted() const {
#if defined(__linux__)
    try {
        return (get_capabilities().data.at(0).permitted & identity_capabilities) == identity_capabilities;
    }
    catch (const std::runtime_error&) {
        return false;
    }
#else
    return false;
#endif
}

ExecutableAttributes SystemPrivileges::executable() const {
    const std::string path = executable_path();
    struct stat info{};
    if (::stat(path.c_str(), &info) != 0) {
        throw std::runtime_error(std::string("it cannot be inspected: ") + std::strerror(errno));
    }
    ExecutableAttributes attributes;
    attributes.path  = path;
    attributes.owner = info.st_uid;
    attributes.mode  = info.st_mode;
#if defined(__linux__)
    errno = 0;
    if (::getxattr(path.c_str(), "security.capability", nullptr, 0) >= 0) {
        attributes.file_capabilities = true;
    }
    else if (errno != ENODATA && errno != ENOTSUP) {
        throw std::runtime_error(std::string("its file capabilities cannot be inspected: ") + std::strerror(errno));
    }
#endif
    attributes.extended_acl = has_extended_acl(path);
    return attributes;
}

void SystemPrivileges::raise_identity_capabilities() {
#if defined(__linux__)
    auto sets = get_capabilities();
    if ((sets.data.at(0).permitted & identity_capabilities) != identity_capabilities) {
        throw std::runtime_error("CAP_SETUID and CAP_SETGID are not permitted to the server");
    }
    sets.data.at(0).effective |= identity_capabilities;
    set_capabilities(sets, "raise CAP_SETUID and CAP_SETGID");
#else
    throw std::runtime_error("capabilities are not supported on this platform");
#endif
}

void SystemPrivileges::clear_inherited_capabilities() {
#if defined(__linux__)
    if (::prctl(static_cast<unsigned long>(PR_CAP_AMBIENT),
                static_cast<unsigned long>(PR_CAP_AMBIENT_CLEAR_ALL),
                0UL,
                0UL,
                0UL) != 0) {
        throw std::runtime_error(std::string("could not clear the ambient capabilities: ") + std::strerror(errno));
    }
    auto sets = get_capabilities();
    for (auto& set : sets.data) {
        set.inheritable = 0;
    }
    set_capabilities(sets, "clear the inheritable capabilities");
#else
    throw std::runtime_error("capabilities are not supported on this platform");
#endif
}

bool SystemPrivileges::inherited_capabilities_empty() const {
#if defined(__linux__)
    for (const auto& set : get_capabilities().data) {
        if (set.inheritable != 0) {
            return false;
        }
    }
    // Up to the last capability of the running kernel, which refuses a later one with EINVAL; 64 bounds the loop, the
    // sets having 64 bits
    for (unsigned long cap = 0; cap < 64; ++cap) {
        const int set = ::prctl(static_cast<unsigned long>(PR_CAP_AMBIENT),
                                static_cast<unsigned long>(PR_CAP_AMBIENT_IS_SET),
                                cap,
                                0UL,
                                0UL);
        if (set == 1) {
            return false;
        }
        if (set < 0) {
            if (errno == EINVAL && cap > 0) {
                return true; // beyond the last capability of the kernel
            }
            throw std::runtime_error(std::string("the ambient capabilities of the server cannot be read: ") +
                                     std::strerror(errno));
        }
    }
    return true;
#else
    return false;
#endif
}

std::optional<std::string> check_executable(const ExecutableAttributes& executable, uid_t server_uid) {
    const std::string what = "the executable " + executable.path;
    if ((static_cast<unsigned>(executable.mode) & static_cast<unsigned>(S_ISUID | S_ISGID)) != 0U) {
        return what + " is set-user-ID or set-group-ID";
    }
    if (executable.owner != 0 && executable.owner != server_uid) {
        return what + " belongs to another account than root and the server account";
    }
    if (executable.file_capabilities) {
        if ((static_cast<unsigned>(executable.mode) & static_cast<unsigned>(S_IXGRP | S_IXOTH)) != 0U) {
            return what + " carries file capabilities and can be executed by other accounts than its owner";
        }
        if (executable.extended_acl) {
            return what + " carries file capabilities and an extended access control list";
        }
    }
    return std::nullopt;
}

std::optional<std::string> check_startup_privileges(Privileges& privileges) {
    if (!privileges.is_linux()) {
        return std::string("Personas are supported on Linux only");
    }
    UserIds ids{};
    try {
        ids = privileges.user_ids();
    }
    catch (const std::exception& e) {
        return std::string(e.what());
    }
    for (const auto& [name, id] : {std::pair<const char*, uid_t>{"real", ids.real},
                                   std::pair<const char*, uid_t>{"effective", ids.effective},
                                   std::pair<const char*, uid_t>{"saved", ids.saved}}) {
        if (id == 0) {
            return std::string("the ") + name + " user id is 0: the server must not run as root";
        }
    }
    if (ids.real != ids.effective || ids.real != ids.saved) {
        return "the real, effective and saved user ids differ (" + std::to_string(ids.real) + ", " +
               std::to_string(ids.effective) + ", " + std::to_string(ids.saved) +
               "): the server must run as one account";
    }
    GroupIds groups{};
    try {
        groups = privileges.group_ids();
    }
    catch (const std::exception& e) {
        return std::string(e.what());
    }
    if (groups.real != groups.effective || groups.real != groups.saved) {
        return "the real, effective and saved group ids differ (" + std::to_string(groups.real) + ", " +
               std::to_string(groups.effective) + ", " + std::to_string(groups.saved) +
               "): the server must run as one account";
    }
    if (groups.real == 0) {
        return std::string("the group id is 0: the commands run without a Persona would hold the group of root");
    }
    if (!privileges.identity_capabilities_permitted()) {
        return std::string("CAP_SETUID and CAP_SETGID are not both in the permitted capability set of the server");
    }
    try {
        if (auto refused = check_executable(privileges.executable(), ids.effective); refused) {
            return refused;
        }
    }
    catch (const std::exception& e) {
        return std::string("the executable of the server is refused: ") + e.what();
    }
    try {
        privileges.raise_identity_capabilities();
        privileges.clear_inherited_capabilities();
        if (!privileges.inherited_capabilities_empty()) { // throws when they cannot be read
            return std::string("the ambient and inheritable capability sets are not empty after clearing them");
        }
        privileges.forbid_privilege_gain();
        if (!privileges.privilege_gain_forbidden()) { // throws when it cannot be read
            return std::string("no_new_privs is not set after setting it");
        }
    }
    catch (const std::exception& e) {
        return std::string(e.what());
    }
    return std::nullopt;
}

bool run_startup_checks(Privileges& privileges, std::ostream& error) {
    if (const auto refused = check_startup_privileges(privileges); refused) {
        error << "Personas are enabled, but the server cannot run commands as Personas safely: " << *refused << "\n";
        return false;
    }
    return true;
}

} // namespace ecf::os
