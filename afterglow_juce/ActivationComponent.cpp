// ActivationComponent: what each state shows, and the window's keys. Its look is in
// ActivationLook.cpp, its layout in ActivationLayout.cpp and ActivationBodies.cpp. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

constexpr std::int64_t kBorrowSeconds = std::int64_t{7} * 24 * 60 * 60;
constexpr int kFrameMs = 33; ///< The spinners' frame time.

bool failed(Outcome::Kind k) {
    return k == Outcome::Kind::Denied || k == Outcome::Kind::Refused ||
           k == Outcome::Kind::Unreachable || k == Outcome::Kind::Failed;
}

} // namespace

class ActivationComponent::ShowingWatcher final : public juce::ComponentMovementWatcher {
  public:
    explicit ShowingWatcher(ActivationComponent& screens)
        : juce::ComponentMovementWatcher(&screens), screens_(screens) {}
    using juce::ComponentMovementWatcher::componentMovedOrResized;
    using juce::ComponentMovementWatcher::componentVisibilityChanged;
    void componentMovedOrResized(bool, bool) override {}
    void componentPeerChanged() override { screens_.showingChanged(); }
    void componentVisibilityChanged() override { screens_.showingChanged(); }

  private:
    ActivationComponent& screens_;
};

ActivationComponent::ActivationComponent(LicenseController& controller) : controller_(controller) {
    setLookAndFeel(skin_.get());
    for (auto* l :
         {&eyebrow_,     &headline_,    &section_,        &updatesTitle_, &hint_,        &message_,
          &includes_,    &step1_,       &step2_,          &dropHint_,     &or_,          &cardLine_,
          &cardCaption_, &calloutText_, &calloutCaption_, &linkLead_,     &codeCaption_, &code_,
          &signInText_,  &notice_,      &copiedNote_,     &overlayTitle_, &overlayText_}) {
        l->setInterceptsMouseClicks(false, false);
        addChildComponent(*l);
    }
    for (auto* l : {&eyebrow_, &headline_}) {
        l->setVisible(true);
    }
    code_.setCentred(true);
    for (auto* l : {&overlayTitle_, &overlayText_}) {
        l->setCentred(true);
    }
    testMode_.setInterceptsMouseClicks(false, false);
    addChildComponent(testMode_);
    poweredBy_.link.onClick = [this] { openPageNow(kAfterglowSite); };
    poweredBy_.addTo(*this);
    tabs_.onChange = [this](int) {
        refresh();
        if (auto* h = tabs_.getAccessibilityHandler()) {
            h->notifyAccessibilityEvent(juce::AccessibilityEvent::structureChanged);
        }
    };
    addChildComponent(tabs_);
    setUpFields();
    activate_.onClick = [this] {
        if (serial_.getText().trim().isNotEmpty() && !controller_.view().busy) {
            serialEdited_ = false;
            controller_.activate(serial_.getText().trim());
        } else if (pending_ == &activate_) {
            pending_ = nullptr; // nothing to activate: no spinner waits on it
        }
    };
    // The news box counts only with an address to send news to.
    trial_.onClick = [this] {
        const juce::String email = email_.getText().trim();
        TrialOptions options;
        options.news = email.isNotEmpty() && news_.getToggleState();
        controller_.startTrial(email, options);
    };
    check_.onClick = [this] { controller_.checkNow(); };
    deactivate_.onClick = [this] { removeClicked(); };
    release_.onClick = [this] { controller_.release(); };
    lease_.onClick = [this] { controller_.lease(); };
    borrow_.onClick = [this] { controller_.borrow(kBorrowSeconds); };
    saveRequest_.onClick = [this] { chooseRequestFile(); };
    loadFile_.onClick = [this] { chooseLicenseFile(); };
    signIn_.onClick = [this] {
        if (controller_.view().busy || controller_.view().signIn) {
            return; // a second click before the first answered: one grant, one browser tab
        }
        startedHere_ = true;
        controller_.signInWithAccount();
    };
    openPage_.onClick = [this] {
        if (const auto& in = controller_.view().signIn) {
            openPageNow(juce::String(in->verificationUriComplete));
        }
    };
    copyLink_.onClick = [this] {
        if (const auto& in = controller_.view().signIn) {
            copier_(juce::String(in->verificationUriComplete));
            linkCopied_ = in->verificationUriComplete; // the message says so, and is read out
            refresh();
        }
    };
    cancelSignIn_.onClick = [this] {
        startedHere_ = false;
        controller_.cancelAccountSignIn();
    };
    // The portal page for the offered release: the customer signs in and downloads there.
    update_.openPage = [this](const juce::String& url) { openPageNow(url); };
    update_.changed = [this] { refresh(); };
    beta_.onClick = [this] { controller_.setBetaUpdates(beta_.getToggleState()); };
    diagnostics_.onClick = [this] { copyDiagnostics(); };
    buy_.onClick = [this] {
        if (const std::string link = controller_.view().buyLink(); !link.empty()) {
            openPageNow(juce::String(link));
        }
    };
    otherSerial_.onClick = [this] {
        enteringSerial_ = true;
        tabs_.select(0); // the Activate tab, whichever tab was picked before
        refresh();
        if (serial_.isShowing()) {
            serial_.grabKeyboardFocus();
        }
    };
    serialLink_.onClick = otherSerial_.onClick;
    back_.onClick = [this] { leaveOtherSerial(); };
    for (auto* b : {&activate_, &trial_, &check_, &deactivate_, &release_, &lease_, &borrow_,
                    &saveRequest_, &loadFile_, &signIn_, &openPage_, &copyLink_, &cancelSignIn_,
                    &diagnostics_, &buy_, &otherSerial_, &serialLink_, &back_}) {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        b->onStateChange = [this, b] {
            if (b->isDown() && !controller_.view().busy) {
                pending_ = b; // the action clicked: its button shows the work
            }
        };
        addChildComponent(*b);
    }
    for (auto* t : {&beta_, &news_}) {
        t->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        addChildComponent(*t);
    }
    diagnostics_.setVisible(true);
    sheet_.onCancel = [this] {
        closeSheet();
        if (deactivate_.isShowing()) {
            deactivate_.grabKeyboardFocus();
        }
    };
    sheet_.onConfirm = [this] {
        closeSheet();
        controller_.deactivate();
    };
    addChildComponent(sheet_);
    // Tab moves through the window's controls in reading order, and stays within them.
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    juce::Desktop::getInstance().addFocusChangeListener(this);
    addMouseListener(this, true); // a click on any part: the last input was the mouse
    applyColours();
    applyText();
    noticesShown_ = controller_.view().notices;
    controller_.addChangeListener(this);
    refresh();
    watcher_ = std::make_unique<ShowingWatcher>(*this);
}

