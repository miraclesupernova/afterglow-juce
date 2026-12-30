/// @file ActivationComponent.h
/// The licence window, bound to a LicenseController: a header (the logo with a status badge,
/// the product and version, and a one-line headline at the same place in every state), a body
/// for the licence's state, and a foot (Copy diagnostics, Powered by Afterglow).
/// - A build with a test publishable key says "Test mode" beside the product, in every state.
/// - Not activated: a segmented control between Activate (a serial, Sign in with your account,
///   Buy), Free trial (what it includes, an optional email, the news box, Start trial; unless
///   the product has none: PluginConfig::offersTrial, or the server said so) and Offline (save
///   a request file, then load the licence file; once a request is saved, Load is the primary).
///   A refused serial puts the field in its error state, keeping what was typed. A pasted
///   serial in any format is normalised once it is whole.
/// - Signing in with an account: the code to check against the approval page (opened once per
///   code, only from the window that asked), "Open the page again", "Copy link" and "Cancel".
/// - Licensed, a shared seat or a trial: a card with whom it's licensed to (or when the trial
///   ends), when it was last checked and the licence ID, and the licence's actions (Check now,
///   Give seat back, Borrow for 7 days, Take a seat, Remove from this computer); then Updates:
///   the beta opt-in, the offer and its download. A trial adds Buy and "Activate with your
///   serial".
/// - Problems (offline past a check, expired, a lapsed subscription, an ended trial, a clock
///   set behind, no seat free, revoked): a callout in the state's tone with the licence ID and
///   error code for support, then the state's actions: Check now, Renew or Buy (PluginConfig::
///   buyUrl), "Use a different serial". Every state in which the plugin can't play keeps that
///   way to the Activate tab: a serial, signing in, and the Offline tab's licence files.
/// - Remove from this computer asks first in a sheet over the window: Cancel has the focus, so
///   Enter doesn't remove; Esc closes it.
/// - A licence file (.agl) dragged over the window shows it will take it; dropped, it loads.
/// - A notice (license_state.hpp's showNotice) appears when the controller's noticeSerial()
///   passes the last one shown, so ChangeBroadcaster's coalescing cannot drop one.
///
/// Each state has one primary action at most, which Enter triggers; Esc cancels signing in,
/// closes the sheet and goes back from another serial, as its Back link and closing the window
/// do. Tab follows reading order and stays in
/// the window; the focus ring shows when the keyboard moves the focus, not after a click.
///
/// Once it is first on screen it starts the controller, if nothing has yet: a host may open the
/// editor before prepareToPlay(), or without ever calling it.
///
/// Message thread only. It draws with SkinLookAndFeel in the plugin's theme (Branding, Theme)
/// unless given another LookAndFeel. The words are in Messages.h and ScreenTextCatalogue.h, in
/// English unless setText() gives a translation.
#pragma once

#include "ScreenChrome.h"
#include "ScreenModel.h"

namespace afterglow::juce_adapter {

class LicenseController;

/// The licence window's content, bound to a controller that must outlive the component.
class ActivationComponent : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::ChangeListener,
                            private juce::Timer,
                            private juce::FocusChangeListener {
  public:
    /// The widest the window's column grows; past it, the column stays centred.
    static constexpr int kMaxColumnWidth = 640;

    explicit ActivationComponent(LicenseController& controller);
    ~ActivationComponent() override;

    void resized() override;
    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& e) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    /// While the remove sheet asks, Tab reaches only its parts.
    std::unique_ptr<juce::ComponentTraverser> createKeyboardFocusTraverser() override;
    /// The window's skin in the plugin's theme, whatever LookAndFeel the plugin set on it.
    const SkinLookAndFeel& skin() const { return *skin_; }

    /// How the approval page is opened; the default launches the system browser. For a host
    /// that opens links its own way, and for tests, which must open none. Empty restores
    /// the default. It may close the window.
    void setPageOpener(std::function<void(const juce::String& url)> open);
    /// How "Show file" shows a downloaded update; the default reveals it in Finder or
    /// Explorer. For tests, which must open nothing. Empty restores the default.
    void setFileRevealer(std::function<void(const juce::File& file)> reveal);
    /// Where "Copy diagnostics" puts the report; the default is the system clipboard. For
    /// tests, which must not touch it. Empty restores the default.
    void setClipboard(std::function<void(const juce::String& text)> copy);
    /// The words to show: the plugin's own, or one of the SDK's languages (ScreenText.h). Null
    /// restores the default, the computer's language. One text can be shared by every screen.
    void setText(std::shared_ptr<const ScreenText> text);
    /// The plugin's accent, theme, background, fonts, logo and what the trial includes. A
    /// LookAndFeel the plugin set on this component stays: the theme still colours the
    /// window's own parts.
    void setBranding(Branding branding);

