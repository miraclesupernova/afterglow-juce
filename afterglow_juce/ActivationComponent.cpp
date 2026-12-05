// ActivationComponent: the screens. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

constexpr std::int64_t kBorrowSeconds = std::int64_t{7} * 24 * 60 * 60;

bool activated(LicenseState s) {
    return s == LicenseState::Licensed || s == LicenseState::Trial ||
           s == LicenseState::GracePeriod || s == LicenseState::FloatingLeased ||
           s == LicenseState::FloatingLeaseLost;
}

} // namespace

ActivationComponent::ActivationComponent(LicenseController& controller) : controller_(controller) {
    setLookAndFeel(&skin_);
    activate_.setToggleState(true, juce::dontSendNotification); // the one primary: filled
    activate_.setClickingTogglesState(false);
    notice_.setColour(juce::Label::textColourId, juce::Colour(skin_.palette().warnFg));
    message_.setColour(juce::Label::textColourId, juce::Colour(skin_.palette().muted));
    details_.setColour(juce::Label::textColourId, juce::Colour(skin_.palette().muted));
    for (auto* l : {&headline_, &message_, &details_, &notice_}) {
        l->setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(*l);
    }
    headline_.setFont(juce::FontOptions(18.0F, juce::Font::bold));
    message_.setMinimumHorizontalScale(1.0F);
    serial_.setTextToShowWhenEmpty("Serial, e.g. AGW-XXXXX-XXXXX-XXXXX-XXXXX", juce::Colours::grey);
    email_.setTextToShowWhenEmpty("Email for the trial (optional)", juce::Colours::grey);
    serial_.onReturnKey = [this] { activate_.triggerClick(); };
    for (auto* e : {&serial_, &email_}) {
        addAndMakeVisible(*e);
    }
    activate_.onClick = [this] {
        if (serial_.getText().trim().isNotEmpty()) {
            controller_.activate(serial_.getText().trim());
        }
    };
    trial_.onClick = [this] { controller_.startTrial(email_.getText().trim()); };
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
            opener_(juce::String(in->verificationUriComplete));
        }
    };
    copyLink_.onClick = [this] {
        if (const auto& in = controller_.view().signIn) {
            juce::SystemClipboard::copyTextToClipboard(juce::String(in->verificationUriComplete));
            message_.setText("Link copied. Open it in a browser, on this computer or another.",
                             juce::dontSendNotification);
        }
    };
    // The portal page for the offered release: the customer signs in and downloads there.
    download_.onClick = [this] {
        if (const auto& u = controller_.view().update; u && !u->downloadUrl.empty()) {
            opener_(juce::String(u->downloadUrl));
        }
    };
    beta_.onClick = [this] { controller_.setBetaUpdates(beta_.getToggleState()); };
    addChildComponent(beta_);
    update_.setColour(juce::Label::textColourId, juce::Colour(skin_.palette().muted));
    update_.setJustificationType(juce::Justification::centredLeft);
    addChildComponent(update_);
    addChildComponent(download_);
    cancelSignIn_.onClick = [this] {
        startedHere_ = false;
        controller_.cancelAccountSignIn();
    };
    code_.setFont(juce::FontOptions(28.0F, juce::Font::bold));
    code_.setJustificationType(juce::Justification::centred);
    codeHint_.setColour(juce::Label::textColourId, juce::Colour(skin_.palette().muted));
    codeHint_.setJustificationType(juce::Justification::centredLeft);
    codeHint_.setText("Approve this computer in your browser, signed in with the email you bought "
                      "with. Check that the page shows this code.",
                      juce::dontSendNotification);
    for (auto* l : {&code_, &codeHint_}) {
        addChildComponent(*l);
    }
    for (auto* b : {&activate_, &trial_, &check_, &deactivate_, &release_, &lease_, &borrow_,
                    &saveRequest_, &loadFile_, &signIn_, &openPage_, &copyLink_, &cancelSignIn_}) {
        addAndMakeVisible(*b);
    }
    noticesShown_ = controller_.view().notices;
    controller_.addChangeListener(this);
    refresh();
}

ActivationComponent::~ActivationComponent() {
    controller_.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void ActivationComponent::paint(juce::Graphics& g) {
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
}

void ActivationComponent::changeListenerCallback(juce::ChangeBroadcaster*) {
    refresh();
}

void ActivationComponent::chooseRequestFile() {
    chooser_ = std::make_unique<juce::FileChooser>(
        "Save the device request",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
            .getChildFile("afterglow-request.txt"),
        "*.txt");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode |
                              juce::FileBrowserComponent::warnAboutOverwriting,
                          [this](const juce::FileChooser& c) {
                              if (c.getResult() != juce::File()) {
                                  controller_.saveOfflineRequest(c.getResult());
                              }
                          });
}