ActivationComponent::~ActivationComponent() {
    watcher_.reset();
    removeMouseListener(this);
    juce::Desktop::getInstance().removeFocusChangeListener(this);
    controller_.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void ActivationComponent::changeListenerCallback(juce::ChangeBroadcaster*) {
    refresh();
}

/// A host may open the editor before it prepares the plugin to play, or never prepare it (no audio
/// device): the screens, once someone sees them, start the controller themselves. Not when made:
/// some hosts make an editor while they scan.
void ActivationComponent::showingChanged() {
    const bool now = isShowing();
    if (now == showing_) {
        return;
    }
    showing_ = now;
    if (now) {
        testBuild_ = testBuild_ || isTestBuild();
        controller_.start();
        refresh();
    } else if (enteringSerial_) {
        enteringSerial_ = false; // opened again, the screens show the licence there is
        refresh();
    }
}

void ActivationComponent::setPageOpener(std::function<void(const juce::String&)> open) {
    if (!open) { // empty: the system browser, never a call into nothing
        open = [](const juce::String& url) { openPage(url); };
    }
    opener_ = std::move(open);
}

void ActivationComponent::openPageNow(const juce::String& url) {
    const auto open = opener_; // a copy: it may destroy this window, and the opener with it
    open(url);
}

void ActivationComponent::openPageSoon(const juce::String& url) {
    juce::MessageManager::callAsync(
        [self = juce::Component::SafePointer<ActivationComponent>(this), url] {
            if (self != nullptr) {
                self->openPageNow(url);
            }
        });
}

void ActivationComponent::setClipboard(std::function<void(const juce::String&)> copy) {
    if (!copy) { // empty: the system clipboard, never a call into nothing
        copy = [](const juce::String& text) { juce::SystemClipboard::copyTextToClipboard(text); };
    }
    copier_ = std::move(copy);
}

void ActivationComponent::copyDiagnostics() {
    copier_(controller_.diagnostics());
    copied_ = true;
    refresh();
    juce::AccessibilityHandler::postAnnouncement(
        text()(Msg::MessageDiagnosticsCopied),
        juce::AccessibilityHandler::AnnouncementPriority::medium);
    juce::Timer::callAfterDelay(
        5'000, [self = juce::Component::SafePointer<ActivationComponent>(this), copy = ++copies_] {
            if (self != nullptr && self->copies_ == copy) {
                self->copied_ = false;
                self->refresh();
            }
        });
}

