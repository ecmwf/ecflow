// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unistd.h>

#include <sys/stat.h>

#include "ecflow/core/Environment.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace ecf::test::scaffold {

///
/// @brief Owns a lock file on the filesystem, used by tests to reserve a resource (typically a TCP port) across
///        processes.
///
/// The lock file is created atomically, with an exclusive-create open, so that when several processes race to create
/// the same lock file exactly one of them succeeds. A check-then-create sequence would allow two processes to both
/// observe the file as absent and both claim the lock.
///
/// The lock file is removed when the owning instance is destroyed, unless ownership has been relinquished with
/// release().
///
/// @invariant While an instance owns a lock, path() names an existing regular file created by this process.
///
class LockFile {
public:
    ///
    /// @brief Resolves the directory in which lock files are stored.
    ///
    /// All test processes must agree on the same directory, so that a lock created by one process is visible to the
    /// others. The default is a directory of the user on the host, created when missing, which the C++, Python and Rust
    /// tests of every checkout share: the EcfPortLock of ecflow_test_util.py and the lock_directory of the Rust tests
    /// name the same one. The ECF_PORT_LOCK_DIR environment variable overrides it.
    ///
    /// The default is in /var/tmp, and not in /tmp nor in TMPDIR, which can be private to each job of a batch system.
    ///
    /// @return The lock directory
    /// @throws std::runtime_error if the default directory cannot be created, or is not safe to use
    ///
    static fs::path lock_directory() {
        if (auto path = ecf::environment::fetch("ECF_PORT_LOCK_DIR"); path) {
            return fs::path{path.value()};
        }
        const fs::path path = "/var/tmp/ecflow-test-port-locks-" + std::to_string(::getuid());
        ensure_private_directory(path);
        return path;
    }

    ///
    /// @brief Creates the given directory when it is missing, and checks that no other user can change its content.
    ///
    /// @param[in] path The path of the directory; its parent exists, and can be writable by every user
    /// @throws std::runtime_error if the directory cannot be created, or if @p path is not a directory (a symbolic link
    ///         is refused), belongs to another user, or is writable by the group or by others
    ///
    static void ensure_private_directory(const fs::path& path) {
        if (::mkdir(path.c_str(), S_IRWXU) != 0 && errno != EEXIST) {
            throw std::runtime_error("Unable to create the test port lock directory " + path.string() + ": " +
                                     std::strerror(errno));
        }
        struct stat st{};
        if (::lstat(path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != ::getuid() ||
            (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
            throw std::runtime_error("Unsafe test port lock directory: " + path.string());
        }
    }

    ///
    /// @brief Resolves the path of the lock file associated with the given port.
    ///
    /// @param[in] port The port, as text
    /// @return The path of the lock file, inside lock_directory()
    /// @throws std::runtime_error if the default lock directory cannot be created, or is not safe to use
    ///
    static fs::path port_lock_path(const std::string& port) { return lock_directory() / (port + ".lock"); }

    ///
    /// @brief Attempts to acquire the lock at the given path.
    ///
    /// @param[in] lock_file The path of the lock file
    /// @return A LockFile owning the created file, or std::nullopt if the lock file already exists or could not be
    ///         created (for example, due to permissions)
    ///
    static std::optional<LockFile> make_lock(const fs::path& lock_file) {
        if (create_file(lock_file, describe_current_test())) {
            return LockFile{lock_file};
        }
        return std::nullopt;
    }

    LockFile(const LockFile&)            = delete;
    LockFile& operator=(const LockFile&) = delete;

    ///
    /// @brief Transfers lock ownership; the moved-from instance no longer owns the lock file.
    ///
    LockFile(LockFile&& other) noexcept
        : lock_file_(other.release()) {}

    LockFile& operator=(LockFile&& other) noexcept {
        if (this != &other) {
            remove();
            lock_file_ = other.release();
        }
        return *this;
    }

    ~LockFile() { remove(); }

    ///
    /// @brief The path of the owned lock file, or an empty path when ownership has been relinquished.
    ///
    [[nodiscard]] const fs::path& path() const { return lock_file_; }

    ///
    /// @brief Relinquishes ownership of the lock file, which is kept on the filesystem.
    ///
    /// The caller becomes responsible for removing the lock file.
    ///
    /// @return The path of the lock file
    ///
    fs::path release() {
        fs::path released;
        std::swap(released, lock_file_);
        return released;
    }

private:
    ///
    /// @brief Takes ownership of a lock file that this process has just created.
    ///
    /// @param[in] lock_file The path of the lock file
    /// @throws ecf::test::Abort if there is no regular file at @p lock_file
    ///
    explicit LockFile(const fs::path& lock_file)
        : lock_file_(lock_file) {
        ECF_REQUIREM(fs::is_regular_file(lock_file_), {"There is no lock file at ", lock_file_});
    }

    ///
    /// @brief Removes the owned lock file, if any, and relinquishes ownership.
    ///
    /// Failures are reported, never thrown, since this is called from the destructor and from move assignment.
    ///
    void remove() {
        if (!lock_file_.empty()) {
            std::error_code ec;
            fs::remove(lock_file_, ec);
            if (ec) {
                std::cout << " *** Unable to remove lock file " << lock_file_ << " (" << ec.message() << ")"
                          << std::endl;
            }
            lock_file_.clear();
        }
    }

    ///
    /// @brief Creates the given lock file atomically, with the given content.
    ///
    /// The content identifies the creator of the lock file, so that a leftover lock file (for example, after a test
    /// run is killed) can be traced back to the test that created it.
    ///
    /// @param[in] path The lock file path
    /// @param[in] content The content written to the lock file
    /// @return true if the lock file was created by this call; false if it already exists, or could not be created
    ///
    static bool create_file(const fs::path& path, const std::string& content) {
        std::cout << " *** Attempting to create lock file: " << path << std::endl;
        int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd < 0) {
            if (errno == EEXIST) {
                std::cout << " *** Found an existing lock file! Giving up..." << std::endl;
            }
            else {
                std::cout << " *** Unable to create a lock file (" << std::strerror(errno) << ")! Giving up..."
                          << std::endl;
            }
            return false;
        }
        // The content is informational only; the lock is held by the existence of the file, so a short write is
        // reported but does not invalidate the lock
        for (const char* p = content.data(); p != content.data() + content.size();) {
            auto written = ::write(fd, p, static_cast<size_t>(content.data() + content.size() - p));
            if (written < 0) {
                if (errno == EINTR) {
                    continue; // interrupted by a signal before writing anything; retry
                }
                std::cout << " *** Unable to write lock file content (" << std::strerror(errno) << ")" << std::endl;
                break;
            }
            if (written == 0) {
                break; // no progress possible; keep the lock, with whatever content was written
            }
            p += written;
        }
        ::close(fd);
        std::cout << " *** Created lock file: " << path << std::endl;
        return true;
    }

    fs::path lock_file_{};
};

} // namespace ecf::test::scaffold
