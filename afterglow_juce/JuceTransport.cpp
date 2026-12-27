// JuceTransport: one blocking request per send(), through the platform's Connection. Included by
// afterglow_juce.cpp.

// curl called directly; a build that loads its symbols lazily can't, and goes through JUCE.
#if (JUCE_LINUX || JUCE_BSD) && JUCE_USE_CURL && !JUCE_LOAD_CURL_SYMBOLS_LAZILY
#define AFTERGLOW_CURL_TRANSPORT 1
#else
#define AFTERGLOW_CURL_TRANSPORT 0
#endif

#if !AFTERGLOW_CURL_TRANSPORT // which checks the length itself
namespace afterglow::juce_adapter {
namespace {

/// Whether `read` bytes are the whole body of an answer whose Content-Length was `expected` (-1:
/// none given). A connection lost mid-body can end the read early without an error: JUCE's
/// WebInputStream does that on macOS, on every version tested. An encoded body is safe: the
/// system stacks that decode it report no length, and the others don't ask for encoding.
bool wholeBody(juce::int64 expected, std::size_t read) noexcept {
    return expected < 0 || static_cast<juce::int64>(read) == expected;
}

} // namespace
} // namespace afterglow::juce_adapter
#endif

#if JUCE_MAC || JUCE_IOS
#include "JuceTransportApple.mm"
#elif AFTERGLOW_CURL_TRANSPORT
#include "JuceTransportCurl.cpp"
#else
#include "JuceTransportWeb.cpp"
#endif

namespace afterglow::juce_adapter {

bool secureApiBase(const juce::String& base) {
    if (base.startsWithIgnoreCase("https://")) {
        return true;
    }
    if (!base.startsWithIgnoreCase("http://")) {
        return false;
    }
    // host[:port][/path]. The host is the whole name: "http://localhost.example.com" is not
    // localhost, and neither is "http://localhost@example.com".
    const juce::String authority = base.substring(7).upToFirstOccurrenceOf("/", false, false);
    if (authority.containsChar('@')) {
        return false;
    }
    const int hostEnd =
        authority.startsWithChar('[') ? authority.indexOfChar(']') + 1 : authority.indexOfChar(':');
    const juce::String host = hostEnd < 0 ? authority : authority.substring(0, hostEnd);
    const juce::String port = hostEnd < 0 ? juce::String() : authority.substring(hostEnd);
    if (port.isNotEmpty() &&
        !(port.startsWithChar(':') && port.substring(1).containsOnly("0123456789"))) {
        return false;
    }
    return host == "127.0.0.1" || host.equalsIgnoreCase("localhost") || host == "[::1]";
}

JuceTransport::JuceTransport(juce::String base)
    : base_(std::move(base)), secure_(secureApiBase(base_)),
      connection_(std::make_unique<Connection>()) {}

JuceTransport::~JuceTransport() = default;

HttpResponse JuceTransport::send(const HttpRequest& request) {
    if (!secure_) {
        return {}; // never in the clear: see secureApiBase()
    }
    try {
        return connection_->send(base_ + juce::String(request.path), request, timeoutMs_.load(),
                                 deadlineMs_.load());
    } catch (const std::system_error&) { // no thread to be had for its watcher: no answer
        return {};
    }
}

int JuceTransport::fetch(const juce::String& url, const Sink& sink, int idleMs) {
    // idleMs is its per-wait timeout too: NSURLSession's request timeout is an idle limit
    // itself, and the API's 10 seconds would cut a slow download there. WinINet and curl take
    // it as the connection's timeout only; a stall is the Stall watcher's.
    try {
        return connection_->fetch(url, sink, idleMs, idleMs);
    } catch (const std::system_error&) { // as send()
        return 0;
    }
}

void JuceTransport::cancel() {
    connection_->cancel();
}

void JuceTransport::reset() {
    connection_->reset();
}

} // namespace afterglow::juce_adapter