ActivationComponent::Tab ActivationComponent::tab() const {
    const auto at = static_cast<std::size_t>(tabs_.selected());
    return at < tabKinds_.size() ? tabKinds_[at] : Tab::Activate;
}

juce::String ActivationComponent::productName() const {
    return productNameOf(branding_);
}

void ActivationComponent::refresh() {
    const View& v = controller_.view();
    const std::int64_t now = v.nowUnix; // the controller's clock, as of this View
    const ScreenText& t = text();
    if (!v.busy) {
        pending_ = nullptr;
    }
    if (v.lastAction == Action::OfflineRequest && v.last.code == LicenseController::kRequestSaved) {
        requestSaved_ = true;
    }
    const auto state = v.snapshot.state;
    if (state == LicenseState::Licensed || state == LicenseState::FloatingLeased ||
        state == LicenseState::Unlicensed) {
        enteringSerial_ = false; // activated, or removed elsewhere: nothing to go back to
    }
    // The licence changed under the sheet (removed in another window, revoked): it asked about
    // a state that is gone, so it goes rather than act on this one.
    if (sheet_.isVisible() && (state != sheetState_ || v.licenseId != sheetLicence_)) {
        closeSheet();
    }
    const juce::String product = productName();
    model_ = screenModel(v, now, t, product.isNotEmpty() ? product : t(Msg::ProductUnnamed),
                         enteringSerial_);
    if (v.busy && !v.signIn) {
        model_.badge = {ScreenBadge::Tone::Info, Icon::Empty, true};
    }
    eyebrow_.setWords(eyebrowWords(branding_, t));
    eyebrow_.setVisible(eyebrow_.getText().isNotEmpty());
    testMode_.setWords(t(Msg::BadgeTestMode));
    testMode_.setVisible(testBuild_ || v.testMode);
    const juce::String words = v.signIn ? t(Msg::HeadlineSigningIn) : headline(v, now, t);
    if (words != headline_.getText()) {
        headline_.setWords(words);
        juce::AccessibilityHandler::postAnnouncement(
            words, juce::AccessibilityHandler::AnnouncementPriority::medium);
    }
    if (v.notices != noticesShown_) {
        noticesShown_ = v.notices;
        noticeOn_ = true;
    }
    if (noticeOn_) { // written again on each refresh, so a new language reaches it too
        // What the notice is about: the server refusing this build, while that lasts, else
        // the licence's new state.
        notice_.setWords(v.serviceProblem.empty()
                             ? t(Msg::NoticeChanged, {{"headline", headline(v, now, t)}})
                             : t(detail::serviceWords(v.serviceProblem).details,
                                 {{"code", juce::String(v.serviceProblem)}}));
    }
    notice_.setVisible(noticeOn_);
    hideBody();
    switch (model_.body) {
    case ScreenBody::Tabs:
        showTabs(v, true);
        break;
    case ScreenBody::SignIn:
        showSignIn(v);
        break;
    case ScreenBody::Card:
        showCard(v);
        break;
    case ScreenBody::Problem:
        showProblem(v);
        break;
    }
    if (dropping_) { // the overlay takes the body's place
        hideBody();
    }
    commitBody();
    if (!v.signIn) {
        openedCode_.clear();
        if (!v.busy) {
            startedHere_ = false; // over: another window's next code is not ours
        }
    }
    showMessage(v);
    overlayText_.setWords(t(Msg::MessageDropFileHint, {{"product", model_.product}}));
    copiedNote_.setWords(t(Msg::MessageDiagnosticsCopied));
    copiedNote_.setVisible(copied_);
    for (auto* l : {&overlayTitle_, &overlayText_}) {
        l->setVisible(dropping_);
    }
    // Spinners turn while there is work to show, unless the computer asks for less motion.
    const bool spinning = (v.busy || v.signIn.has_value()) && !prefersReducedMotion();
    if (spinning != isTimerRunning()) {
        spinning ? startTimer(kFrameMs) : stopTimer();
    }
    applyColours();
    resized();
    repaint();
}

