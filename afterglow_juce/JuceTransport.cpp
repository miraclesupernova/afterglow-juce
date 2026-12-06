// JuceTransport: one blocking request per send(). Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// Aborts a stream that outlives its deadline: a thread that waits for the request to end
/// and cancels it if the deadline comes first.
class Deadline {
  public:
    Deadline(juce::WebInputStream& stream, int ms)
        : watcher_([this, &stream, ms] {
              std::unique_lock<std::mutex> lock(m_);
              if (!cv_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return done_; })) {
                  passed_ = true;
                  stream.cancel();
              }
          }) {}
    ~Deadline() { end(); }
    Deadline(const Deadline&) = delete;
    Deadline& operator=(const Deadline&) = delete;

    /// The request ended (or is being abandoned): stop watching. Returns whether the
    /// deadline passed first.
    bool end() {
        {
            const std::lock_guard<std::mutex> lock(m_);
            done_ = true;
        }
        cv_.notify_all();
        if (watcher_.joinable()) {
            watcher_.join();
        }
        return passed_;
    }

  private:
    std::mutex m_;
    std::condition_variable cv_;
    bool done_ = false;
    bool passed_ = false; // written by the watcher before it ends; read after join
    std::thread watcher_;
};

/// Whether a body of `read` bytes is the whole of what the server sent. On macOS, JUCE (7.0.3
/// to 9.0.6, at least) ends the read of a connection lost mid-body early and reports no error,
/// so the length is checked against Content-Length. An encoded body is safe: NSURLSession decodes
/// it and JUCE then reports no length, and JUCE's libcurl and WinHTTP don't ask for encoding.
bool whole(juce::WebInputStream& stream, std::size_t read) {
    const auto expected = stream.getTotalLength(); // -1: the server gave no length
    return expected < 0 || static_cast<juce::int64>(read) == expected;
}

} // namespace

HttpResponse JuceTransport::send(const HttpRequest& request) {
    HttpResponse response;
    const juce::URL url =
        juce::URL(base_ + juce::String(request.path))
            .withPOSTData(juce::MemoryBlock(request.body.data(), request.body.size()));
    juce::String headers;
    for (const auto& [key, value] : request.headers) {
        headers << juce::String(key) << ": " << juce::String(value) << "\r\n";
    }
    juce::WebInputStream stream(url, true);
    stream.withExtraHeaders(headers)
        .withCustomRequestCommand(juce::String(request.method))
        .withConnectionTimeout(timeoutMs_.load())
        .withNumRedirectsToFollow(0);
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (cancelled_.load()) {
            return response;
        }
        current_ = &stream;
    }
    Deadline deadline(stream, deadlineMs_.load());
    const bool connected = stream.connect(nullptr);
    if (connected && !stream.isError()) {
        juce::MemoryOutputStream body;
        char buf[4096];
        while (!stream.isExhausted() && body.getDataSize() <= kMaxBodyBytes) {
            const int n = stream.read(buf, sizeof buf);
            if (n <= 0) {
                break;
            }
            body.write(buf, static_cast<std::size_t>(n));
        }
        if (!stream.isError() && whole(stream, body.getDataSize()) &&
            body.getDataSize() <= kMaxBodyBytes) {
            response.status = stream.getStatusCode();
            response.body.assign(static_cast<const char*>(body.getData()), body.getDataSize());
        }
    }
    const bool late = deadline.end();
    const std::lock_guard<std::mutex> lock(mutex_);
    current_ = nullptr;
    if (cancelled_.load() || late) {
        return HttpResponse{};
    }
    return response;
}

void JuceTransport::cancel() {
    const std::lock_guard<std::mutex> lock(mutex_);
    cancelled_.store(true);
    if (current_ != nullptr) {
        current_->cancel();
    }
}

} // namespace afterglow::juce_adapter
