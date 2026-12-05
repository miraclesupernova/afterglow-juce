/// @file ActivationComponent.h
/// The activation screens, bound to a LicenseController: what the licence is, and the
/// actions that fit it.
/// - Not activated, expired or revoked: a serial to activate with, and a trial to start (unless
///   the product has none: PluginConfig::offersTrial, or the server said so). An expired licence
///   adds "Check now": after a renewal, the server's answer lifts the expiry at once.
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
///   file", or a .agl file dropped onto the component.
/// - A notice (license_state.hpp's showNotice) appears when the controller's noticeSerial()
///   passes the last one shown, so ChangeBroadcaster's coalescing cannot drop one.
///
/// Message thread only. It draws with SkinLookAndFeel (the Accretion design) unless given
/// another LookAndFeel; the words are in Messages.h.
#pragma once

namespace afterglow::juce_adapter {

class LicenseController;

/// Activation screens bound to a controller that must outlive the component.
class ActivationComponent : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::ChangeListener {
  public:
    explicit ActivationComponent(LicenseController& controller);
    ~ActivationComponent() override;

    void resized() override;
    void paint(juce::Graphics& g) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    /// How the approval page is opened; the default launches the system browser. For a host
    /// that opens links its own way, and for tests, which must open none. Empty restores
    /// the default.
    void setPageOpener(std::function<void(const juce::String& url)> open);

  private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void refresh();
    void chooseRequestFile();
    void chooseLicenseFile();
    void showSignIn(const View& v);
    void layOutSignIn(juce::Rectangle<int>& area);
    void removeClicked();

    LicenseController& controller_;
    SkinLookAndFeel skin_;
    std::uint32_t noticesShown_ = 0;
    juce::Label headline_, message_, details_, notice_, code_, codeHint_, update_;
    /// Opt in to beta updates (the controller remembers it for this computer).
    juce::ToggleButton beta_{"Offer me beta versions"};
    juce::TextEditor serial_, email_;
    juce::TextButton activate_{"Activate"}, trial_{"Start trial"}, check_{"Check now"},
        deactivate_{kRemoveLabel}, release_{"Give seat back"}, lease_{"Take a seat"},
        borrow_{"Borrow for 7 days"}, saveRequest_{"Save request file..."},
        loadFile_{"Load licence file..."}, signIn_{"Sign in with your account"},
        openPage_{"Open the page again"}, copyLink_{"Copy link"}, cancelSignIn_{"Cancel"},
        download_{"Download"};
    bool startedHere_ = false;      ///< This window asked for the code: it opens the browser.
    std::string openedCode_;        ///< The code whose page this window opened.
    bool confirmingRemove_ = false; ///< "Remove from this computer" clicked once.
    std::uint32_t removeAsks_ = 0;  ///< Which click the confirmation's timeout belongs to.
    std::function<void(const juce::String&)> opener_ = [](const juce::String& url) {
        juce::URL(url).launchInDefaultBrowser();
    };
    std::unique_ptr<juce::FileChooser> chooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ActivationComponent)
};

} // namespace afterglow::juce_adapter
