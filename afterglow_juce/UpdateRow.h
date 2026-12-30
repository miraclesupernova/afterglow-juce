/// @file UpdateRow.h
/// The update offer under the licence details, and its download. Its parts are children of the
/// screen that holds it, laid out by it.
/// - An update with an installer for this computer: "Download 1.4.0" fetches it into Downloads,
///   with its progress and Cancel; once checked, where it is, to quit the DAW before opening it,
///   and "Show file". One moved or deleted since is offered again. A failed download offers to try
///   again and the download page.
/// - An update without one (or a server too old to name it): "Download 1.4.0" opens the
///   download page, as does "See upgrade" for a release the licence doesn't cover.
/// - A trial's update, which has no installer and nothing on the portal: "Version 1.4.0 is
///   available from the seller.", with "Buy to update" opening the build's buy link when it has
///   one.
/// - "Skip this version" stops offering it on this computer; a newer one shows again.
/// Message thread only.
#pragma once

namespace afterglow::juce_adapter {

class LicenseController;

namespace detail {

/// How much of a download is here: a bar, for the eye only (the line beside it says the
/// percentage).
class Meter : public juce::Component {
  public:
    Meter();
    void setPercent(int percent);
    void paint(juce::Graphics& g) override;

  private:
    int percent_ = 0;
};

} // namespace detail

/// The offer's line and buttons.
class UpdateRow {
  public:
    /// Adds its parts to parent, hidden. The controller must outlive it.
    UpdateRow(juce::Component& parent, LicenseController& controller);

    /// Opens a page in the browser (the screen's opener).
    std::function<void(const juce::String& url)> openPage;
    /// Shows a saved installer in Finder or Explorer; the default reveals it.
    std::function<void(const juce::File& file)> reveal = [](const juce::File& f) {
        detail::revealFile(f);
    };

    /// Has the screen show() again: the row found something out by itself.
    std::function<void()> changed;

    /// Shows a download under way, else, while the licence is in use (inUse), what view
    /// offers, in text's words; hides everything when there is neither. primary: its first
    /// button may be the window's primary (the state has no other).
    void show(const View& view, const ScreenText& text, bool inUse, bool primary = false);
    /// Hides what show() showed, for a window with no room for it, or brings it back.
    void setShown(bool shown);
    /// Whether show() showed a download under way.
    bool downloading() const { return primaryDoes_ == Do::Cancel; }
    bool isVisible() const { return line_.isVisible(); }
    /// Lays the parts out from the top of area, taking the rows they need (and a gap under
    /// them) from it: the line, then the buttons. Leaves area alone when hidden.
    void layOut(juce::Rectangle<int>& area);
    /// Lays the parts out from the top of area: the line, then gap, then the buttons,
    /// rowHeight tall and across apart; a button that doesn't fit beside the first goes on a
    /// row of its own, gap under it. A download under way has its bar under the line and Cancel
    /// beside both. Returns the bottom of what it placed (area's top when
    /// hidden), past area's own where it needs more.
    int layOutFrom(juce::Rectangle<int> area, int rowHeight = 36, int gap = 8, int across = 8);
    /// The line, for the screen's colours.
    juce::Label& line() noexcept { return line_; }
    /// The buttons, for the screen's focus order and its primary.
    juce::TextButton& first() noexcept { return primary_; }
    juce::TextButton& second() noexcept { return secondary_; }

  private:
    enum class Do { Nothing, Download, Cancel, OpenPage, OpenBuy, Reveal, Skip };
    void clicked(Do what);
    void showOffer(const View& view, const UpdateOffer& offer, const ScreenText& text);
    void set(const juce::String& words, Do first, const juce::String& firstWords, Do second,
             const juce::String& secondWords);

    LicenseController& controller_;
    detail::ScreenLabel line_{TextRole::Body};
    detail::Meter meter_; ///< Under the line while a download runs.
    juce::TextButton primary_, secondary_;
    Do primaryDoes_ = Do::Nothing, secondaryDoes_ = Do::Nothing;
    std::string page_; ///< The download page of the offer shown.
    std::string buy_;  ///< The seller's page, for a trial's update.
    juce::File saved_; ///< The installer shown as saved.
    juce::File gone_;  ///< The one that wasn't there when asked for: moved or deleted since.
};

/// The offer view shows, if any: the update (with Kind Available) or the upgrade the licence
/// doesn't cover (NotCovered); none when its version was skipped on this computer.
const UpdateOffer* shownOffer(const View& view);

/// The server's refusal of a trial's download link: trials get no installers.
inline constexpr const char* kTrialNoDownload = "TRIAL_NO_DOWNLOAD";

/// Whether offer can only come from the seller: the licence in use is a trial and the offer
/// names no installer, or the server refused its link as a trial's (kTrialNoDownload).
bool fromSellerOnly(const View& view, const UpdateOffer& offer);

} // namespace afterglow::juce_adapter
