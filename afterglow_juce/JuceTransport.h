/// @file JuceTransport.h
/// The Transport port over juce::WebInputStream (NSURLSession, WinHTTP or libcurl, so the
/// system's certificate store).
///
/// - No redirects: the API never redirects, and following one could carry the publishable key
///   and the device credential elsewhere.
/// - A body larger than any the API sends (kMaxBodyBytes) is not read.
/// - A body shorter than its Content-Length (the connection was lost) is not an answer.
/// - cancel() aborts the request in flight from any thread (the controller's shutdown), and
///   refuses new ones until reset().
/// - Every request has an overall deadline (kDeadlineMs), not only the connection timeout,
///   which counts per wait: a server trickling its answer would otherwise hold the worker,
///   and with it the published state, for as long as it liked. Past the deadline the request
///   is aborted and answers status 0 (Unreachable).
#pragma once

#include <afterglow/ports.hpp>
#include <atomic>
#include <mutex>

namespace afterglow::juce_adapter {

/// Sends client API requests to base + path.
class JuceTransport final : public Transport {
  public:
    /// The largest response body read, in bytes.
    static constexpr int kMaxBodyBytes = 64 * 1024;
    /// The longest one request may take, start to end.
    static constexpr int kDeadlineMs = 30'000;

    explicit JuceTransport(juce::String base) : base_(std::move(base)) {}

    HttpResponse send(const HttpRequest& request) override;

    /// The connection timeout for requests sent from now on.
    void setTimeoutMs(int ms) noexcept { timeoutMs_.store(ms); }
    /// The overall deadline for requests sent from now on (tests shorten it).
    void setDeadlineMs(int ms) noexcept { deadlineMs_.store(ms); }
    /// Aborts the request in flight, if any, and refuses new ones. Any thread.
    void cancel();
    /// Accepts requests again after cancel().
    void reset() noexcept { cancelled_.store(false); }

  private:
    juce::String base_;
    std::atomic<int> timeoutMs_{10'000};
    std::atomic<int> deadlineMs_{kDeadlineMs};
    std::atomic<bool> cancelled_{false};
    std::mutex mutex_;
    juce::WebInputStream* current_ = nullptr; // guarded by mutex_
};

} // namespace afterglow::juce_adapter
