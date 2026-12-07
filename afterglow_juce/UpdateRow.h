/// @file UpdateRow.h
/// The update offer under the licence details, and its download. Its parts are children of the
/// screen that holds it, laid out by it.
/// - An update with an installer for this computer: "Download 1.4.0" fetches it into Downloads,
///   with its progress and Cancel; once checked, where it is, to quit the DAW before opening it,
///   and "Show file". A failed download offers to try again and the download page.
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

/// The offer's line and buttons.
class UpdateRow {
  public:
    /// Adds its parts to parent, hidden. The controller must outlive it.
    UpdateRow(juce::Component& parent, LicenseController& controller);

    /// Opens a page in the browser (the screen's opener).
    std::function<void(const juce::String& url)> openPage;
    /// Shows a saved installer in Finder or Explorer; the default reveals it.
    std::function<void(const juce::File& file)> reveal = [](const juce::File& f) {
        f.revealToUser();
    };

    /// Shows a download under way, else, while the licence is in use (inUse), what view
    /// offers, in text's words; hides everything when there is neither.
    void show(const View& view, const ScreenText& text, bool inUse);
    bool isVisible() const { return line_.isVisible(); }
    /// Lays the parts out from the top of area, taking the rows they need.
    void layOut(juce::Rectangle<int>& area);
    /// The line, for the screen's colours.
    juce::Label& line() noexcept { return line_; }

  private:
    enum class Do { Nothing, Download, Cancel, OpenPage, OpenBuy, Reveal, Skip };
    void clicked(Do what);
    void showOffer(const View& view, const UpdateOffer& offer, const ScreenText& text);
    void set(const juce::String& words, Do first, const juce::String& firstWords, Do second,
             const juce::String& secondWords);

    LicenseController& controller_;
    juce::Label line_;
    juce::TextButton primary_, secondary_;
    Do primaryDoes_ = Do::Nothing, secondaryDoes_ = Do::Nothing;
    std::string page_; ///< The download page of the offer shown.
    std::string buy_;  ///< The seller's page, for a trial's update.
    juce::File saved_; ///< The installer shown as saved.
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
