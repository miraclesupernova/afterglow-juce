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
    setLookAndFeel(skin_.get());
    activate_.setToggleState(true, juce::dontSendNotification); // the one primary: filled
    activate_.setClickingTogglesState(false);
    for (auto* l : {&headline_, &message_, &details_, &notice_}) {
        l->setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(*l);
    }
    includes_.setJustificationType(juce::Justification::topLeft);
    addChildComponent(includes_);
    badgeLink_.onClick = [this] { opener_(kAfterglowSite); };
    for (auto* c :
         {static_cast<juce::Component*>(&badgeBefore_), static_cast<juce::Component*>(&badgeLink_),
          static_cast<juce::Component*>(&badgeAfter_)}) {
        addAndMakeVisible(*c);
    }
    headline_.setFont(skin_->font(TextRole::headline));
    message_.setMinimumHorizontalScale(1.0F);
    serial_.onReturnKey = [this] { activate_.triggerClick(); };
    for (auto* e : {&serial_, &email_}) {
        addAndMakeVisible(*e);
    }
    activate_.onClick = [this] {
        if (serial_.getText().trim().isNotEmpty()) {
            controller_.activate(serial_.getText().trim());
        }
    };
    // The news box counts only with an address to send news to.
    trial_.onClick = [this] {
        controller_.startTrial(email_.getText().trim(), news_.getToggleState());
    };
    addChildComponent(news_);
    email_.onTextChange = [this] { refresh(); }; // the news box comes with an address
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
            message_.setText(text()(Msg::MessageLinkCopied), juce::dontSendNotification);
        }
    };
    // The portal page for the offered release: the customer signs in and downloads there.
    update_.openPage = [this](const juce::String& url) { opener_(url); };
    beta_.onClick = [this] { controller_.setBetaUpdates(beta_.getToggleState()); };
    addChildComponent(beta_);
    cancelSignIn_.onClick = [this] {
        startedHere_ = false;
        controller_.cancelAccountSignIn();
    };
    code_.setFont(skin_->font(TextRole::code));
    code_.setJustificationType(juce::Justification::centred);
    codeHint_.setJustificationType(juce::Justification::centredLeft);
    for (auto* l : {&code_, &codeHint_}) {
        addChildComponent(*l);
    }
    for (auto* b :
         {&activate_, &trial_, &check_, &deactivate_, &release_, &lease_, &borrow_, &saveRequest_,
          &loadFile_, &signIn_, &openPage_, &copyLink_, &cancelSignIn_, &diagnostics_}) {
        addAndMakeVisible(*b);
    }
    diagnostics_.onClick = [this] { copyDiagnostics(); };
    buy_.onClick = [this] {
        if (const std::string link = controller_.view().buyLink(); !link.empty()) {
            opener_(juce::String(link));
        }
    };
    addChildComponent(buy_);
    applyColours();
    applyText();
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
    if (branding_.logo && !logoArea_.isEmpty()) {
        branding_.logo->drawWithin(g, logoArea_, juce::RectanglePlacement::centred, 1.0F);
    }
    if (dropping_) { // a licence file over the screen: it will take it
        g.setColour(juce::Colour(skin_->palette().primary));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.0F), 10.0F, 2.0F);
    }
}

void ActivationComponent::changeListenerCallback(juce::ChangeBroadcaster*) {
    refresh();
}

void ActivationComponent::setPageOpener(std::function<void(const juce::String&)> open) {
    if (!open) { // empty: the system browser, never a call into nothing
        open = [](const juce::String& url) { juce::URL(url).launchInDefaultBrowser(); };
    }
    opener_ = std::move(open);
}

void ActivationComponent::setClipboard(std::function<void(const juce::String&)> copy) {
    if (!copy) { // empty: the system clipboard, never a call into nothing
        copy = [](const juce::String& text) { juce::SystemClipboard::copyTextToClipboard(text); };
    }
    copier_ = std::move(copy);
}

void ActivationComponent::setText(std::shared_ptr<const ScreenText> words) {
    text_ = std::move(words);
    applyText();
    refresh();
}

