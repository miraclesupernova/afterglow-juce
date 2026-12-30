/// @file crossing.hpp
/// Two formats of one plugin on one computer, and ways to have something happen between one's
/// read and its write.
#pragma once

#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <memory>
#include <utility>

namespace afterglow::test {

/// Two formats that hold the serial "S", both having seen it.
struct Pair {
    World w;
    Machine& m = w.machine();
    std::unique_ptr<Format> a = m.format();
    std::unique_ptr<Format> b = m.format();
    explicit Pair(bool floating = false) {
        w.api.addLicense("S", floating);
        (*a)->load(w.ms);
        (*b)->load(w.ms);
        REQUIRE((*a)->activate("S", w.ms).kind == Outcome::Kind::Ok);
        (*b)->tick(w.ms);
        REQUIRE((*b)->licenseId() == (*a)->licenseId());
    }
    LicenseCache file() const { return *decodeLicenseCache(*m.file->blob); }
    void tickAll() {
        (*a)->tick(w.ms);
        (*b)->tick(w.ms);
    }
    std::unique_ptr<Format> relaunch() {
        auto f = m.format();
        (*f)->load(w.ms);
        (*f)->tick(w.ms);
        return f;
    }
};

/// A lock that lets something happen while the first caller waits for it.
struct HookLock : afterglow::Lock {
    std::function<void()> onAcquire;
    bool acquire(int) override {
        if (onAcquire) {
            auto f = std::move(onAcquire);
            onAcquire = nullptr;
            f();
        }
        return true;
    }
    void release() override {}
};

/// Time passes while a request is on its way out (the computer slept).
struct SlowNet : afterglow::Transport {
    World& w;
    std::int64_t delay = 0;
    explicit SlowNet(World& x) : w(x) {}
    afterglow::HttpResponse send(const afterglow::HttpRequest& r) override {
        if (delay) {
            w.server.advance(delay);
            for (auto& m : w.machines)
                m.clock.advance(delay);
            delay = 0;
        }
        return w.api.send(r);
    }
};

/// Something happens while a request is on its way, before the server hears of it.
struct HookNet : afterglow::Transport {
    World& w;
    std::function<void()> before;
    explicit HookNet(World& x) : w(x) {}
    afterglow::HttpResponse send(const afterglow::HttpRequest& r) override {
        if (before) {
            auto f = std::move(before);
            before = nullptr;
            f();
        }
        return w.api.send(r);
    }
};

} // namespace afterglow::test
