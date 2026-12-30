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

namespace detail {

juce::File installerFolder(const juce::File& home, const juce::File& desktop) {
    const juce::File downloads = home.getChildFile("Downloads");
    return !downloads.isDirectory() && desktop.isDirectory() ? desktop : downloads;
}

juce::File fileIn(const juce::File& folder, const std::string& name) {
    // Joined by hand: juce::File::getChildFile reads a leading "~" as a home folder on macOS
    // and Linux, and ".." as the parent. The parent is checked all the same.
    const juce::String n = juce::String::fromUTF8(name.c_str());
    if (folder == juce::File() || n.isEmpty() || n == "." || n == ".." || n.containsAnyOf("/\\")) {
        return {};
    }
    const juce::File file(folder.getFullPathName() + juce::File::getSeparatorString() + n);
    return file.getParentDirectory() == folder && file.getFileName() == n ? file : juce::File();
}

namespace {

/// How long a part file must have gone without a write to be a crashed download's: longer than
/// any download goes without a byte (UpdateDownload::kIdleMs).
constexpr std::int64_t kAbandonedSeconds = std::int64_t{10} * 60;

/// What a download under way adds to the installer's name. Not ".part" alone, which browsers
/// add to theirs: one paused for a while must not look like ours to clear away.
constexpr const char* kPartEnd = ".update.part";

/// Deletes the part files for name that a download left when its host crashed: up to the whole
/// installer each, and one more for every crash.
void removeAbandonedParts(const juce::File& folder, const std::string& name) {
    for (int n = 1; n < 100; ++n) {
        const juce::File part = fileIn(folder, numberedFileName(name + kPartEnd, n));
        if (part != juce::File()) {
            platform::removeAbandoned(part.getFullPathName().toStdString(), kAbandonedSeconds);
        }
    }
}

/// A part file for name made new in folder, open in out: "Meridian 1.4.0.pkg.update.part", or a
/// numbered one when another download (another format of the plugin, say) has that. None
/// when the folder refuses it.
juce::File createPart(const juce::File& folder, const std::string& name, platform::NewFile& out) {
    if (!folder.createDirectory()) {
        return {};
    }
    removeAbandonedParts(folder, name);
    for (int n = 1; n < 100; ++n) {
        const juce::File part = fileIn(folder, numberedFileName(name + kPartEnd, n));
        const platform::Claim made = part == juce::File()
                                         ? platform::Claim::Failed
                                         : out.create(part.getFullPathName().toStdString());
        if (made != platform::Claim::Taken) {
            return made == platform::Claim::Done ? part : juce::File();
        }
    }
    return {};
}

/// Whether the file on disk is size bytes: the bytes checked were the ones received, and
/// another program could have written to the file meanwhile.
bool sizedOnDisk(const juce::File& file, std::uint64_t size) {
    return platform::regularFileSize(file.getFullPathName().toStdString()) ==
           std::optional<std::uint64_t>(size);
}

} // namespace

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
        try {
            thread_ = std::thread([this, l = std::move(link), folder] {
                try {
                    run(l, folder);
                } catch (...) { // no memory: the download ends, the host doesn't
                    interrupted();
                }
            });
        } catch (const std::system_error&) { // no thread to be had now: Download tries again
            interrupted();
        }
    }
}

void UpdateDownload::interrupted() {
    set([](DownloadView& v) {
        if (v.active()) { // not cancelled meanwhile
            v.phase = DownloadView::Phase::Failed;
            v.failure = kInterrupted;
        }
    });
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
    platform::NewFile out;
    const juce::File part = createPart(folder, name, out);
    if (part == juce::File()) {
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
        if (!out.write(data, n)) {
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
    unwritten = !out.close() || unwritten;
    const bool whole =
        status == 200 && !unwritten && check.matches() && sizedOnDisk(part, link.installer.size);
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
        const juce::File target = fileIn(part.getParentDirectory(), numberedFileName(name, n));
        if (target == juce::File()) {
            return {};
        }
        // Never replace what is there: the customer's own file or link, or an earlier
        // download. juce::File::exists() follows a link, and moveFileTo() deletes the target
        // first, so the check and the rename are one call that refuses a taken name.
        const platform::Claim moved = platform::renameNew(part.getFullPathName().toStdString(),
                                                          target.getFullPathName().toStdString());
        if (moved != platform::Claim::Taken) {
            return moved == platform::Claim::Done ? target : juce::File();
        }
    }
    return {};
}

} // namespace detail
} // namespace afterglow::juce_adapter
