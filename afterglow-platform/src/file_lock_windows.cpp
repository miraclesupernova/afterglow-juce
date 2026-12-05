/// @file file_lock_windows.cpp
/// An exclusive LockFileEx with a deadline.
#include "afterglow/platform/file_lock.hpp"
#include "io.hpp"
#include "windows_io.hpp"

#include <chrono>
#include <thread>
#include <utility>

namespace afterglow::platform {
namespace {

/// The lock covers the file's first byte. Windows locks are mandatory, but nothing reads or
/// writes the lock file, and a range past its end may be locked.
bool lockFirstByte(HANDLE h) {
    OVERLAPPED at{}; // offset 0
    return ::LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at) != 0;
}

} // namespace

FileLock::FileLock(std::string path) : path_(std::move(path)) {}

FileLock::~FileLock() {
    release();
}

bool FileLock::acquire(int timeoutMs) {
    if (handle_ != nullptr) {
        return true;
    }
    const auto slash = path_.find_last_of("\\/");
    if (slash != std::string::npos && slash > 0 &&
        !detail::makeDirectories(path_.substr(0, slash))) {
        return false;
    }
    const auto path = detail::widen(path_);
    if (!path) {
        return false;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    HANDLE h = INVALID_HANDLE_VALUE;
    for (;;) {
        if (h == INVALID_HANDLE_VALUE) {
            // Read access only: it is all LockFileEx needs, and so a lock file with the
            // read-only attribute (a restored backup, a tick in Explorer) still locks. Shared
            // for reading and writing so every FileLock can open it; not for deletion, so the
            // file cannot be deleted while anyone has it open. The handle is not inherited by
            // child processes (null security attributes), as O_CLOEXEC does on POSIX.
            h = ::CreateFileW(path->c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        }
        if (h != INVALID_HANDLE_VALUE && lockFirstByte(h)) {
            handle_ = h;
            return true;
        }
        // ERROR_SHARING_VIOLATION: something (a virus scanner, a backup) has the lock file open
        // without sharing it, for a moment. ERROR_LOCK_VIOLATION: another handle holds the lock
        // (in this process or another). Both are waited out until the deadline.
        const DWORD err = ::GetLastError();
        if ((err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION) ||
            std::chrono::steady_clock::now() >= deadline) {
            if (h != INVALID_HANDLE_VALUE) {
                ::CloseHandle(h);
            }
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void FileLock::release() {
    if (handle_ != nullptr) {
        OVERLAPPED at{};
        ::UnlockFileEx(handle_, 0, 1, 0, &at);
        ::CloseHandle(handle_);
        handle_ = nullptr;
    }
}

} // namespace afterglow::platform
