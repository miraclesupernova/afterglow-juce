/// @file file_lock_posix.cpp
/// An exclusive flock with a deadline.
#include "afterglow/platform/file_lock.hpp"
#include "io.hpp"

#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <sys/file.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace afterglow::platform {

FileLock::FileLock(std::string path) : path_(std::move(path)) {}

FileLock::~FileLock() {
    release();
}

bool FileLock::acquire(int timeoutMs) {
    if (fd_ >= 0) {
        return true;
    }
    const auto slash = path_.rfind('/');
    if (slash != std::string::npos && slash > 0 &&
        !detail::makeDirectories(path_.substr(0, slash))) {
        return false;
    }
    int fd = ::open(path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0 && errno == EACCES) {
        // A lock file that lost its write permission (a restored backup, a permissions tool)
        // still locks: flock needs no more than an open file. O_NONBLOCK: a FIFO in its place
        // would hold open() until something wrote to it.
        fd = ::open(path_.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    }
    if (fd < 0) {
        return false;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) {
            fd_ = fd;
            return true;
        }
        if ((errno != EWOULDBLOCK && errno != EINTR) ||
            std::chrono::steady_clock::now() >= deadline) {
            ::close(fd);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void FileLock::release() {
    if (fd_ >= 0) {
        ::flock(fd_, LOCK_UN);
        ::close(fd_);
        fd_ = -1;
    }
}

} // namespace afterglow::platform