void ActivationComponent::chooseLicenseFile() {
    chooser_ = std::make_unique<juce::FileChooser>(
        "Load the licence file", juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
        "*.agl");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode |
                              juce::FileBrowserComponent::canSelectFiles,
                          [this](const juce::FileChooser& c) {
                              if (c.getResult().existsAsFile()) {
                                  controller_.importLicenseFile(c.getResult());
                              }
                          });
}

bool ActivationComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    return files.size() == 1 && files[0].endsWithIgnoreCase(".agl");
}

void ActivationComponent::setPageOpener(std::function<void(const juce::String&)> open) {
    if (!open) { // empty: the system browser, never a call into nothing
        open = [](const juce::String& url) { juce::URL(url).launchInDefaultBrowser(); };
    }
    opener_ = std::move(open);
}

void ActivationComponent::filesDropped(const juce::StringArray& files, int, int) {
    if (isInterestedInFileDrag(files)) {
        controller_.importLicenseFile(juce::File(files[0]));
    }
}

/// While a code waits for approval: the code, and the ways to reach the page. The window
/// that asked opens the page once per code; others only show it.
void ActivationComponent::showSignIn(const View& v) {
    const bool waiting = v.signIn.has_value();
    code_.setText(waiting ? juce::String(v.signIn->userCode) : juce::String(),
                  juce::dontSendNotification);
    for (juce::Component* c :
         {static_cast<juce::Component*>(&code_), static_cast<juce::Component*>(&codeHint_),
          static_cast<juce::Component*>(&openPage_), static_cast<juce::Component*>(&copyLink_),
          static_cast<juce::Component*>(&cancelSignIn_)}) {
        c->setVisible(waiting);
    }
    if (!waiting) {
        openedCode_.clear();
        if (!v.busy) {
            startedHere_ =
                false; // over (approved, denied, expired): another window's next code is not ours
        }
        return;
    }
    if (startedHere_ && v.signIn->userCode != openedCode_) {
        openedCode_ = v.signIn->userCode;
        opener_(juce::String(v.signIn->verificationUriComplete));
    }
    for (auto* hidden : {&serial_, &email_}) {
        hidden->setVisible(false);
    }
    for (auto* hidden : {&activate_, &trial_, &saveRequest_, &loadFile_, &signIn_}) {
        hidden->setVisible(false);
    }
}

void ActivationComponent::layOutSignIn(juce::Rectangle<int>& area) {
    const auto row = [&area](int h) {
        auto r = area.removeFromTop(h);
        area.removeFromTop(8);
        return r;
    };
    code_.setBounds(row(40));
    codeHint_.setBounds(row(40));
    auto r = row(28);
    for (auto* b : {&openPage_, &copyLink_, &cancelSignIn_}) {
        b->setBounds(r.removeFromLeft(b == &openPage_ ? 170 : 110));
        r.removeFromLeft(8);
    }
}

