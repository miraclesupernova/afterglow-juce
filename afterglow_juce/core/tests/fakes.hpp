/// @file fakes.hpp
/// Test doubles for the core's ports: memory storage, a lock, clocks, a fingerprint, counting
/// entropy, and FakeApi (fake_api.hpp), a model of the client API that signs real tokens.
#pragma once

#include "afterglow/ports.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace afterglow::test {

/// Machine IDs of three test machines.
constexpr const char* kMachineA = "65F50900-2AA0-55E6-B075-826AA025D533";
constexpr const char* kMachineB = "8F3C1A2B-4D5E-6F70-8192-A3B4C5D6E7F8";
constexpr const char* kMachineC = "4C4C4544-004D-3510-804B-B7C04F563432";

/// A wall clock the test moves.
class FakeClock : public Clock {
  public:
    explicit FakeClock(std::int64_t now) : now_(now) {}
    std::int64_t nowUnixSeconds() const override { return now_.load(); }
    void set(std::int64_t now) { now_ = now; }
    void advance(std::int64_t seconds) { now_ += seconds; }

  private:
    std::atomic<std::int64_t> now_; // a controller's worker reads it while a test moves it
};

/// One licence file, shared by the Licensing objects (formats) of one machine: two controllers'
/// workers use it at once, and a test sets its switches while they run.
struct SharedFile {
    std::mutex m;                    ///< Held by MemoryStorage around blob and stamped.
    std::optional<std::string> blob; ///< Missing when empty. A test's while no worker runs.
    std::atomic<bool> failReads{false};
    std::atomic<bool> failWrites{false};
    std::atomic<bool> failRemoves{false};
    std::atomic<int> writes{0};
    std::atomic<int> reads{0};
    std::function<void()> beforeRead; ///< Another process's write, between our reads.
    /// The operating system's clock, which stamps each write (Storage::changedAtUnix); none
    /// by default, as on a platform that gives no stamp.
    const Clock* system = nullptr;
    std::int64_t systemAhead = 0;        ///< A file server's clock, this far ahead of it.
    std::optional<std::int64_t> stamped; ///< The last write's stamp.
};

/// Storage over a SharedFile.
class MemoryStorage : public Storage {
  public:
    explicit MemoryStorage(std::shared_ptr<SharedFile> file) : file_(std::move(file)) {}
    StoredBlob read() override {
        ++file_->reads;
        if (file_->beforeRead) {
            file_->beforeRead(); // not under the lock: it writes to the file
        }
        const std::lock_guard<std::mutex> lock(file_->m);
        StoredBlob out;
        if (file_->failReads) {
            out.status = StoredBlob::Result::Failed;
        } else if (file_->blob) {
            out.status = StoredBlob::Result::Found;
            out.blob = *file_->blob;
        }
        return out;
    }
    bool write(const std::string& blob) override {
        if (file_->failWrites) {
            return false;
        }
        const std::lock_guard<std::mutex> lock(file_->m);
        file_->blob = blob;
        ++file_->writes;
        if (file_->system) {
            file_->stamped = file_->system->nowUnixSeconds() + file_->systemAhead;
        }
        return true;
    }
    bool remove() override {
        if (file_->failRemoves) {
            return false;
        }
        const std::lock_guard<std::mutex> lock(file_->m);
        file_->blob.reset();
        file_->stamped.reset();
        return true;
    }
    std::optional<std::int64_t> changedAtUnix() override {
        const std::lock_guard<std::mutex> lock(file_->m);
        return file_->blob ? file_->stamped : std::nullopt;
    }

  private:
    std::shared_ptr<SharedFile> file_;
};

/// A lock that can be made unavailable, and checks it is never taken twice.
class FakeLock : public Lock {
  public:
    bool available = true;
    bool held = false;
    int taken = 0;
    int lastWaitMs = 0; ///< The wait last asked for.
    bool acquire(int waitMs) override {
        lastWaitMs = waitMs;
        if (!available || held) {
            return false;
        }
        held = true;
        ++taken;
        return true;
    }
    void release() override { held = false; }
};

/// A machine with a given machine ID (nothing: unreadable).
class FakeFingerprint : public Fingerprint {
  public:
    explicit FakeFingerprint(std::optional<std::string> id) : id_(std::move(id)) {}
    std::string_view platformName() const override { return "macos"; }
    std::optional<std::string> machineId() const override {
        return failedReads-- > 0 ? std::nullopt : id_;
    }
    std::optional<std::string> sellerId() const override { return seller; }
    std::optional<std::string> computerName() const override { return name; }

    std::optional<std::string> seller; ///< The seller's own ID, when the test sets one.
    std::optional<std::string> name;   ///< The computer's name, when the test allows it.
    mutable int failedReads = 0;       ///< How many reads fail before one answers.

  private:
    std::optional<std::string> id_;
};

/// Distinct bytes on every call of every instance, so no two nonces in a test run match
/// (as random ones would not); can be made to fail.
class CountingEntropy : public Entropy {
  public:
    bool fail = false;
    bool fill(std::uint8_t* out, std::size_t size) override {
        if (fail) {
            return false;
        }
        static std::atomic<std::uint64_t> calls{0}; // shared: two formats must not send one nonce
        const std::uint64_t n = ++calls;
        for (std::size_t i = 0; i < size; ++i) {
            out[i] = static_cast<std::uint8_t>((n >> (8 * (i % 8))) + i * 7);
        }
        return true;
    }
};

} // namespace afterglow::test
