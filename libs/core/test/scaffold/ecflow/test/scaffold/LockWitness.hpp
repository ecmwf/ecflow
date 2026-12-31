// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cerrno>
#include <fcntl.h>
#include <string>
#include <system_error>
#include <unistd.h>
#include <utility>

#include <sys/stat.h>

#include "ecflow/core/Filesystem.hpp"

namespace ecf::test::scaffold {

///
/// @brief Holds a lock file open, to tell whether that file was removed, even when another file takes its name.
///
/// Another test, or another job of the same user, can reserve a released port at once, and create a new lock file with
/// the same name; the open descriptor still refers to the original file.
///
class LockWitness {
public:
    ///
    /// @brief Opens the lock file, and records its identity.
    ///
    /// @param[in] path The lock file, which must exist
    /// @throws std::system_error when the file cannot be opened or queried.
    ///
    explicit LockWitness(fs::path path)
        : path_{std::move(path)},
          fd_{::open(path_.c_str(), O_RDONLY | O_CLOEXEC)} {
        if (fd_ == -1) {
            const int error = errno;
            throw std::system_error(error, std::generic_category(), "LockWitness: cannot open " + path_.string());
        }
        struct stat status{};
        if (::fstat(fd_, &status) != 0) {
            const int error = errno;
            ::close(fd_);
            throw std::system_error(error, std::generic_category(), "LockWitness: cannot query " + path_.string());
        }
        device_ = status.st_dev;
        inode_  = status.st_ino;
    }

    ///
    /// @brief Not copyable: each instance closes the descriptor it opened.
    ///
    LockWitness(const LockWitness&) = delete;

    ///
    /// @brief Not assignable: each instance closes the descriptor it opened.
    ///
    LockWitness& operator=(const LockWitness&) = delete;

    ///
    /// @brief Closes the original file; the lock file itself is never removed.
    ///
    ~LockWitness() { ::close(fd_); }

    ///
    /// @brief Returns whether the original lock file was removed.
    ///
    /// The open descriptor keeps the original file, and its identity, from being reused, so that a new lock file with
    /// the same name is told apart from it. The link count is not used: on NFS, an open file that is removed keeps a
    /// hidden name until it is closed.
    ///
    /// @return True when the name of the lock file no longer refers to the original file.
    /// @throws std::system_error when the name cannot be queried.
    ///
    [[nodiscard]] bool removed() const {
        struct stat status{};
        if (::lstat(path_.c_str(), &status) != 0) {
            const int error = errno;
            if (error == ENOENT) {
                return true;
            }
            throw std::system_error(error, std::generic_category(), "LockWitness: cannot query " + path_.string());
        }
        return status.st_dev != device_ || status.st_ino != inode_;
    }

private:
    fs::path path_;  ///< The name of the lock file
    int fd_;         ///< The descriptor holding the original file open
    dev_t device_{}; ///< The device of the original file
    ino_t inode_{};  ///< The inode of the original file, unique on its device
};

} // namespace ecf::test::scaffold
