// Another process holding a FileLock: forked on macOS and Linux, this test binary started
// again on Windows (lock_holder_windows.cpp, main_windows.cpp).
#pragma once

#include <memory>
#include <string>

class LockHolder {
  public:
    /// Starts a process that takes the lock at path, says whether it got it, then exits
    /// after holdMs without releasing it (the system does), or with holdMs < 0 waits to be
    /// killed.
    LockHolder(const std::string& path, int holdMs);
    ~LockHolder(); // kills the process if it still runs, and waits for it
    LockHolder(const LockHolder&) = delete;
    LockHolder& operator=(const LockHolder&) = delete;

    /// Waits for the process to report: true when it holds the lock.
    bool holds();
    /// Kills the process outright and waits for it to end.
    void kill();
    /// Waits for the process to exit on its own.
    void wait();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
