/// @file JuceTransport.h
/// The Transport port over juce::WebInputStream (NSURLSession, WinHTTP or libcurl, so the
/// system's certificate store).
///
/// - No redirects: the API never redirects, and following one could carry the publishable key
///   and the device credential elsewhere.
/// - A body larger than any the API sends (kMaxBodyBytes) is not read.
/// - cancel() aborts the request in flight from any thread (the controller's shutdown), and
///   refuses new ones until reset().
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

    explicit JuceTransport(juce::String base) : base_(std::move(base)) {}

    HttpResponse send(const HttpRequest& request) override;

    /// The connection timeout for requests sent from now on.
    void setTimeoutMs(int ms) noexcept { timeoutMs_.store(ms); }
    /// Aborts the request in flight, if any, and refuses new ones. Any thread.
    void cancel();
    /// Accepts requests again after cancel().
    void reset() noexcept { cancelled_.store(false); }

  private:
    juce::String base_;
    std::atomic<int> timeoutMs_{10'000};
    std::atomic<bool> cancelled_{false};
    std::mutex mutex_;
    juce::WebInputStream* current_ = nullptr; // guarded by mutex_
};

} // namespace afterglow::juce_adapter
