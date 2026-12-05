/// @file file_lock.hpp
/// The lock beside the licence file: an exclusive lock on a lock file, flock on macOS and
/// Linux, LockFileEx on Windows.
///
/// Both locks belong to the open file, so two FileLocks conflict whether they are in two
/// processes or two threads of one. The kernel drops the lock when its holder exits, so a
/// crashed plugin never leaves the licence file locked (Windows may take a moment to do so,
/// which the deadline covers). The lock file is never deleted: deleting it while another
/// process waits on it would let two writers in.
#pragma once

#include <afterglow/ports.hpp>
#include <string>

namespace afterglow::platform {

/// An exclusive lock on one lock file.
class FileLock final : public Lock {
  public:
    /// path is the lock file (paths.hpp lockFile()); its folder must exist or be creatable.
    explicit FileLock(std::string path);
    ~FileLock() override;
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

    /// Tries for up to timeoutMs (0: once). Returns true when held, including when this
    /// object already holds it.
    bool acquire(int timeoutMs) override;
    void release() override;

  private:
    std::string path_;
#if defined(_WIN32)
    void* handle_ = nullptr; ///< The lock file's HANDLE while held (no <windows.h> here).
#else
    int fd_ = -1;
#endif
};

} // namespace afterglow::platform
