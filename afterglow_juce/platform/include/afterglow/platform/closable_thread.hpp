/// @file closable_thread.hpp
/// A thread the closing host waits for only so long. A plugin's binary can be unloaded as soon as
/// its last instance is gone, so its threads must have ended by then; but the licence worker may
/// be inside code of the seller's (a search for an earlier version's licence, a machine ID),
/// which nothing can hurry. Killing it would leave its locks held and its memory half written. So
/// past the limit it is let go: it finishes by itself, and the binary stays loaded for it, for as
/// long as the host runs.
#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace afterglow::platform {

/// One low-priority thread. Its body owns all it uses: it may outlive whoever started it.
class ClosableThread {
  public:
    ClosableThread() = default;
    /// close() comes first: without it the thread is waited for however long it takes.
    ~ClosableThread();
    ClosableThread(const ClosableThread&) = delete;
    ClosableThread& operator=(const ClosableThread&) = delete;
    ClosableThread(ClosableThread&&) = delete;
    ClosableThread& operator=(ClosableThread&&) = delete;

    /// Runs body on the thread, once, and destroys it there. An exception ends it. False when the
    /// system has no thread to give now.
    bool start(std::function<void()> body);
    /// Waits up to ms for the body to end: true when the thread is over, or never started.
    /// Otherwise false, and it is let go, with this binary kept in memory.
    bool close(int ms);

  private:
    /// Whether the body has ended.
    struct Over {
        std::mutex m;
        std::condition_variable changed;
        bool yes = false; // guarded by m
    };

    /// Gives way to the audio and the UI: the calling thread's priority.
    static void lowerThisThread() noexcept;
    /// Waits up to ms for the thread to be over.
    bool ended(int ms);

    std::shared_ptr<Over> over_;
    std::thread thread_;
};

/// Keeps the binary this code is in (the plugin's) loaded until the process ends. False when the
/// system refused.
bool keepBinaryLoaded() noexcept;

} // namespace afterglow::platform
