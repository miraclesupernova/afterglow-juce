/// @file closing_probe.cpp
/// A plugin's binary, for closable_thread_test.cpp to load and unload: its thread is still busy, or
/// not, when it closes.
#include "afterglow/platform/closable_thread.hpp"

#include <atomic>
#include <chrono>

#if defined(_WIN32)
#define AFTERGLOW_PROBE extern "C" __declspec(dllexport)
#else
#define AFTERGLOW_PROBE extern "C" __attribute__((visibility("default")))
#endif

/// Starts a thread busy for busyMs, which then adds one to *finished, and closes it with a limit
/// of limitMs. 1 when it was over in time.
AFTERGLOW_PROBE int closingProbe(int busyMs, int limitMs, std::atomic<int>* finished) {
    afterglow::platform::ClosableThread thread;
    thread.start([busyMs, finished] {
        // In small steps: the code that runs after the binary's last use is this binary's.
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(busyMs);
        while (std::chrono::steady_clock::now() < until) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        ++*finished;
    });
    return thread.close(limitMs) ? 1 : 0;
}
