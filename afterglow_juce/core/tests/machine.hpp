/// @file machine.hpp
/// One machine for Licensing tests: plugin formats (one Licensing each, as each plugin
/// binary has its own) sharing the machine's licence file, lock and clock.
#pragma once

#include "afterglow/licensing.hpp"
#include "fake_api.hpp"

#include <deque>
#include <memory>
#include <string>

namespace afterglow::test {

/// Minutes, hours, days and the wall-clock time the tests start at.
constexpr std::int64_t kMinute = 60;
constexpr std::int64_t kHour = 60 * kMinute;
constexpr std::int64_t kDay = 24 * kHour;
constexpr std::int64_t kStart = 1'795'780'800;

/// One plugin binary on a machine.
class Format {
  public:
    Format(FakeApi& api, Clock& clock, std::shared_ptr<SharedFile> file, FakeLock& lock,
           const std::string& machineId, const std::string& pluginVersion = {})
        : storage_(std::move(file)), fingerprint_(machineId),
          licensing_(configFor(api, pluginVersion),
                     LicensingPorts{api, storage_, lock, clock, fingerprint_, entropy}) {}
    Licensing* operator->() { return &licensing_; }
    Licensing& operator*() { return licensing_; }
    LicenseState state() const { return licensing_.snapshot().state; }

    CountingEntropy entropy;

  private:
    static ApiConfig configFor(const FakeApi& api, const std::string& pluginVersion) {
        ApiConfig c = api.config();
        c.device.pluginVersion = pluginVersion;
        return c;
    }
    MemoryStorage storage_;
    FakeFingerprint fingerprint_;
    Licensing licensing_;
};

/// A machine: its licence file, lock and wall clock.
struct Machine {
    Machine(FakeApi& server, std::int64_t now, std::string id = kMachineA)
        : api(server), clock(now), machineId(std::move(id)) {}
    /// A new plugin format (binary) on this machine.
    std::unique_ptr<Format> format() {
        return std::make_unique<Format>(api, clock, file, lock, machineId, pluginVersion);
    }

    FakeApi& api;
    FakeClock clock;
    std::string machineId;
    std::string pluginVersion; ///< What the build calls itself; none by default.
    std::shared_ptr<SharedFile> file = std::make_shared<SharedFile>();
    FakeLock lock;
};

/// The server and the machines, on one timeline.
struct World {
    FakeClock server{kStart};
    FakeApi api{server};
    std::deque<Machine> machines;
    std::int64_t ms = 1'000; ///< The monotonic clock the state machine sees.

    Machine& machine(const char* id = kMachineA) {
        machines.emplace_back(api, server.nowUnixSeconds(), id);
        return machines.back();
    }
    /// Time passes everywhere.
    void pass(std::int64_t seconds) {
        server.advance(seconds);
        for (auto& m : machines) {
            m.clock.advance(seconds);
        }
        ms += seconds * 1000;
    }
    /// Time passes, f ticking every step seconds, as its controller would.
    void run(Format& f, std::int64_t seconds, std::int64_t step = kMinute) {
        for (std::int64_t t = 0; t < seconds; t += step) {
            pass(step);
            f->tick(ms);
        }
    }
};

} // namespace afterglow::test
