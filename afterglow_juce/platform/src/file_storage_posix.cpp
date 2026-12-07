/// @file file_storage_posix.cpp
/// The licence file on a POSIX file system: atomic replace, symlink and size refusal.
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "io.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace afterglow::platform {
namespace {

/// Writes all of data to fd, retrying short writes and EINTR.
bool writeAll(int fd, const std::string& data) {
    std::size_t done = 0;
    while (done < data.size()) {
        const auto n = ::write(fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return false;
        }
        done += static_cast<std::size_t>(n);
    }
    return true;
}

/// fsync, or on macOS F_FULLFSYNC, which also flushes the drive's cache (fsync there only
/// reaches the drive).
bool flush(int fd) {
#if defined(__APPLE__)
    if (::fcntl(fd, F_FULLFSYNC) == 0) {
        return true;
    }
#endif
    return ::fsync(fd) == 0;
}

} // namespace

FileStorage::FileStorage(std::string directory)
    : directory_(std::move(directory)), file_(licenseFile(directory_)) {}

StoredBlob FileStorage::read() {
    StoredBlob out;
    // O_NONBLOCK: a FIFO planted in the file's place would otherwise block open() until
    // something writes to it, and the plugin's read would never return.
    const int fd = ::open(file_.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        out.status = errno == ENOENT ? StoredBlob::Status::Missing : StoredBlob::Status::Failed;
        return out;
    }
    struct stat st{};
    out.status = StoredBlob::Status::Failed;
    if (::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) { // the loop below caps the size
        std::string data;
        char buf[8192];
        for (;;) {
            const auto n = ::read(fd, buf, sizeof buf);
            if (n < 0 && errno == EINTR) {
                continue;
            }
            if (n < 0 || data.size() + static_cast<std::size_t>(n) > kMaxLicenseCacheBytes) {
                data.clear();
                break;
            }
            if (n == 0) {
                out.status = StoredBlob::Status::Found;
                break;
            }
            data.append(buf, static_cast<std::size_t>(n));
        }
        out.blob = std::move(data);
    }
    ::close(fd);
    if (out.status != StoredBlob::Status::Found) {
        out.blob.clear();
    }
    return out;
}

bool FileStorage::write(const std::string& blob) {
    if (blob.size() > kMaxLicenseCacheBytes || !detail::makeDirectories(directory_)) {
        return false;
    }
    std::string temp = file_ + ".XXXXXX";
    const int fd = ::mkstemp(temp.data());
    if (fd < 0) {
        return false;
    }
    const bool written = ::fchmod(fd, 0600) == 0 && writeAll(fd, blob) && flush(fd);
    const bool closed = ::close(fd) == 0;
    if (!written || !closed || ::rename(temp.c_str(), file_.c_str()) != 0) {
        ::unlink(temp.c_str());
        return false;
    }
    // The rename is durable once the folder's entry is.
    const int dir = ::open(directory_.c_str(), O_RDONLY | O_CLOEXEC);
    if (dir >= 0) {
        flush(dir);
        ::close(dir);
    }
    return true;
}

bool FileStorage::remove() {
    return ::unlink(file_.c_str()) == 0 || errno == ENOENT;
}

std::optional<std::int64_t> FileStorage::changedAtUnix() {
    struct stat st{};
    if (::lstat(file_.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        return std::nullopt; // missing, or not ours to trust (read() refuses it too)
    }
    // The change time, not the modification time: utimes() sets the latter to any date, and
    // even then stamps the former with the system clock. The rename that made this file
    // stamped it, so it is when the licence was last written.
    return static_cast<std::int64_t>(st.st_ctime);
}

} // namespace afterglow::platform
