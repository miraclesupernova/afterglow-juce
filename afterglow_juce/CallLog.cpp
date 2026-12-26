// RecordingTransport and the facts diagnostics show. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace detail {

HttpResponse RecordingTransport::send(const HttpRequest& request) {
    CallRecord call;
    call.atUnix = clock_.nowUnixSeconds();
    call.method = request.method;
    call.path = request.path.substr(0, request.path.find('?'));
    const auto id = request.headers.find(std::string(kRequestIdHeader));
    if (id != request.headers.end()) {
        call.requestId = id->second;
    }
    const double started = juce::Time::getMillisecondCounterHiRes();
    HttpResponse response = inner_.send(request);
    call.ms = static_cast<std::int64_t>(juce::Time::getMillisecondCounterHiRes() - started);
    call.status = response.status;
    const std::lock_guard<std::mutex> lock(mutex_);
    call.seq = ++seq_;
    calls_.push_front(std::move(call));
    if (calls_.size() > kKept) {
        calls_.pop_back();
    }
    return response;
}

std::vector<CallRecord> RecordingTransport::recent() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return {calls_.begin(), calls_.end()};
}

std::uint64_t RecordingTransport::made() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return seq_;
}

} // namespace detail

std::string withoutHome(const std::string& path, const std::string& home) {
    if (home.empty() || path.compare(0, home.size(), home) != 0) {
        return path;
    }
    // Only a whole folder name: /Users/zoe must not shorten /Users/zoey.
    if (path.size() > home.size() && path[home.size()] != '/' && path[home.size()] != '\\') {
        return path;
    }
    return "~" + path.substr(home.size());
}

} // namespace afterglow::juce_adapter
