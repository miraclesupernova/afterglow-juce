// UpdateDownload: the installer's fetch, checked into the Downloads folder. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

class TransportFetch final : public InstallerFetch {
  public:
    int fetch(const std::string& url, const JuceTransport::Sink& sink) override {
        return transport_.fetch(juce::String(url), sink, UpdateDownload::kIdleMs);
    }
    void cancel() override { transport_.cancel(); }
    void reset() override { transport_.reset(); }

  private:
    JuceTransport transport_{juce::String()}; // fetch() takes whole URLs
};

} // namespace

std::unique_ptr<InstallerFetch> makeInstallerFetch() {
    return std::make_unique<TransportFetch>();
}

juce::File installerFolder(const juce::File& home, const juce::File& desktop) {
    const juce::File downloads = home.getChildFile("Downloads");
    return !downloads.isDirectory() && desktop.isDirectory() ? desktop : downloads;
}

UpdateDownload::UpdateDownload(std::function<void()> changed) : changed_(std::move(changed)) {}

UpdateDownload::~UpdateDownload() {
    cancel();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void UpdateDownload::attach(std::unique_ptr<InstallerFetch> fetch, juce::File folder) {
    const std::lock_guard<std::mutex> lock(m_);
    fetch_ = std::move(fetch);
    folder_ = std::move(folder);
}

void UpdateDownload::set(const std::function<void(DownloadView&)>& change) {
    {
        const std::lock_guard<std::mutex> lock(m_);
        change(view_);
    }
    if (changed_) {
        changed_();
    }
}

bool UpdateDownload::begin(const std::string& version) {
    {
        const std::lock_guard<std::mutex> lock(m_);
        if (view_.active()) {
            return false;
        }
    }
    if (thread_.joinable()) {
        thread_.join(); // the last download's: ended, or cancelled and ending
    }
    {
        // Only now: a cancelled download still deciding whether to keep its file reads this.
        const std::lock_guard<std::mutex> lock(m_);
        cancelled_ = false;
    }
    set([&](DownloadView& v) {
        v = DownloadView{};
        v.phase = DownloadView::Phase::Asking;
        v.version = version;
        v.folder = folder_;
    });
    return true;
}

void UpdateDownload::fail(const std::string& code) {
    set([&](DownloadView& v) {
        if (v.phase == DownloadView::Phase::Asking) {
            v.phase = DownloadView::Phase::Failed;
            v.failure = code;
        }
    });
}

void UpdateDownload::start(DownloadLink link) {
    juce::File folder;
    {
        const std::lock_guard<std::mutex> lock(m_);
        if (cancelled_ || view_.phase != DownloadView::Phase::Asking) {
            return;
        }
        if (fetch_ == nullptr || folder_ == juce::File()) {
            view_.phase = DownloadView::Phase::Failed;
            view_.failure = kUnavailable;
        } else {
            // Under the lock, so a cancel can't fall between it and the flag. Safe: no fetch runs
            // now (begin() joined the last), and the fetch never calls in for an old request.
            fetch_->reset();
            view_.phase = DownloadView::Phase::Downloading;
            view_.size = link.installer.size;
            folder = folder_;
        }
    }
    if (changed_) {
        changed_();
    }
    if (folder != juce::File()) {
        thread_ = std::thread([this, l = std::move(link), folder] { run(l, folder); });
    }
}

void UpdateDownload::cancel() {
    bool was = false;
    InstallerFetch* fetch = nullptr;
    {
        const std::lock_guard<std::mutex> lock(m_);
        cancelled_ = true;
        fetch = fetch_.get();
        was = view_.active();
        if (was) {
            view_ = DownloadView{};
        }
    }
    // Outside the lock: the fetch's own lock is held while it hands this object a piece, so
    // taking them in the other order here could deadlock. fetch_ is set once, before any
    // download, and lives as long as this object.
    if (fetch != nullptr) {
        fetch->cancel();
    }
    if (was && changed_) {
        changed_();
    }
}

DownloadView UpdateDownload::state() const {
    const std::lock_guard<std::mutex> lock(m_);
    return view_;
}

void UpdateDownload::run(DownloadLink link, juce::File folder) {
    const std::string name = installerFileName(link.installer.fileName);
    const auto failed = [this](const char* code) {
        set([code](DownloadView& v) {
            if (v.phase == DownloadView::Phase::Downloading) {
                v.phase = DownloadView::Phase::Failed;
                v.failure = code;
            }
        });
    };
    const juce::File part =
        folder.createDirectory()
            ? folder.getNonexistentChildFile(juce::String::fromUTF8(name.c_str()), ".part", false)
            : juce::File();
    auto out = part == juce::File() ? nullptr : std::make_unique<juce::FileOutputStream>(part);
    if (out == nullptr || !out->openedOk()) {
        failed(kNotSaved);
        return;
    }
    InstallerCheck check(link.installer);
    bool unwritten = false;
    int shown = -1;
    const int status = fetch_->fetch(link.url, [&](const std::uint8_t* data, std::size_t n) {
        if (!check.add(data, n)) {
            return false; // more than the installer: not it
        }
        if (!out->write(data, n)) {
            unwritten = true;
            return false;
        }
        const int percent = static_cast<int>(check.fraction() * 100);
        if (percent != shown) { // once a percent, not once a piece
            shown = percent;
            set([&check](DownloadView& v) { v.received = check.received(); });
        }
        return true;
    });
    out->flush();
    unwritten = unwritten || out->getStatus().failed();
    out.reset();
    const bool whole = status == 200 && !unwritten && check.matches();
    bool cancelled = false;
    bool kept = false;
    {
        // One step under the lock: a cancel before it removes the file, one after it finds the
        // download saved. Never a file kept while the screen says nothing.
        const std::lock_guard<std::mutex> lock(m_);
        cancelled = cancelled_;
        if (!cancelled && whole) {
            const juce::File file = keep(part, name);
            kept = file != juce::File();
            if (kept) {
                view_.phase = DownloadView::Phase::Saved;
                view_.received = check.received();
                view_.file = file;
            }
        }
    }
    if (kept) {
        if (changed_) {
            changed_();
        }
        return;
    }
    part.deleteFile();
    if (!cancelled) {
        failed(unwritten || whole ? kNotSaved : status != 200 ? kInterrupted : kCorrupt);
    }
}

juce::File UpdateDownload::keep(const juce::File& part, const std::string& name) {
    for (int n = 1; n < 100; ++n) {
        const juce::File target = part.getParentDirectory().getChildFile(
            juce::String::fromUTF8(numberedFileName(name, n).c_str()));
        // Never replace a file already there: the customer's own, or an earlier download.
        if (!target.exists()) {
            return part.moveFileTo(target) ? target : juce::File();
        }
    }
    return {};
}

} // namespace afterglow::juce_adapter
