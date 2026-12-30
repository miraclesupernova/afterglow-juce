/// @file new_file_posix.cpp
/// New files on macOS and Linux: open(O_CREAT | O_EXCL | O_NOFOLLOW).
#include "afterglow/platform/new_file.hpp"
#include "rename_new.hpp"

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif

namespace afterglow::platform {
namespace {

/// Whether path still names the file fd is open on.
bool stillNamed(const std::string& path, int fd) {
    struct stat named{}, open{};
    return ::lstat(path.c_str(), &named) == 0 && ::fstat(fd, &open) == 0 &&
           named.st_dev == open.st_dev && named.st_ino == open.st_ino;
}

} // namespace

NewFile::~NewFile() {
    close();
}

Claim NewFile::create(const std::string& path) {
    if (handle_ >= 0) {
        return Claim::Failed;
    }
    // O_EXCL refuses anything there, a link to nothing included (it never follows one);
    // O_NOFOLLOW says so twice. 0666 as a browser's download, less the user's umask.
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0666);
    if (fd < 0) {
        return errno == EEXIST || errno == ELOOP ? Claim::Taken : Claim::Failed;
    }
    // Locked for as long as it is open, so removeAbandoned() leaves it alone. Waits only for
    // one looking at it this moment, which may find it unlocked and delete it (a clock set
    // forward since makes it look old): then the name is free, and the caller's to try again.
    // A file system without locks says so, and the file is as good without.
    while (::flock(fd, LOCK_EX) != 0 && errno == EINTR) {
    }
    if (!stillNamed(path, fd)) {
        ::close(fd);
        return Claim::Taken;
    }
    handle_ = fd;
    failed_ = false;
    return Claim::Done;
}

bool removeAbandoned(const std::string& path, std::int64_t quietSeconds) {
    // O_NONBLOCK: a FIFO of that name would hold open().
    const int fd = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    struct stat st{};
    const bool removed =
        ::flock(fd, LOCK_EX | LOCK_NB) == 0 && ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) &&
        static_cast<std::int64_t>(::time(nullptr)) - static_cast<std::int64_t>(st.st_mtime) >=
            quietSeconds &&
        stillNamed(path, fd) && ::unlink(path.c_str()) == 0;
    ::close(fd); // and with it the lock
    return removed;
}

bool NewFile::write(const void* data, std::size_t size) {
    const auto* at = static_cast<const char*>(data);
    while (handle_ >= 0 && size > 0) {
        const auto n = ::write(static_cast<int>(handle_), at, size);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }
        at += n;
        size -= static_cast<std::size_t>(n);
    }
    failed_ = failed_ || size > 0;
    return size == 0;
}

bool NewFile::close() {
    if (handle_ < 0) {
        return false;
    }
    const bool closed = ::close(static_cast<int>(handle_)) == 0;
    handle_ = -1;
    return closed && !failed_;
}

std::optional<std::uint64_t> regularFileSize(const std::string& path) {
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(st.st_size);
}

namespace {

#if defined(__linux__)
constexpr unsigned kNoReplace = 1; // RENAME_NOREPLACE, which older C libraries don't define
#endif

/// Whether e says the file system (or the kernel) lacks a call, rather than refusing it.
bool unsupported(int e) {
#if defined(EOPNOTSUPP) && EOPNOTSUPP != ENOTSUP
    if (e == EOPNOTSUPP) {
        return true;
    }
#endif
    return e == ENOTSUP || e == ENOSYS || e == EINVAL;
}

} // namespace

namespace detail {

Claim renameByLink(const std::string& from, const std::string& to) {
    if (::link(from.c_str(), to.c_str()) != 0) {
        return errno == EEXIST ? Claim::Taken : Claim::Failed;
    }
    ::unlink(from.c_str()); // if it stays, the caller's clean-up removes it
    return Claim::Done;
}

Claim renameIfFree(const std::string& from, const std::string& to) {
    struct stat st{};
    if (::lstat(to.c_str(), &st) == 0 || errno != ENOENT) {
        return Claim::Taken; // a link to nothing too: lstat reads the link
    }
    return ::rename(from.c_str(), to.c_str()) == 0 ? Claim::Done : Claim::Failed;
}

} // namespace detail

Claim renameNew(const std::string& from, const std::string& to) {
    // The file system's own no-replace rename, where it has one: one step, nothing replaced.
    errno = ENOTSUP;
#if defined(__APPLE__) && defined(__clang__)
    // __builtin_available is Clang's; a GCC build on a Mac (only ever a check) takes the
    // fallbacks below, which never replace either.
    if (__builtin_available(macOS 10.12, iOS 10.0, *)) {
        if (::renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0) {
            return Claim::Done;
        }
    }
#elif defined(__linux__) && defined(SYS_renameat2)
    if (::syscall(SYS_renameat2, AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), kNoReplace) == 0) {
        return Claim::Done;
    }
#endif
    if (errno == EEXIST) {
        return Claim::Taken;
    }
    // Only a file system (or kernel) without it falls back; any other refusal is final.
    if (!unsupported(errno)) {
        return Claim::Failed;
    }
    const Claim linked = detail::renameByLink(from, to);
    if (linked != Claim::Failed || (errno != EPERM && errno != EMLINK && !unsupported(errno))) {
        return linked;
    }
    return detail::renameIfFree(from, to); // no hard links either: FAT, exFAT
}

} // namespace afterglow::platform