void ActivationComponent::refresh() {
    const View& v = controller_.view();
    // The controller's clock, as of this View: the one the licence logic decides by.
    const std::int64_t now = v.nowUnix;
    headline_.setText(headline(v, now), juce::dontSendNotification);
    message_.setText(v.busy ? juce::String("Working...")
                     : confirmingRemove_
                         ? juce::String("This forgets the licence on this computer: to use "
                                        "it here again, you'll need your serial or to "
                                        "sign in with your account.")
                         : resultMessage(v),
                     juce::dontSendNotification);
    if (v.notices != noticesShown_) {
        noticesShown_ = v.notices;
        notice_.setText("Your licence changed: " + headline(v, now) +
                            ". Plugins already open keep working until they are reloaded.",
                        juce::dontSendNotification);
    }
    const LicenseState s = v.snapshot.state;
    const bool on = activated(s);
    const bool floating = s == LicenseState::FloatingLeased || s == LicenseState::FloatingLeaseLost;
    details_.setText(on ? detailsLine(v, now) : juce::String(), juce::dontSendNotification);
    serial_.setVisible(!on);
    activate_.setVisible(!on);
    email_.setVisible(!on && v.trialOffered); // a product without a trial offers none
    trial_.setVisible(!on && v.trialOffered);
    details_.setVisible(on);
    // A floating seat renews on its own. An expired licence asks again on request: a renewal
    // reaches the plugin at the server's next answer, and a clock set right at a fresh one.
    // An ended trial has nothing to renew.
    const bool renewable =
        s == LicenseState::Expired && !v.licenseId.empty() && !(v.claims && v.claims->trial);
    check_.setVisible((on && !floating) || renewable);
    // A borrow counts on the server until its end, given back or not, and the server refuses
    // to deactivate the computer until then (BORROWED_SEAT_HELD): the details line says why.
    deactivate_.setVisible(on && v.borrowHeldUntil <= now);
    release_.setVisible(s == LicenseState::FloatingLeased);
    borrow_.setVisible(s == LicenseState::FloatingLeased && !v.borrowingOff);
    lease_.setVisible(floating && s == LicenseState::FloatingLeaseLost);
    saveRequest_.setVisible(!on);
    loadFile_.setVisible(!on);
    signIn_.setVisible(!on);
    for (auto* b : {&activate_, &trial_, &check_, &deactivate_, &release_, &lease_, &borrow_,
                    &saveRequest_, &loadFile_, &signIn_}) {
        b->setEnabled(!v.busy && s != LicenseState::Loading);
    }
    beta_.setVisible(on);
    beta_.setEnabled(!v.busy);
    beta_.setToggleState(v.betaUpdates, juce::dontSendNotification);
    const UpdateLine offer = on ? updateLine(v) : UpdateLine{};
    update_.setText(offer.text, juce::dontSendNotification);
    download_.setButtonText(offer.button);
    update_.setVisible(offer.text.isNotEmpty());
    download_.setVisible(offer.text.isNotEmpty());
    showSignIn(v);
    resized();
}

/// The first click asks; a second within five seconds removes the licence from this computer.
/// Two clicks rather than a dialog: a modal window inside a host is easy to lose behind it.
void ActivationComponent::removeClicked() {
    if (confirmingRemove_) {
        confirmingRemove_ = false;
        deactivate_.setButtonText(kRemoveLabel);
        controller_.deactivate();
        return;
    }
    confirmingRemove_ = true;
    deactivate_.setButtonText("Click again to remove");
    refresh();
    juce::Timer::callAfterDelay(
        5'000,
        [self = juce::Component::SafePointer<ActivationComponent>(this), ask = ++removeAsks_] {
            if (self != nullptr && self->confirmingRemove_ && self->removeAsks_ == ask) {
                self->confirmingRemove_ = false;
                self->deactivate_.setButtonText(kRemoveLabel);
                self->refresh();
            }
        });
}

void ActivationComponent::resized() {
    auto area = getLocalBounds().reduced(16);
    const auto row = [&area](int h) {
        auto r = area.removeFromTop(h);
        area.removeFromTop(8);
        return r;
    };
    headline_.setBounds(row(28));
    if (notice_.getText().isNotEmpty()) {
        notice_.setBounds(row(36));
    }
    if (message_.getText().isNotEmpty()) {
        message_.setBounds(row(36));
    }
    if (code_.isVisible()) {
        layOutSignIn(area);
    } else if (serial_.isVisible()) {
        auto r = row(28);
        activate_.setBounds(r.removeFromRight(110));
        r.removeFromRight(8);
        serial_.setBounds(r);
        if (trial_.isVisible()) {
            r = row(28);
            trial_.setBounds(r.removeFromRight(110));
            r.removeFromRight(8);
            email_.setBounds(r);
        }
        r = row(28);
        signIn_.setBounds(r.removeFromLeft(220));
        if (check_.isVisible()) { // an expired licence: ask the server again
            r.removeFromLeft(8);
            check_.setBounds(r.removeFromLeft(130));
        }
        r = row(28); // offline: no network on this machine
        saveRequest_.setBounds(r.removeFromLeft(170));
        r.removeFromLeft(8);
        loadFile_.setBounds(r.removeFromLeft(170));
    } else {
        details_.setBounds(row(details_.getText().containsChar('\n') ? 40 : 24));
        auto r = row(28);
        // The everyday actions first; removing the licence last.
        for (auto* b : {&check_, &release_, &lease_, &borrow_, &deactivate_}) {
            if (b->isVisible()) {
                b->setBounds(r.removeFromLeft(std::max(130, b->getBestWidthForHeight(28))));
                r.removeFromLeft(8);
            }
        }
        beta_.setBounds(row(24).removeFromLeft(240));
        if (update_.isVisible()) {
            auto u = row(28);
            download_.setBounds(
                u.removeFromRight(std::max(130, download_.getBestWidthForHeight(28))));
            u.removeFromRight(8);
            update_.setBounds(u);
        }
    }
}

} // namespace afterglow::juce_adapter
