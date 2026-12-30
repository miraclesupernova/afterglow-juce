/// @file MessageLink.h
/// How a thread of the SDK's reaches an object of the message thread's that a host may destroy on
/// any thread. A juce::WeakReference can't: it says the object was there a moment ago, and the
/// destructor may run on another thread while the message uses it.
///
/// Whoever posts holds the link, never the object. The object closes its link first thing in its
/// destructor: a message that comes later finds nothing, and one that is running is waited for.
#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <utility>

namespace afterglow::juce_adapter::detail {

/// The way to one object on the message thread, until the object closes it.
template <typename T> class MessageLink {
  public:
    /// How long close() waits for a message that is running: it may be in a listener of the
    /// plugin's own, and that may be waiting for the thread that is closing.
    static constexpr int kCloseMs = 2'000;

    explicit MessageLink(T& to) noexcept : to_(&to) {}

    /// Runs call(object) on the message thread later, unless the object has closed by then. Any
    /// thread. False when there is no message queue to put it in.
    template <typename Call>
    static bool post(const std::shared_ptr<MessageLink>& link, Call&& call) {
        return juce::MessageManager::callAsync(
            [link, c = std::forward<Call>(call)]() mutable { link->reach(c); });
    }

    /// Whether the object is still there: for a message that touches nothing of its.
    bool open() const noexcept { return to_.load(std::memory_order_acquire) != nullptr; }

    /// The object's destructor, first thing. Any thread; from inside a message too, whose
    /// listener destroyed the object.
    void close() {
        const std::unique_lock<std::recursive_timed_mutex> lock(
            m_, std::chrono::milliseconds(kCloseMs));
        to_.store(nullptr, std::memory_order_release);
    }

  private:
    template <typename Call> void reach(Call& call) {
        const std::lock_guard<std::recursive_timed_mutex> lock(m_);
        if (T* to = to_.load(std::memory_order_acquire)) {
            call(*to);
        }
    }

    std::recursive_timed_mutex m_; ///< Held while a message uses the object.
    std::atomic<T*> to_;
};

} // namespace afterglow::juce_adapter::detail
