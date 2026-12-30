// LicenseWorker's content keys: taken from the licence on the worker, used from any thread
// but the audio one. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

void LicenseWorker::keepContentKeys(const Licensing& l) {
    const auto released = l.contentKeys();
    {
        const std::lock_guard<std::mutex> lock(contentMutex_);
        for (const auto& key : released) {
            // Only ever added to: what a session has opened, it can open again until the host
            // closes the plugin, whatever became of the licence since.
            if (std::find(contentKeys_.begin(), contentKeys_.end(), key) == contentKeys_.end()) {
                contentKeys_.push_back(key);
                keyWanted_.store(false, std::memory_order_release); // may be the one: try it
            }
        }
        contentRead_ = true;
    }
    contentReady_.notify_all();
}

OpenedContent LicenseWorker::openContent(const void* data, std::size_t size, bool wait) const {
    std::vector<ContentKey> keys;
    {
        std::unique_lock<std::mutex> lock(contentMutex_);
        if (wait) {
            contentReady_.wait_for(lock,
                                   std::chrono::milliseconds(LicenseController::kContentWaitMs),
                                   [this] { return contentRead_; });
        }
        keys = contentKeys_;
    }
    auto out = afterglow::openContent(keys, data, size);
    if (out.status == OpenedContent::Result::Locked || out.status == OpenedContent::Result::NoKey) {
        const std::lock_guard<std::mutex> lock(contentMutex_);
        // Not when a key came while this was opening: that one is tried first.
        if (contentKeys_.size() == keys.size() &&
            !keyWanted_.exchange(true, std::memory_order_acq_rel)) {
            wake_.signal();
        }
    }
    return out;
}

} // namespace afterglow::juce_adapter::detail
