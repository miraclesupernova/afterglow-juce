// JuceTransport's Connection over juce::WebInputStream: WinINet on Windows. Included by
// JuceTransport.cpp there, and on a Linux build that loads curl's symbols lazily, which can't
// call curl itself (JuceTransportCurl.cpp): there cancel() waits for a connection being made.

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

/// Aborts a fetch that stops making progress: a thread that cancels the stream when idleMs pass
/// with no piece read.
class Stall {
  public:
    Stall(juce::WebInputStream& stream, int idleMs)
        : watcher_([this, &stream, idleMs] {
              std::unique_lock<std::mutex> lock(m_);
              for (;;) {
                  const std::uint64_t seen = pieces_;
                  if (cv_.wait_for(lock, std::chrono::milliseconds(idleMs),
                                   [this] { return done_; })) {
                      return;
                  }
                  if (pieces_ == seen) {
                      stalled_ = true;
                      stream.cancel();
                      return;
                  }
              }
          }) {}
    ~Stall() { end(); }
    Stall(const Stall&) = delete;
    Stall& operator=(const Stall&) = delete;

    /// A piece arrived.
    void progressed() {
        const std::lock_guard<std::mutex> lock(m_);
        ++pieces_;
    }
    /// The fetch ended: stop watching. Returns whether it had stalled.
    bool end() {
        {
            const std::lock_guard<std::mutex> lock(m_);
            done_ = true;
        }
        cv_.notify_all();
        if (watcher_.joinable()) {
            watcher_.join();
        }
        return stalled_;
    }

  private:
    std::mutex m_;
    std::condition_variable cv_;
    std::uint64_t pieces_ = 0; // guarded by m_
    bool done_ = false;        // guarded by m_
    bool stalled_ = false;     // written by the watcher before it ends; read after join
    std::thread watcher_;
};

} // namespace

class JuceTransport::Connection {
  public:
    /// Sends one request and waits for its answer, at most deadlineMs: status 0 if it failed.
    HttpResponse send(const juce::String& url, const HttpRequest& request, int timeoutMs,
                      int deadlineMs);
    /// JuceTransport::fetch().
    int fetch(const juce::String& url, const Sink& sink, int timeoutMs, int idleMs);
    /// Aborts the request in flight and refuses every later one until reset(). Any thread.
    void cancel();
    void reset() {
        const std::lock_guard<std::mutex> lock(mutex_);
        cancelled_ = false;
    }

  private:
    /// Forgets the stream however the request ends, a watcher thread that can't start included:
    /// cancel() may come at any time.
    struct InFlight {
        explicit InFlight(Connection& c) : connection(c) {}
        ~InFlight() {
            const std::lock_guard<std::mutex> lock(connection.mutex_);
            connection.current_ = nullptr;
        }
        InFlight(const InFlight&) = delete;
        InFlight& operator=(const InFlight&) = delete;
        Connection& connection;
    };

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
    const InFlight inFlight(*this); // ends after the watcher, before the stream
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
            response.retryAfter =
                stream.getResponseHeaders().getValue("Retry-After", {}).toStdString();
            response.body.assign(static_cast<const char*>(body.getData()), body.getDataSize());
        }
    }
    const bool late = deadline.end();
    const std::lock_guard<std::mutex> lock(mutex_);
    if (cancelled_ || late) {
        return HttpResponse{};
    }
    return response;
}

int JuceTransport::Connection::fetch(const juce::String& url, const Sink& sink, int timeoutMs,
                                     int idleMs) {
    juce::WebInputStream stream(juce::URL(url), false);
    stream.withConnectionTimeout(timeoutMs).withNumRedirectsToFollow(0);
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (cancelled_) {
            return 0;
        }
        current_ = &stream;
    }
    const InFlight inFlight(*this); // ends after the watcher, before the stream
    Stall stall(stream, idleMs);
    int status = 0;
    bool whole = false;
    if (stream.connect(nullptr) && !stream.isError()) {
        status = stream.getStatusCode();
        if (status == 200) { // another answer's body is not read
            std::vector<std::uint8_t> piece(std::size_t{64} * 1024);
            std::uint64_t got = 0;
            bool refused = false;
            while (!stream.isExhausted()) {
                const int n = stream.read(piece.data(), static_cast<int>(piece.size()));
                if (n <= 0) {
                    break;
                }
                stall.progressed();
                if (!sink(piece.data(), static_cast<std::size_t>(n))) {
                    refused = true;
                    break;
                }
                got += static_cast<std::uint64_t>(n);
            }
            whole = !refused && !stream.isError() &&
                    wholeBody(stream.getTotalLength(), static_cast<std::size_t>(got));
        }
    }
    const bool stalled = stall.end();
    const std::lock_guard<std::mutex> lock(mutex_);
    if (cancelled_ || stalled || status == 0) {
        return 0;
    }
    return status != 200 || whole ? status : 0;
}

void JuceTransport::Connection::cancel() {
    const std::lock_guard<std::mutex> lock(mutex_);
    cancelled_ = true;
    if (current_ != nullptr) {
        current_->cancel();
    }
}

} // namespace afterglow::juce_adapter
