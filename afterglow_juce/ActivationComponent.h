/// @file ActivationComponent.h
/// The activation screens, bound to a LicenseController: what the licence is, and the
/// actions that fit it.
/// - Not activated, expired or revoked: a serial to activate with. A computer with no licence
///   adds a trial to start (unless the product has none: PluginConfig::offersTrial, or the
///   server said so); one whose licence or trial ended doesn't, since the server would refuse
///   it. An expired licence adds "Check now": after a renewal, the server's answer lifts the
///   expiry at once.
/// - With PluginConfig::buyUrl: "Buy" while not licensed and during a trial, "Renew" once a
///   licence or subscription has expired. Each opens the seller's page.
/// - A trial: the days left, the date it ends, and what it includes (Branding::trialIncludes).
///   One whose token ran out offline before the trial ended says it needs a connection, with
///   "Check now".
/// - Activated: what the licence means here, and "Remove from this computer" (two clicks: it
///   forgets the licence here). A node-locked licence or a trial adds "Check now". A floating
///   one holding a seat adds "Give seat back" (others may use it; this computer stays set up)
///   and "Borrow for 7 days"; without a seat, "Take a seat". Its seat renews on its own, so it
///   has no "Check now".
/// - Each action's result stays on screen until the next ("Checked ... at 14:32: ...").
/// - Activation by account: "Sign in with your account" asks for a code, opens the approval
///   page in the browser (once per code, and only from the window that asked), and shows the
///   code to check against the page, with "Open the page again", "Copy link" and "Cancel".
/// - Offline activation, on a machine with no network: "Save request file" and "Load licence
///   file", or a .agl file dropped onto the component, which shows it will take one.
/// - A notice (license_state.hpp's showNotice) appears when the controller's noticeSerial()
///   passes the last one shown, so ChangeBroadcaster's coalescing cannot drop one.
///
/// Message thread only. It draws with SkinLookAndFeel (the Accretion design), in the plugin's
/// colours with setBranding(), unless given another LookAndFeel. The words are in Messages.h,
/// in English unless setText() gives a translation.
#pragma once

namespace afterglow::juce_adapter {

class LicenseController;

/// Activation screens bound to a controller that must outlive the component.
class ActivationComponent : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::ChangeListener {
  public:
    /// The widest the screens' column grows; past it, the column stays centred.
    static constexpr int kMaxColumnWidth = 640;

    explicit ActivationComponent(LicenseController& controller);
    ~ActivationComponent() override;

    void resized() override;
    void paint(juce::Graphics& g) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    /// How the approval page is opened; the default launches the system browser. For a host
    /// that opens links its own way, and for tests, which must open none. Empty restores
    /// the default.
    void setPageOpener(std::function<void(const juce::String& url)> open);
    /// How "Show file" shows a downloaded update; the default reveals it in Finder or
    /// Explorer. For tests, which must open nothing. Empty restores the default.
    void setFileRevealer(std::function<void(const juce::File& file)> reveal);
    /// Where "Copy diagnostics" puts the report; the default is the system clipboard. For
    /// tests, which must not touch it. Empty restores the default.
    void setClipboard(std::function<void(const juce::String& text)> copy);
    /// The words to show: a translation (ScreenText.h). Null restores English. One text can be
    /// shared by every screen of the plugin.
    void setText(std::shared_ptr<const ScreenText> text);
    /// The plugin's accent, theme, logo and what the trial includes. A LookAndFeel the plugin
    /// set on this component stays: the accent and theme apply to the SDK's own skin.
    void setBranding(Branding branding);

  private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void refresh();
    void chooseRequestFile();
    void chooseLicenseFile();
    void showSignIn(const View& v);
    void layOutSignIn(juce::Rectangle<int>& area);
    void layOutTrialExtras(juce::Rectangle<int>& area);
    void layOutBadge(juce::Rectangle<int> foot);
    void removeClicked();
    /// Shows or hides Buy (Renew), with the words that fit the state.
    void showBuy(const View& v);
    /// Copies the diagnostics report, and says so for five seconds.
    void copyDiagnostics();
    const ScreenText& text() const { return text_ ? *text_ : ScreenText::english(); }
    /// Puts the words on the buttons, fields and hints.
    void applyText();
    /// Gives the labels, the fields' placeholders and the link the skin's colours.
    void applyColours();
    /// Colours the message: the error colour for a refusal or failure, else muted.
    void colourMessage(const View& v);

    LicenseController& controller_;
    std::unique_ptr<SkinLookAndFeel> skin_ = std::make_unique<SkinLookAndFeel>();
    std::shared_ptr<const ScreenText> text_;
    Branding branding_;
    juce::Rectangle<float> logoArea_; ///< Where paint() draws branding_.logo.
    juce::Label includes_;            ///< What the trial includes.
    /// "Powered by Afterglow": the words around the link, and the link itself.
    juce::Label badgeBefore_, badgeAfter_;
    PoweredByLink badgeLink_;
    std::uint32_t noticesShown_ = 0;
    bool noticeOn_ = false; ///< A notice was shown: it stays until the screen closes.
    juce::Label headline_, message_, details_, notice_, code_, codeHint_;
    /// Opt in to beta updates (the controller remembers it for this computer).
    juce::ToggleButton beta_;
    /// The trial's "email me news" box: unticked, shown with the email field.
    juce::ToggleButton news_;
    juce::TextEditor serial_, email_;
    juce::TextButton activate_, trial_, check_, deactivate_, release_, lease_, borrow_,
        saveRequest_, loadFile_, signIn_, openPage_, copyLink_, cancelSignIn_, diagnostics_, buy_;
    UpdateRow update_{*this, controller_}; ///< The update offer and its download.
    bool dropping_ = false;                ///< A licence file is over the screen.
    bool startedHere_ = false;      ///< This window asked for the code: it opens the browser.
    std::string openedCode_;        ///< The code whose page this window opened.
    bool confirmingRemove_ = false; ///< "Remove from this computer" clicked once.
    bool copied_ = false;           ///< The report was just copied: the screen says so.
    std::uint32_t copies_ = 0;      ///< Which copy the message's timeout belongs to.
    std::uint32_t removeAsks_ = 0;  ///< Which click the confirmation's timeout belongs to.
    std::function<void(const juce::String&)> opener_ = [](const juce::String& url) {
        juce::URL(url).launchInDefaultBrowser();
    };
    std::function<void(const juce::String&)> copier_ = [](const juce::String& text) {
        juce::SystemClipboard::copyTextToClipboard(text);
    };
    std::unique_ptr<juce::FileChooser> chooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ActivationComponent)
};

} // namespace afterglow::juce_adapter