void ActivationComponent::applyText() {
    const ScreenText& t = text();
    const std::pair<juce::Button*, Msg> labels[] = {
        {&activate_, Msg::ButtonActivate},
        {&trial_, Msg::ButtonTrial},
        {&check_, Msg::ButtonCheck},
        {&release_, Msg::ButtonRelease},
        {&lease_, Msg::ButtonLease},
        {&borrow_, Msg::ButtonBorrow},
        {&saveRequest_, Msg::ButtonSaveRequest},
        {&loadFile_, Msg::ButtonLoadFile},
        {&signIn_, Msg::ButtonSignIn},
        {&openPage_, Msg::ButtonOpenPage},
        {&copyLink_, Msg::ButtonCopyLink},
        {&cancelSignIn_, Msg::ButtonCancel},
        {&diagnostics_, Msg::ButtonCopyDiagnostics},
        {&beta_, Msg::ButtonBeta},
        {&news_, Msg::ButtonNews},
    };
    for (const auto& [button, message] : labels) {
        button->setButtonText(t(message));
    }
    deactivate_.setButtonText(t(confirmingRemove_ ? Msg::ButtonConfirmRemove : Msg::ButtonRemove));
    const juce::Colour hint(skin_->palette().muted);
    serial_.setTextToShowWhenEmpty(t(Msg::FieldSerial), hint);
    email_.setTextToShowWhenEmpty(t(Msg::FieldEmail), hint);
    codeHint_.setText(t(Msg::MessageSignInHint), juce::dontSendNotification);
    // "Powered by {afterglow}": a translation may put the name anywhere in the sentence.
    // ScreenText refuses a translation without the name, so it is always there; were it not,
    // the whole sentence would go before the link.
    const juce::String badge = t(Msg::BadgePoweredBy);
    const juce::String name = "{afterglow}";
    const int at = badge.indexOf(name);
    badgeBefore_.setText(at < 0 ? badge : badge.substring(0, at), juce::dontSendNotification);
    badgeAfter_.setText(at < 0 ? juce::String() : badge.substring(at + name.length()),
                        juce::dontSendNotification);
}

void ActivationComponent::setBranding(Branding branding) {
    branding_ = std::move(branding);
    // The labels' colours follow the branding either way; the skin draws only when it is the
    // component's LookAndFeel, not one the plugin set.
    auto fresh = std::make_unique<SkinLookAndFeel>(brandedPalette(branding_));
    if (&getLookAndFeel() == skin_.get()) {
        setLookAndFeel(fresh.get());
    }
    skin_ = std::move(fresh);
    includes_.setText(branding_.trialIncludes.joinIntoString("\n"), juce::dontSendNotification);
    for (auto* c :
         {static_cast<juce::Component*>(&badgeBefore_), static_cast<juce::Component*>(&badgeLink_),
          static_cast<juce::Component*>(&badgeAfter_)}) {
        c->setVisible(branding_.poweredBy);
    }
    applyColours();
    refresh();
}

void ActivationComponent::applyColours() {
    const skin::Palette& p = skin_->palette();
    notice_.setColour(juce::Label::textColourId, juce::Colour(p.warnFg));
    for (auto* l : {&message_, &details_, &update_.line(), &codeHint_, &includes_}) {
        l->setColour(juce::Label::textColourId, juce::Colour(p.muted));
    }
    headline_.setFont(skin_->font(TextRole::headline));
    code_.setFont(skin_->font(TextRole::code));
    // The Powered by line: the quietest text on the screen, the name a step brighter.
    for (auto* l : {&badgeBefore_, &badgeAfter_}) {
        l->setColour(juce::Label::textColourId, juce::Colour(p.subtle));
        l->setFont(compat::font(PoweredByLink::kTextHeight));
        l->setBorderSize({});
    }
    const LinkColours link = linkColours(branding_, p);
    badgeLink_.setColours(link.rest, link.hover);
    for (auto* e : {&serial_, &email_}) { // the placeholder, in the muted text
        e->setTextToShowWhenEmpty(e->getTextToShowWhenEmpty(), juce::Colour(p.muted));
    }
    repaint();
}

void ActivationComponent::copyDiagnostics() {
    copier_(controller_.diagnostics());
    copied_ = true;
    refresh();
    juce::Timer::callAfterDelay(
        5'000, [self = juce::Component::SafePointer<ActivationComponent>(this), copy = ++copies_] {
            if (self != nullptr && self->copies_ == copy) {
                self->copied_ = false;
                self->refresh();
            }
        });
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
    news_.setVisible(false);
    includes_.setVisible(false); // the trial's, which isn't on offer while a code waits
    for (auto* hidden : {&activate_, &trial_, &saveRequest_, &loadFile_, &signIn_, &buy_}) {
        hidden->setVisible(false);
    }
}

