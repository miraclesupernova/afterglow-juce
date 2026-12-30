// ClosableThread: waited for up to a limit, then let go in a binary that stays loaded.
#include "afterglow/platform/closable_thread.hpp"

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <stdexcept>
#include <string>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

using afterglow::platform::ClosableThread;
using Clock = std::chrono::steady_clock;

namespace {

using Probe = int (*)(int, int, std::atomic<int>*);

/// The probe binary, as a host has a plugin's.
class Plugin {
  public:
    Plugin() {
#if defined(_WIN32)
        handle_ = ::LoadLibraryA(AFTERGLOW_CLOSING_PROBE);
        REQUIRE(handle_ != nullptr);
        run = reinterpret_cast<Probe>(::GetProcAddress(handle_, "closingProbe"));
#else
        handle_ = ::dlopen(AFTERGLOW_CLOSING_PROBE, RTLD_NOW | RTLD_LOCAL);
        REQUIRE(handle_ != nullptr);
        run = reinterpret_cast<Probe>(::dlsym(handle_, "closingProbe"));
#endif
        REQUIRE(run != nullptr);
    }
    void unload() const {
#if defined(_WIN32)
        ::FreeLibrary(handle_);
#else
        ::dlclose(handle_);
#endif
    }
    static bool loaded() {
#if defined(_WIN32)
        return ::GetModuleHandleA(AFTERGLOW_CLOSING_PROBE) != nullptr;
#else
        void* h = ::dlopen(AFTERGLOW_CLOSING_PROBE, RTLD_LAZY | RTLD_NOLOAD);
        if (h != nullptr) {
            ::dlclose(h);
        }
        return h != nullptr;
#endif
    }
    Probe run = nullptr;

  private:
#if defined(_WIN32)
    HMODULE handle_ = nullptr;
#else
    void* handle_ = nullptr;
#endif
};

bool waitFor(const std::atomic<int>& count, int value) {
    const auto until = Clock::now() + std::chrono::seconds(20);
    while (count.load() < value && Clock::now() < until) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return count.load() >= value;
}

} // namespace

TEST_CASE("closable thread: one that ends is waited for, and what it owned went with it",
          "[closing]") {
    auto owned = std::make_shared<int>(1);
    const std::weak_ptr<int> left = owned;
    ClosableThread t;
    CHECK(t.close(0)); // never started
    REQUIRE(t.start([o = std::move(owned)] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30 * *o));
    }));
    CHECK(t.close(20'000));
    CHECK(left.expired());
    CHECK(t.close(0)); // again: nothing left to wait for
}

TEST_CASE("closable thread: an exception ends the thread, not the host", "[closing]") {
    ClosableThread t;
    REQUIRE(t.start([] { throw std::runtime_error("the seller's"); }));
    CHECK(t.close(20'000));
}

TEST_CASE("closable thread: a busy one is let go at the limit, and finishes", "[closing]") {
    const auto done = std::make_shared<std::atomic<int>>(0);
    const auto go = std::make_shared<std::atomic<bool>>(false);
    const auto t0 = Clock::now();
    {
        ClosableThread t;
        REQUIRE(t.start([done, go] {
            while (!go->load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            ++*done;
        }));
        CHECK_FALSE(t.close(100));
    }
    // Not the full 100: a wait on Windows may end up to one clock tick (16 ms) early.
    CHECK(Clock::now() - t0 >= std::chrono::milliseconds(80));
    CHECK(done->load() == 0); // not waited for, and not killed:
    go->store(true);
    CHECK(waitFor(*done, 1));
}

// In this order: a binary that has let a thread go never leaves again.
TEST_CASE("closable thread: a binary leaves with its last use, but never under its thread",
          "[closing]") {
    static std::atomic<int> finished{0};
    {
        const Plugin plugin;
        CHECK(plugin.run(0, 20'000, &finished) == 1);
        plugin.unload();
#if !defined(__linux__) // where GCC's unique symbols may keep any library of C++ loaded
        CHECK_FALSE(Plugin::loaded());
#endif
    }
    const Plugin plugin;
    CHECK(plugin.run(600, 50, &finished) == 0);
    plugin.unload();
    REQUIRE(Plugin::loaded()); // else its thread runs code that is gone
    CHECK(waitFor(finished, 2));
}
