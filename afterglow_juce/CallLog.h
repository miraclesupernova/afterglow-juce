/// @file CallLog.h
/// What diagnostics know beyond the licence: the server calls this run made, and facts about
/// the build and the licence folder. Nothing here holds a secret or a personal value.
#pragma once

#include <afterglow/device_details.hpp>
#include <afterglow/ports.hpp>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace afterglow::juce_adapter {

/// One server call, as diagnostics show it.
struct CallRecord {
    std::uint64_t seq = 0;   ///< 1, 2, ... in this run, in the order sent.
    std::int64_t atUnix = 0; ///< When it was sent, on this computer's clock.
    std::string method;      ///< "GET", "POST".
    std::string path;        ///< "/v1/client/activations", without any query.
    int status = 0;          ///< The HTTP status; 0 when no answer came.
    std::int64_t ms = 0;     ///< How long it took, start to end.
    std::string requestId;   ///< The Request-Id sent; empty when entropy failed.
};

namespace detail {

/// A Transport that passes each request on and keeps the last kKept calls. Its calls come from
/// the worker; recent() may be read from any thread.
class RecordingTransport final : public Transport {
  public:
    static constexpr std::size_t kKept = 10;

    RecordingTransport(Transport& inner, const Clock& clock) : inner_(inner), clock_(clock) {}
    HttpResponse send(const HttpRequest& request) override;
    /// The calls kept, newest first.
    std::vector<CallRecord> recent() const;
    /// How many calls were sent in this run.
    std::uint64_t made() const;

  private:
    Transport& inner_;
    const Clock& clock_;
    mutable std::mutex mutex_;
    std::deque<CallRecord> calls_; // newest first
    std::uint64_t seq_ = 0;
};

} // namespace detail

/// What a backend tells diagnostics about this build and its licence folder.
struct DiagnosticsFacts {
    DeviceDetails build;       ///< Plugin version, format, host and OS; never the computer's name.
    std::string apiBase;       ///< The API base, only when it isn't the production one.
    std::string folder;        ///< The licence folder, home written as "~"; empty when none.
    bool folderExists = false; ///< As found when the View was made.
    bool fileExists = false;   ///< The licence file, likewise.
    std::vector<CallRecord> calls; ///< RecordingTransport::recent().
};

/// path with the user's home folder written as "~", so a user name stays out of a report.
std::string withoutHome(const std::string& path, const std::string& home);

} // namespace afterglow::juce_adapter