void ActivationComponent::refresh() {
    const View& v = controller_.view();
    // The controller's clock, as of this View: the one the licence logic decides by.
    const std::int64_t now = v.nowUnix;
    const ScreenText& t = text();
    headline_.setText(headline(v, now, t), juce::dontSendNotification);
    message_.setText(dropping_           ? t(Msg::MessageDropFile)
                     : v.busy            ? t(Msg::MessageWorking)
                     : confirmingRemove_ ? t(Msg::MessageConfirmRemove)
                     : copied_           ? t(Msg::MessageDiagnosticsCopied)
                                         : resultMessage(v, t),
                     juce::dontSendNotification);
    colourMessage(v);
    if (v.notices != noticesShown_) {
        noticesShown_ = v.notices;
        noticeOn_ = true;
    }
    if (noticeOn_) { // written again on each refresh, so a new language reaches it too
        notice_.setText(t(Msg::NoticeChanged, {{"headline", headline(v, now, t)}}),
                        juce::dontSendNotification);
    }
    const LicenseState s = v.snapshot.state;
    const bool on = activated(s);
    const bool floating = s == LicenseState::FloatingLeased || s == LicenseState::FloatingLeaseLost;
    details_.setText(on ? detailsLine(v, now, t) : juce::String(), juce::dontSendNotification);
    serial_.setVisible(!on);
    activate_.setVisible(!on);
    // A trial only where there has been no licence: the server refuses one to a computer whose
    // trial ended (TRIAL_USED), and a lapsed licence wants renewing, not a trial. A product
    // without a trial offers none.
    const bool offerTrial =
        (s == LicenseState::Unlicensed || s == LicenseState::Loading) && v.trialOffered;
    email_.setVisible(offerTrial);
    // News needs an address to go to: the box shows once one is typed.
    news_.setVisible(offerTrial && email_.getText().trim().isNotEmpty());
    trial_.setVisible(offerTrial);
    includes_.setVisible((offerTrial || s == LicenseState::Trial) &&
                         !branding_.trialIncludes.isEmpty());
    details_.setVisible(on);
    // A floating seat renews on its own. An expired licence asks again on request: a renewal
    // reaches the plugin at the server's next answer, and a clock set right at a fresh one.
    // An ended trial has nothing to renew; one whose token ran out offline before the trial did
    // only needs to ask again.
    const bool trial = v.claims && v.claims->trial;
    const bool renewable = s == LicenseState::Expired && !v.licenseId.empty() &&
                           (!trial || v.trialAwaitsConnection(now));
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
    update_.show(v, t, on);
    showBuy(v);
    showSignIn(v);
    resized();
}

/// The message in the error colour while it is a refusal's or a failure's, else muted.
void ActivationComponent::colourMessage(const View& v) {
    const auto k = v.last.kind;
    const bool failed = !dropping_ && !v.busy && !confirmingRemove_ && !copied_ &&
                        (k == Outcome::Kind::Denied || k == Outcome::Kind::Refused ||
                         k == Outcome::Kind::Unreachable || k == Outcome::Kind::Failed);
    const skin::Palette& p = skin_->palette();
    message_.setColour(juce::Label::textColourId, juce::Colour(failed ? p.badFg : p.muted));
}

void ActivationComponent::showBuy(const View& v) {
    const LicenseState s = v.snapshot.state;
    // Renew: a licence (not a trial) that expired, a lapsed subscription among them.
    const bool renew = s == LicenseState::Expired && !(v.claims && v.claims->trial);
    const bool wanted = s == LicenseState::Unlicensed || s == LicenseState::Trial ||
                        s == LicenseState::Expired || s == LicenseState::Revoked;
    buy_.setButtonText(text()(renew ? Msg::ButtonRenew : Msg::ButtonBuy));
    // A clock set behind makes a good licence look expired: setting it right is the answer,
    // not paying again.
    buy_.setVisible(wanted && !v.clockBehind && !v.buyLink().empty());
}

/// The first click asks; a second within five seconds removes the licence from this computer.
/// Two clicks rather than a dialog: a modal window inside a host is easy to lose behind it.
void ActivationComponent::removeClicked() {
    if (confirmingRemove_) {
        confirmingRemove_ = false;
        deactivate_.setButtonText(text()(Msg::ButtonRemove));
        controller_.deactivate();
        return;
    }
    confirmingRemove_ = true;
    deactivate_.setButtonText(text()(Msg::ButtonConfirmRemove));
    refresh();
    juce::Timer::callAfterDelay(
        5'000,
        [self = juce::Component::SafePointer<ActivationComponent>(this), ask = ++removeAsks_] {
            if (self != nullptr && self->confirmingRemove_ && self->removeAsks_ == ask) {
                self->confirmingRemove_ = false;
                self->deactivate_.setButtonText(self->text()(Msg::ButtonRemove));
                self->refresh();
            }
        });
}

} // namespace afterglow::juce_adapter
