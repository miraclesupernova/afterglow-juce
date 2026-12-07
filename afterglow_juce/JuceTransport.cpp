// JuceTransport: one blocking request per send(), through the platform's Connection. Included by
// afterglow_juce.cpp.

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

#if JUCE_MAC || JUCE_IOS
#include "JuceTransportApple.mm"
#else
#include "JuceTransportWeb.cpp"
#endif

namespace afterglow::juce_adapter {

JuceTransport::JuceTransport(juce::String base)
    : base_(std::move(base)), connection_(std::make_unique<Connection>()) {}

JuceTransport::~JuceTransport() = default;

HttpResponse JuceTransport::send(const HttpRequest& request) {
    return connection_->send(base_ + juce::String(request.path), request, timeoutMs_.load(),
                             deadlineMs_.load());
}

int JuceTransport::fetch(const juce::String& url, const Sink& sink, int idleMs) {
    // idleMs is its per-wait timeout too: NSURLSession's request timeout is an idle limit
    // itself, and the API's 10 seconds would cut a slow download there. WinHTTP and curl take
    // it as the connection's timeout only; a stall is the Stall watcher's.
    return connection_->fetch(url, sink, idleMs, idleMs);
}

void JuceTransport::cancel() {
    connection_->cancel();
}

void JuceTransport::reset() {
    connection_->reset();
}

} // namespace afterglow::juce_adapter
