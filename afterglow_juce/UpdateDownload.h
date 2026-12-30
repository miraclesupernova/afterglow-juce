/// @file UpdateDownload.h
/// The offered update's installer, downloaded by the plugin into the Downloads folder: on a
/// thread of its own, so the licence never waits on it, through a fetch of its own, so
/// cancelling it never cancels a licence request.
///
/// - The bytes go to an ".update.part" file beside where the installer will be, made new (one
///   already there is another download's: this one takes the next name), checked as they arrive
///   (afterglow/download.hpp): never more than the installer's size, and at the end exactly its
///   size and SHA-256, and the file on disk its size. Anything else removes the part file;
///   one a crashed host left is removed by the next download of that installer.
/// - The installer keeps the server's name, made safe; a file already there is never replaced:
///   "Meridian 1.4.0 (2).pkg".
/// - Nothing is run. The screen says where the file is and to quit the host before opening it.
/// - cancel() ends a download from any thread; the destructor cancels and waits for the thread,
///   so nothing outlives the plugin's binary.
#pragma once

#include <afterglow/download.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace afterglow::juce_adapter {

/// What the screens show of a download.
struct DownloadView {
    enum class Phase {
        Idle,        ///< None, or cancelled.
        Asking,      ///< Asking the server for the link.
        Downloading, ///< received of size bytes so far.
        Saved,       ///< file is the installer, checked.
        Failed,      ///< failure says why.
    };
    Phase phase = Phase::Idle;
    std::string version;        ///< The release fetched.
    std::uint64_t received = 0; ///< Bytes so far.
    std::uint64_t size = 0;     ///< The installer's size.
    juce::File folder;          ///< Where it goes.
    juce::File file;            ///< When Saved.
    std::string failure;        ///< When Failed: a server code, or one of UpdateDownload's.

    /// Under way: the screen offers Cancel.
    bool active() const noexcept { return phase == Phase::Asking || phase == Phase::Downloading; }
    /// received of size, 0 to 100.
    int percent() const noexcept { return size == 0 ? 0 : static_cast<int>(received * 100 / size); }
};

/// Fetches a URL's body in pieces (JuceTransport::fetch in production; tests serve their own).
class InstallerFetch {
  public:
    virtual ~InstallerFetch() = default;
    /// 200 when the whole body went to sink; another status, or 0 on any failure.
    virtual int fetch(const std::string& url, const JuceTransport::Sink& sink) = 0;
    /// Ends the fetch in flight and refuses new ones until reset(). Any thread.
    virtual void cancel() = 0;
    virtual void reset() = 0;
};

/// The production fetch: a JuceTransport of its own, stopping after kIdleMs without a byte.
std::unique_ptr<InstallerFetch> makeInstallerFetch();

namespace detail {

/// Where installers are saved: home's Downloads folder when there is one, else desktop when it
/// exists, else home's Downloads, which the download then makes. Never makes a Desktop folder.
juce::File installerFolder(const juce::File& home, const juce::File& desktop);

/// The file called name in folder, and never anywhere else: none when name is empty, "." or
/// "..", or holds a separator. A leading "~" is part of the name, not a home folder.
juce::File fileIn(const juce::File& folder, const std::string& name);

/// One download at a time, for one controller.
class UpdateDownload {
  public:
    /// Failure codes of its own.
    static constexpr const char* kUnavailable = "DOWNLOAD_UNAVAILABLE"; ///< No fetch or folder.
    static constexpr const char* kInterrupted = "DOWNLOAD_INTERRUPTED"; ///< Cut, stalled, a status.
    static constexpr const char* kCorrupt = "DOWNLOAD_CORRUPT";    ///< Not the published bytes.
    static constexpr const char* kNotSaved = "DOWNLOAD_NOT_SAVED"; ///< The folder refused it.
    /// How long a download may go without a byte.
    static constexpr int kIdleMs = 60'000;

    /// changed is called, from any of its threads, when the state changes: at most once per
    /// percent while downloading.
    explicit UpdateDownload(std::function<void()> changed);
    ~UpdateDownload();
    UpdateDownload(const UpdateDownload&) = delete;
    UpdateDownload& operator=(const UpdateDownload&) = delete;

    /// Where installers go and how they are fetched (worker, at the start). Without both,
    /// every download fails with kUnavailable.
    void attach(std::unique_ptr<InstallerFetch> fetch, juce::File folder);
    /// Starts asking for version's link (worker). False when a download is under way.
    bool begin(const std::string& version);
    /// The server's link: downloads it on the download thread (worker, after begin()).
    /// Nothing when cancelled since begin().
    void start(DownloadLink link);
    /// The link was refused or unreachable (worker, after begin()).
    void fail(const std::string& code);
    /// Ends the download under way, removing its part file. Any thread.
    void cancel();
    /// The state now. Any thread.
    DownloadView state() const;

  private:
    void run(DownloadLink link, juce::File folder);
    /// Moves the checked part file to the installer's name, or a numbered one.
    juce::File keep(const juce::File& part, const std::string& name);
    void set(const std::function<void(DownloadView&)>& change);
    /// A download under way ends as interrupted, to be tried again.
    void interrupted();

    std::function<void()> changed_;
    mutable std::mutex m_;
    DownloadView view_;                     // guarded by m_
    bool cancelled_ = false;                // guarded by m_
    std::unique_ptr<InstallerFetch> fetch_; // set once by attach(), before any download
    juce::File folder_;
    std::thread thread_; // the download thread; joined before the next and at the end
};

} // namespace detail
} // namespace afterglow::juce_adapter
