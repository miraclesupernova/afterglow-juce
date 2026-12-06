// JuceTransport's Connection over juce::WebInputStream: WinHTTP on Windows, libcurl on Linux.
// Included by JuceTransport.cpp everywhere but Apple.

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

} // namespace

class JuceTransport::Connection {
  public:
    /// Sends one request and waits for its answer, at most deadlineMs: status 0 if it failed.
    HttpResponse send(const juce::String& url, const HttpRequest& request, int timeoutMs,
                      int deadlineMs);
    /// Aborts the request in flight and refuses every later one until reset(). Any thread.
    void cancel();
    void reset() {
        const std::lock_guard<std::mutex> lock(mutex_);
        cancelled_ = false;
    }

  private:
    std::mutex mutex_;
    bool cancelled_ = false;                  // guarded by mutex_
    juce::WebInputStream* current_ = nullptr; // guarded by mutex_
};

HttpResponse JuceTransport::Connection::send(const juce::String& url, const HttpRequest& request,
                                             int timeoutMs, int deadlineMs) {
    HttpResponse response;
    const auto withBody =
        juce::URL(url).withPOSTData(juce::MemoryBlock(request.body.data(), request.body.size()));
    juce::String headers;
    for (const auto& [key, value] : request.headers) {
        headers << juce::String(key) << ": " << juce::String(value) << "\r\n";
    }
    juce::WebInputStream stream(withBody, true);
    stream.withExtraHeaders(headers)
        .withCustomRequestCommand(juce::String(request.method))
        .withConnectionTimeout(timeoutMs)
        .withNumRedirectsToFollow(0);
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (cancelled_) {
            return response;
        }
        current_ = &stream;
    }
    Deadline deadline(stream, deadlineMs);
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
        if (!stream.isError() && wholeBody(stream.getTotalLength(), body.getDataSize()) &&
            body.getDataSize() <= kMaxBodyBytes) {
            response.status = stream.getStatusCode();
            response.body.assign(static_cast<const char*>(body.getData()), body.getDataSize());
        }
    }
    const bool late = deadline.end();
    const std::lock_guard<std::mutex> lock(mutex_);
    current_ = nullptr;
    if (cancelled_ || late) {
        return HttpResponse{};
    }
    return response;
}

void JuceTransport::Connection::cancel() {
    const std::lock_guard<std::mutex> lock(mutex_);
    cancelled_ = true;
    if (current_ != nullptr) {
        current_->cancel();
    }
}

} // namespace afterglow::juce_adapter