  private:
    friend class detail::ScreenPreview; // does what a person would, for previewScreens()
    class ShowingWatcher;
    /// Opens url with the opener, last thing in a click: the opener may destroy this window.
    void openPageNow(const juce::String& url);
    /// The same once the refresh or the message under way is over.
    void openPageSoon(const juce::String& url);
    enum class Tab { Activate, Trial, Offline };

    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void globalFocusChanged(juce::Component* focused) override;
    /// The screens came on screen or left it.
    void showingChanged();
    void refresh();
    void showTabs(const View& v, bool on);
    void showSignIn(const View& v);
    void showCard(const View& v);
    void showProblem(const View& v);
    void showMessage(const View& v);
    void chooseRequestFile();
    void chooseLicenseFile();
    void removeClicked();
    void closeSheet();
    void setBehindSheetReachable(bool reachable);
    /// Esc: closes the sheet, cancels signing in, or leaves another serial. False if none.
    bool goBack();
    /// Back from another serial, to what the licence's state shows.
    void leaveOtherSerial();
    void copyDiagnostics();
    void clicked(juce::Button& b);
    void setUpFields();
    void serialChanged();
    /// A paste into field was longer than it takes, and what stayed is still all there.
    bool isCut(const juce::TextEditor& field) const;
    juce::String cutWords(const juce::TextEditor& field) const;
    /// The tab shown, by the segmented control's pick.
    Tab tab() const;
    /// The product's name for the eyebrow and sentences.
    juce::String productName() const;
    const ScreenText& text() const { return text_ ? *text_ : ScreenText::standard(); }
    const Theme& theme() const { return skin_->theme(); }
    void applyText();
    void applyColours();
    /// The body's parts marked unwanted (ActivationStates.cpp), before a state marks its own.
    void hideBody();
    /// The marks applied, changing only what changed: a refresh never takes the focus.
    void commitBody();
    std::vector<juce::Component*> bodyParts();
    juce::Button* primaryButton();