void ActivationComponent::timerCallback() {
    repaint(logoArea_.expanded(8));
    if (pending_ != nullptr) {
        pending_->repaint();
    }
    if (!codeBox_.isEmpty()) {
        repaint(codeBox_);
    }
}

/// The message under the body: what the last action did, a refusal in the bad tone.
void ActivationComponent::showMessage(const View& v) {
    const ScreenText& t = text();
    juce::String words = resultMessage(v, t);
    messageIsError_ = failed(v.last.kind) && words.isNotEmpty();
    if (v.lastAction == Action::Activate && messageIsError_ &&
        (v.last.code == "NOT_FOUND" || v.last.code == "SERIAL_MALFORMED" ||
         v.last.code == "SERIAL_EMPTY")) {
        words = t(Msg::ErrorSerialRefused);
    }
    // Whichever tab shows: the outline is the last action's, and goes with the next.
    fieldRefused_ =
        messageIsError_ && v.lastAction == Action::Activate && !v.busy && !serialEdited_;
    // In the Activate tab the hint's place carries it; a busy action says nothing more.
    if (model_.body == ScreenBody::Tabs && tab() == Tab::Activate) {
        const bool ours = v.lastAction == Action::Activate || v.busy;
        hint_.setWords(v.busy && pending_ == &activate_ ? t(Msg::HintActivating)
                       : fieldRefused_                  ? words
                       : isCut(serial_)                 ? cutWords(serial_)
                                                        : t(Msg::HintSerial));
        if (ours) {
            words.clear();
        }
    }
    if (model_.body == ScreenBody::Tabs && tab() == Tab::Trial && isCut(email_)) {
        words = cutWords(email_);
        messageIsError_ = false;
    }
    setFieldError(serial_, fieldRefused_ && !v.busy);
    if (v.busy || v.signIn || model_.body == ScreenBody::SignIn) {
        words.clear();
    }
    if (!v.signIn) {
        linkCopied_.clear();
    } else if (linkCopied_ == v.signIn->verificationUriComplete) {
        words = t(Msg::MessageLinkCopied); // until the code changes or signing in ends
    }
    if (words != message_.getText() && words.isNotEmpty()) {
        juce::AccessibilityHandler::postAnnouncement(
            words, messageIsError_ ? juce::AccessibilityHandler::AnnouncementPriority::high
                                   : juce::AccessibilityHandler::AnnouncementPriority::medium);
    }
    message_.setWords(words);
    message_.setVisible(words.isNotEmpty());
}

} // namespace afterglow::juce_adapter
