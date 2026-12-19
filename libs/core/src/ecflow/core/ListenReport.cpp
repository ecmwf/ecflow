// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/core/ListenReport.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unistd.h>
#include <utility>

#include <sys/stat.h>

namespace ecf {

namespace {

// The content of the report of the given process listening on the given port
std::string content(pid_t pid, int port) {
    return std::to_string(pid) + ' ' + std::to_string(port) + '\n';
}

// Writes the whole content to the descriptor, retrying on interruption; returns 0, or the error
int write_all(int fd, const std::string& text) {
    std::size_t written = 0;
    while (written < text.size()) {
        const auto n = ::write(fd, text.data() + written, text.size() - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return errno;
        }
        written += static_cast<std::size_t>(n);
    }
    return 0;
}

// The description of the given error number
std::string describe(int error) {
    return std::error_code(error, std::generic_category()).message();
}

// Creates, exclusively, a temporary file next to the report, whose name is drawn at random; returns its descriptor
// and its name. An existing entry at a drawn name (a file, or a symbolic link) is never opened: another name is drawn.
std::pair<int, std::string> create_temporary(const fs::path& file) {
    constexpr int attempts = 100;
    std::random_device device;
    std::mt19937_64 generator{(static_cast<std::uint64_t>(device()) << 32U) ^ device() ^
                              static_cast<std::uint64_t>(::getpid())};
    std::uniform_int_distribution<std::uint64_t> distribution;
    int error = 0;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        auto name    = file.string() + "." + std::to_string(distribution(generator)) + ".tmp";
        const int fd = ::open(name.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (fd >= 0) {
            return {fd, std::move(name)};
        }
        error = errno;
        if (error != EEXIST) {
            break;
        }
    }
    throw std::runtime_error("Failed to write the listen report " + file.string() + ": " + describe(error));
}

} // namespace

ListenReport::ListenReport(fs::path file, int port)
    : port_{port} {
    if (file.empty()) {
        throw std::runtime_error("Failed to write the listen report: no file given");
    }
    // Absolute, so that the report is still found on destruction after a change of the working directory
    file_ = fs::absolute(file);

    const auto [fd, temporary] = create_temporary(file_);
    int error                  = write_all(fd, content(::getpid(), port_));
    if (::close(fd) != 0 && error == 0) {
        error = errno;
    }
    if (error != 0) {
        ::unlink(temporary.c_str());
        throw std::runtime_error("Failed to write the listen report " + temporary + ": " + describe(error));
    }

    if (std::rename(temporary.c_str(), file_.c_str()) != 0) {
        error = errno;
        ::unlink(temporary.c_str());
        throw std::runtime_error("Failed to create the listen report " + file_.string() + ": " + describe(error));
    }
}

ListenReport::~ListenReport() {
    try {
        if (reports(file_, ::getpid(), port_)) {
            ::unlink(file_.c_str());
        }
    }
    catch (...) { // NOLINT(bugprone-empty-catch)
        // A report that cannot be checked is left in place
    }
}

bool ListenReport::reports(const fs::path& file, pid_t pid, int port) {
    // Opened once, without following a symbolic link and without blocking on a FIFO, and read up to one byte past the
    // expected report, so that neither another kind of file nor a large one is read in full
    const int fd = ::open(file.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    const auto expected = content(pid, port);
    std::string found;
    struct stat status{};
    bool readable = ::fstat(fd, &status) == 0 && S_ISREG(status.st_mode);
    std::array<char, 64> buffer{};
    while (readable && found.size() <= expected.size()) {
        const auto wanted = std::min(buffer.size(), expected.size() + 1 - found.size());
        const auto n      = ::read(fd, buffer.data(), wanted);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0) {
            // An error, unlike the end of the file, leaves the content unknown
            readable = false;
        }
        if (n <= 0) {
            break;
        }
        found.append(buffer.data(), static_cast<std::size_t>(n));
    }
    ::close(fd);
    return readable && found == expected;
}

} // namespace ecf
