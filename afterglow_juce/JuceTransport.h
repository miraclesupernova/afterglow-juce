/// @file JuceTransport.h
/// The Transport port: the system's HTTP stack, so the system's certificate store. On Apple an
/// NSURLSession the transport owns (JuceTransportApple.mm); on Windows juce::WebInputStream
/// (WinINet, JuceTransportWeb.cpp); on Linux libcurl (JuceTransportCurl.cpp).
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
/// - fetch() is the one exception to these limits, for an update's installer: a GET of a whole
///   URL with no header of ours, read in pieces, with no size cap (the caller's sink checks
///   it) and an idle timeout in place of the deadline.
/// - Only HTTPS: a base that is plain HTTP would send the publishable key, serials and the
///   device credential in the clear, so its requests are not sent and answer status 0. This
///   computer itself (127.0.0.1, localhost, [::1]) is excepted, for a server under test.
/// - Nothing outlives the transport: its destructor returns once the system has finished with
///   every request, so no callback can reach a binary the host has unloaded. On Linux, with a
///   libcurl older than 7.87, a name lookup that hangs can't be ended: its thread is left to
///   finish by itself, uses nothing of the transport's, and keeps the plugin's binary loaded.
#pragma once

#include <afterglow/ports.hpp>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace afterglow::juce_adapter {

/// Whether requests may be sent to an API base: "https://", or plain HTTP to this computer
/// itself ("http://127.0.0.1", "http://localhost" or "http://[::1]", with any port).
bool secureApiBase(const juce::String& base);

/// Sends client API requests to base + path.
class JuceTransport final : public Transport {
  public:
    /// The largest response body read, in bytes.
    static constexpr int kMaxBodyBytes = 64 * 1024;
    /// The longest one request may take, start to end.
    static constexpr int kDeadlineMs = 30'000;

    explicit JuceTransport(juce::String base);
    ~JuceTransport() override;
    JuceTransport(const JuceTransport&) = delete;
    JuceTransport& operator=(const JuceTransport&) = delete;
    JuceTransport(JuceTransport&&) = delete;
    JuceTransport& operator=(JuceTransport&&) = delete;

    HttpResponse send(const HttpRequest& request) override;

    /// Takes each piece of a fetched body; false stops the fetch.
    using Sink = std::function<bool(const std::uint8_t* data, std::size_t size)>;
    /// GETs url (absolute, not below base) and hands its body to sink as it arrives. No
    /// redirect is followed and nothing of ours is sent: no key, no credential. Returns 200 when
    /// the whole body went to sink; the status of any other answer (its body not read); 0 when
    /// the connection failed, nothing arrived for idleMs, sink refused a piece, the body was
    /// cut short, or cancel() was called. idleMs is also its connection timeout, in place of
    /// setTimeoutMs(). Blocks.
    int fetch(const juce::String& url, const Sink& sink, int idleMs);

    /// The connection timeout for requests sent from now on.
    void setTimeoutMs(int ms) noexcept { timeoutMs_.store(ms); }
    /// The overall deadline for requests sent from now on (tests shorten it).
    void setDeadlineMs(int ms) noexcept { deadlineMs_.store(ms); }
    /// Aborts the request in flight, if any, and refuses new ones. Any thread.
    void cancel();
    /// Accepts requests again after cancel().
    void reset();

  private:
    class Connection; ///< One platform's HTTP stack, behind send(), cancel() and reset().

    juce::String base_;
    bool secure_ = false; ///< secureApiBase(base_): nothing is sent otherwise.
    std::atomic<int> timeoutMs_{10'000};
    std::atomic<int> deadlineMs_{kDeadlineMs};
    std::unique_ptr<Connection> connection_;
};

} // namespace afterglow::juce_adapter