    // Layout (ActivationLayout.cpp, ActivationBodies.cpp): each from the top of area, returning
    // the bottom of what it placed.
    void layOutHeader(const detail::ScreenFrame& f);
    void layOutFoot(const detail::ScreenFrame& f);
    int layOutTabs(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutActivate(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutTrial(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutOffline(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutSignIn(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutCard(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutProblem(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutDownload(const detail::ScreenFrame& f, int bottom);
    void fitBody(const detail::ScreenFrame& f);
    int messageRoom(const detail::ScreenFrame& f);
    int layOutLink(juce::Rectangle<int> area, int x, int y, int h);
    int layOutUpdates(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutBody(const detail::ScreenFrame& f);
    int layOutNotice(const detail::ScreenFrame& f, juce::Rectangle<int> area);
    int layOutMessage(juce::Rectangle<int> area, int top);
    int buttonRow(juce::Rectangle<int> area, int top, const std::vector<juce::Button*>& buttons,
                  int gap = 8);

    // Painting (ActivationPaint.cpp).
    void paintHeader(juce::Graphics& g);
    void paintBody(juce::Graphics& g);
    void paintCallout(juce::Graphics& g, juce::Rectangle<int> box,
                      const detail::ScreenBadge::Tone tone, Icon icon);
    void paintOverlay(juce::Graphics& g);

    LicenseController& controller_;
    std::unique_ptr<SkinLookAndFeel> skin_ = std::make_unique<SkinLookAndFeel>();
    std::shared_ptr<const ScreenText> text_;
    Branding branding_;
    detail::ScreenModel model_;
    detail::LogoTile logo_;

    detail::ScreenLabel eyebrow_{TextRole::Eyebrow, true}, headline_{TextRole::Headline, true};
    detail::ScreenLabel section_{TextRole::Section}, updatesTitle_{TextRole::Section};
    detail::ScreenLabel hint_{TextRole::Caption}, message_{TextRole::Caption};
    detail::ScreenLabel includes_{TextRole::Body}, step1_{TextRole::Body}, step2_{TextRole::Body};
    detail::ScreenLabel dropHint_{TextRole::Caption, true}, or_{TextRole::Caption, true};
    detail::ScreenLabel cardLine_{TextRole::Body}, cardCaption_{TextRole::Caption};
    detail::ScreenLabel calloutText_{TextRole::Body}, calloutCaption_{TextRole::Caption};
    detail::ScreenLabel linkLead_{TextRole::Caption, true};
    detail::ScreenLabel codeCaption_{TextRole::Caption, true}, code_{TextRole::Code, true};
    detail::ScreenLabel signInText_{TextRole::Body};
    detail::ScreenLabel overlayTitle_{TextRole::Title}, overlayText_{TextRole::Caption};
    detail::ScreenLabel notice_{TextRole::Body}, copiedNote_{TextRole::Caption, true};

    detail::TestModeMark testMode_; ///< Shown in every state of a test build.
    detail::SegmentedControl tabs_;
    std::vector<Tab> tabKinds_;
    juce::ToggleButton beta_, news_;
    juce::TextEditor serial_, email_;
    juce::TextButton activate_, trial_, check_, deactivate_, release_, lease_, borrow_,
        saveRequest_, loadFile_, signIn_, openPage_, copyLink_, cancelSignIn_, diagnostics_, buy_,
        otherSerial_, serialLink_, back_;
    detail::PoweredByLine poweredBy_;
    UpdateRow update_{*this, controller_}; ///< The update offer and its download.
    detail::ConfirmSheet sheet_;

    // What paint() draws, placed by the layout.
    juce::Rectangle<int> logoArea_, body_, card_, callout_, noticeBox_, codeBox_, dropZone_,
        orLine_, stepOne_, stepTwo_, messageIcon_;
    int footTop_ = 0;
    std::vector<int> tickTops_; ///< Each trial line's top in includes_, for its tick.

    LicenseState sheetState_ = LicenseState::Loading; ///< What the open sheet asks about...
    std::string sheetLicence_;                        ///< ...and the licence it would remove.
    std::uint32_t noticesShown_ = 0;
    bool noticeOn_ = false;       ///< A notice was shown: it stays until the screen closes.
    bool dropping_ = false;       ///< A licence file is over the window.
    bool orOffered_ = false;      ///< The Activate tab offers the "or" line, room allowing.
    bool dropOffered_ = false;    ///< The Offline tab offers its drop zone, room allowing.
    bool updateShown_ = false;    ///< A state showed the update row this refresh.
    bool updatesHeading_ = false; ///< ...with "Updates" and the beta box, room allowing.
    bool startedHere_ = false;    ///< This window asked for the code: it opens the browser.
    std::string openedCode_;      ///< The code whose page this window opened.
    bool enteringSerial_ = false; ///< Another serial, from a problem or a trial: the tabs.
    bool requestSaved_ = false;   ///< A request file was saved: Load is the primary.
    bool copied_ = false;         ///< The report was just copied: the foot says so.
    std::string linkCopied_;      ///< The sign-in link copied: the message says so till it goes.
    bool keysLast_ = false;       ///< The last input was a key, not a click: rings show.
    bool messageIsError_ = false; ///< The message is a refusal's or failure's.
    bool fieldRefused_ = false;   ///< The serial was refused: the field shows it.
    bool serialEdited_ = false;   ///< Typed in since the last Activate: the refusal is old.
    std::uint32_t copies_ = 0;    ///< Which copy the note's timeout belongs to.
    juce::Component::SafePointer<juce::Button> pending_; ///< The action clicked, while busy.
    juce::Component* previewFocus_ = nullptr; ///< A focus the preview draws (no peer there).
    std::function<void(const juce::String&)> opener_ = [](const juce::String& url) {
        detail::openPage(url);
    };
    std::function<void(const juce::String&)> copier_ = [](const juce::String& text) {
        juce::SystemClipboard::copyTextToClipboard(text);
    };
    std::unique_ptr<juce::FileChooser> chooser_;
    std::unique_ptr<ShowingWatcher> watcher_;
    bool showing_ = false;
    bool testBuild_ = false; ///< isTestBuild(), asked when first shown: no View has come yet.

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ActivationComponent)
};

} // namespace afterglow::juce_adapter
