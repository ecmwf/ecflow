// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/os/AccountDatabase.hpp"

#include <cstring>
#include <grp.h> // getgrouplist on some platforms
#include <pwd.h>
#include <stdexcept>
#include <unistd.h>

#include "ecflow/core/os/AccountLookup.hpp"

namespace ecf::os {

namespace {

std::size_t initial_buffer_size(int name) {
    long size = ::sysconf(name);
    return size > 0 ? std::min(static_cast<std::size_t>(size), detail::max_lookup_buffer_size) : std::size_t{16384};
}

} // namespace

std::optional<Account> SystemAccountDatabase::find_user(const std::string& name) const {
    passwd entry{};
    passwd* result = nullptr;
    std::vector<char> buffer(initial_buffer_size(_SC_GETPW_R_SIZE_MAX));
    int error = detail::lookup_with_growing_buffer(functions_.getpwnam_r, name, entry, result, buffer);
    if (result == nullptr) {
        if (detail::is_not_found(error)) {
            return std::nullopt;
        }
        throw std::runtime_error("Could not look up the user '" + name + "': " + std::strerror(error));
    }
    return Account{result->pw_name, result->pw_uid, result->pw_gid, result->pw_dir, result->pw_shell};
}

std::vector<gid_t> SystemAccountDatabase::groups_of(const Account& account) const {
    // macOS declares getgrouplist with int identifiers, holding every gid_t as its signed representation (e.g. the gid
    // 4294967294 of nobody is -2): the identifiers are converted both ways, without restriction
    return detail::list_groups<group_id_t>(functions_.getgrouplist, account.name, account.gid);
}

} // namespace ecf::os
