/// @file ports.hpp
/// Driven ports of afterglow-core: the only ways the pure core reaches the outside world.
///
/// Each adapter layer (afterglow_juce for plugins, a test double in unit tests) implements
/// these interfaces. The core never includes JUCE, OS headers or a network library.
/// None of these functions may be called from the audio thread.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// A minimal HTTP request issued by the core to the Afterglow client API.
struct HttpRequest {
    std::string method; ///< "GET" or "POST".
    std::string path;   ///< Path below the API base URL, e.g. "/v1/client/activations".
    std::string body;   ///< JSON body, empty for GET.
    std::map<std::string, std::string> headers; ///< Extra headers (publishable key, nonce).
};

/// The response to an HttpRequest. A transport failure is reported with status 0.
struct HttpResponse {
    int status = 0;   ///< HTTP status code, or 0 if the request never completed.
    std::string body; ///< Raw response body.
    /// The Retry-After header as it came; empty when there was none. The core reads whole seconds
    /// and waits that long, within limits of its own, before it asks again by itself.
    std::string retryAfter{}; // braces: `return {status, body};` stays free of warnings
};

/// Sends HTTP requests: the one port the SDK can't fill without a framework's HTTP client. The
/// JUCE module's is JuceTransport; core/example shows where yours goes. An implementation:
///
/// - sends method to the API's base (kProductionApiBase, api_client.hpp) followed by path, with
///   every header given and body as it is, and adds no credential of its own;
/// - uses HTTPS, checks the server's certificate against the system's store, and follows no
///   redirect: the headers carry the publishable key and the body the device's credential;
/// - returns the status and body of any answer, a 4xx or 5xx too: the core reads its code;
/// - passes on the answer's Retry-After header, if your HTTP client gives you the headers;
/// - returns status 0 for everything else (no connection, a timeout, an answer cut short), which
///   the core takes as "no answer" and never as a denial;
/// - ends in bounded time: a connection timeout (JuceTransport's is 10 s) and a deadline for the
///   whole request (30 s), and a way for your shutdown to abort it from another thread;
/// - may refuse a body over 64 KiB, as status 0: the API sends none that large.
///
/// It needn't judge what it receives. The core believes only a signed token that answers this
/// request, so a tampered body does no more harm than a lost one.
///
/// Implementations block the calling (background) thread.
class Transport {
  public:
    virtual ~Transport() = default;
    /// Sends the request and waits for the response. Must not throw.
    virtual HttpResponse send(const HttpRequest& request) = 0;
};

/// The outcome of reading the licence file. Missing and Failed lead to different states: an
/// empty cache means "not activated here" (CacheEmpty), a failed read means "unknown"
/// (LoadFailed), and only a fresh server answer may settle it.
struct StoredBlob {
    enum class Result {
        Found,   ///< blob holds the file's bytes.
        Missing, ///< There is no licence file.
        Failed,  ///< It exists but could not be read (permissions, IO error, too large).
    };
    Result status = Result::Missing; ///< What happened.
    std::string blob;                ///< The bytes, when Found.
};

/// Persists the licence file shared by every plugin format and instance on a machine.
/// Readers never wait for writers: write() replaces the file atomically, so a read sees the
/// old file or the new one, never a mix.
class Storage {
  public:
    virtual ~Storage() = default;
    /// Reads the stored blob. Must not throw.
    virtual StoredBlob read() = 0;
    /// Replaces the stored blob atomically. Returns false on failure.
    virtual bool write(const std::string& blob) = 0;
    /// Deletes the stored blob. Returns false on failure.
    virtual bool remove() = 0;
    /// When the stored blob was last written, as the operating system stamped it with its own
    /// clock (on POSIX the file's change time, which no call but the system clock sets), Unix
    /// seconds; nothing when there is none or the platform gives no such stamp. The clock
    /// guard (clock_guard.hpp) compares it with the Clock port, which a tool can fake for one
    /// process. The default gives none. Must not throw.
    virtual std::optional<std::int64_t> changedAtUnix() { return std::nullopt; }
};

/// Supplies wall-clock time so expiry and grace logic are testable.
class Clock {
  public:
    virtual ~Clock() = default;
    /// Seconds since the Unix epoch, UTC.
    virtual std::int64_t nowUnixSeconds() const = 0;
};

/// Reads the platform's machine ID, the input of fingerprint spec v1 (fingerprint.hpp, which
/// derives the device ID from it).
class Fingerprint {
  public:
    virtual ~Fingerprint() = default;
    /// The platform's name in spec v1: platform::kMacOS, kWindows or kLinux.
    virtual std::string_view platformName() const = 0;
    /// The raw machine ID (IOPlatformUUID, MachineGuid or /etc/machine-id), or nothing when
    /// it cannot be read. Must not throw.
    virtual std::optional<std::string> machineId() const = 0;
    /// The seller's own machine ID, which then identifies the computer instead of the
    /// platform's (sellerDeviceId). Nothing, as by default, for the platform's. Must not
    /// throw.
    virtual std::optional<std::string> sellerId() const { return std::nullopt; }
    /// The computer's name, when the seller allows it to identify a computer whose platform
    /// gives no usable machine ID (nameDeviceId). Nothing, as by default, when not allowed.
    /// Must not throw.
    virtual std::optional<std::string> computerName() const { return std::nullopt; }
};

/// Supplies the random bytes of request nonces, which make a captured answer useless to
/// replay to a later request.
class Entropy {
  public:
    virtual ~Entropy() = default;
    /// Fills out with size cryptographically secure random bytes. Returns false on failure.
    /// Must not throw.
    virtual bool fill(std::uint8_t* out, std::size_t size) = 0;
};

/// A cross-process lock guarding Storage, so concurrent plugin processes do not race.
class Lock {
  public:
    virtual ~Lock() = default;
    /// Tries to take the lock within timeoutMs milliseconds. Returns true when held.
    virtual bool acquire(int timeoutMs) = 0;
    /// Releases a held lock. Calling it without holding the lock is a no-op.
    virtual void release() = 0;
};

} // namespace afterglow
