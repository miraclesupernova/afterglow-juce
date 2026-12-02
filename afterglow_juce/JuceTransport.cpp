// JuceTransport: one blocking request per send(). Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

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
        if (!stream.isError() && body.getDataSize() <= kMaxBodyBytes) {
            response.status = stream.getStatusCode();
            response.body.assign(static_cast<const char*>(body.getData()), body.getDataSize());
        }
    }
    const std::lock_guard<std::mutex> lock(mutex_);
    current_ = nullptr;
    if (cancelled_.load()) {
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
