// FeedbackComponent: what the form does. Its layout and painting are in FeedbackLook.cpp,
// its keys in FeedbackKeys.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// Characters left at which the form starts to count them, so it never hurries anyone.
constexpr int kCountFrom = 300;
/// The most text the message field takes: past the limit, so that a long paste is the user's to
/// shorten rather than cut behind their back.
constexpr int kFieldLimit = 5 * FeedbackOutbox::kMaxMessage;
constexpr int kFeedbackFrameMs = 16;
constexpr double kRingMs = 700; ///< The thanks' ring and tick, drawn once.
/// The most one frame moves an animation on, so a late frame is no jump.
constexpr double kMaxStepMs = 50;

void announce(const juce::String& words, bool urgent) {
    using Priority = juce::AccessibilityHandler::AnnouncementPriority;
    juce::AccessibilityHandler::postAnnouncement(words, urgent ? Priority::high : Priority::medium);
}

} // namespace

class FeedbackComponent::ShowingWatcher final : public juce::ComponentMovementWatcher {
  public:
    explicit ShowingWatcher(FeedbackComponent& form)
        : juce::ComponentMovementWatcher(&form), form_(form) {}
    using juce::ComponentMovementWatcher::componentMovedOrResized;
    using juce::ComponentMovementWatcher::componentVisibilityChanged;
    void componentMovedOrResized(bool, bool) override {}
    void componentPeerChanged() override { form_.showingChanged(); }
    void componentVisibilityChanged() override { form_.showingChanged(); }

  private:
    FeedbackComponent& form_;
};

FeedbackComponent::FeedbackComponent(FeedbackOutbox& outbox)
    : outbox_(outbox), shown_(outbox.state()) {
    setLookAndFeel(skin_.get());
    setLinkOpener({});
    setClipboard({});
    for (auto* l :
         {&eyebrow_, &headline_, &count_, &emailNote_, &problem_, &note_, &thanks_, &thanksNote_}) {
        l->setInterceptsMouseClicks(false, false);
    }
    thanks_.setCentred(true);
    thanksNote_.setCentred(true);
    // In reading order, which Tab and a screen reader follow.
    for (auto* c : std::initializer_list<juce::Component*>{
             &eyebrow_, &headline_, &kinds_, &message_, &count_, &email_, &emailNote_, &problem_,
             &instead_, &note_, &send_, &thanks_, &thanksNote_, &another_, &done_}) {
        addChildComponent(*c);
    }
    poweredBy_.addTo(*this);
    poweredBy_.link.onClick = [this] { opener_(kAfterglowSite); };

    kinds_.setSegments({"", ""});
    kinds_.onChange = [this](int) { typed(); };
    for (auto* e : {&message_, &email_}) {
        e->onTextChange = [this] { typed(); };
        // Esc and Return go on to keyPressed(), which knows whether there is a form to close.
        e->setEscapeAndReturnKeysConsumed(false);
    }
    message_.setMultiLine(true);
    message_.setReturnKeyStartsNewLine(true);
    message_.setInputRestrictions(kFieldLimit);
    message_.setScrollBarThickness(8);
    email_.setInputRestrictions(FeedbackOutbox::kMaxEmail);
    email_.onReturnKey = [this] { send(); };
    send_.onClick = [this] { send(); };
    instead_.onClick = [this] { supportEmail_.isNotEmpty() ? writeEmailInstead() : copyMessage(); };
    done_.onClick = [this] { close(); };
    another_.onClick = [this] { outbox_.startOver(); };
    setButtonRole(send_, ButtonRole::Primary);
    setButtonRole(done_, ButtonRole::Primary);
    setButtonRole(instead_, ButtonRole::Link);
    for (auto* b : {&send_, &instead_, &done_, &another_}) {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    juce::Desktop::getInstance().addFocusChangeListener(this);
    addMouseListener(this, true); // a click on any part: the last input was the mouse
    applyText();
    styleFields();
    applyColours();
    outbox_.addChangeListener(this);
    // A size until the parent gives the real one, so the draft's text goes into a field with a
    // width: with none, older JUCE wraps it letter by letter, seconds for a long message.
    setSize(kMinWidth, kMinHeight);
    refresh();
    watcher_ = std::make_unique<ShowingWatcher>(*this);
}

FeedbackComponent::~FeedbackComponent() {
    watcher_.reset();
    removeMouseListener(this);
    juce::Desktop::getInstance().removeFocusChangeListener(this);
    outbox_.removeChangeListener(this);
    typed();
    if (showing_) {
        outbox_.startOver(); // thanks once seen are not shown again
    }
    setLookAndFeel(nullptr);
}

void FeedbackComponent::setLinkOpener(std::function<void(const juce::String&)> open) {
    opener_ = open ? std::move(open)
                   : [](const juce::String& url) { juce::URL(url).launchInDefaultBrowser(); };
}

void FeedbackComponent::setClipboard(std::function<void(const juce::String&)> copy) {
    copier_ = copy ? std::move(copy) : [](const juce::String& words) {
        juce::SystemClipboard::copyTextToClipboard(words);
    };
}

void FeedbackComponent::changeListenerCallback(juce::ChangeBroadcaster*) {
    refresh();
}

void FeedbackComponent::showingChanged() {
    const bool now = isShowing();
    if (now == showing_) {
        return;
    }
    showing_ = now;
    if (!now) {
        stopTimer();
        typed();
        copied_ = false;
        outbox_.startOver(); // thanks once seen are not shown again
        return;
    }
    outbox_.offerHolderEmail();
    ringDrawn_ = 0;
    shownProblem_ = FeedbackOutbox::Problem::None; // one from while it was hidden is news
    refresh();
    // Once the window around it is in front: a focus given before that doesn't last.
    juce::MessageManager::callAsync([self = juce::Component::SafePointer<FeedbackComponent>(this)] {
        if (self != nullptr) {
            self->focusFirst();
        }
    });
}

void FeedbackComponent::focusFirst() {
    focusFirst(true);
}

void FeedbackComponent::focusFirst(bool allowed) {
    if (!allowed || !isShowing()) {
        return;
    }
    if (thanking()) {
        (done_.isVisible() ? done_ : another_).grabKeyboardFocus();
    } else if (!email_.hasKeyboardFocus(true) && !message_.hasKeyboardFocus(true)) {
        message_.grabKeyboardFocus();
        message_.moveCaretToEnd();
    }
}

/// JUCE says a field changed a moment after the key, so whatever closes or sends takes the
/// fields first: the last word typed is part of the message.
void FeedbackComponent::typed() {
    if (outbox_.state() != FeedbackOutbox::State::Writing) {
        return;
    }
    const FeedbackOutbox::Draft fields{kinds_.selected() == 1 ? FeedbackKind::Idea
                                                              : FeedbackKind::Bug,
                                       message_.getText(), email_.getText()};
    if (fields != synced_) {
        copied_ = false;
        synced_ = fields;
        outbox_.setDraft(fields);
    }
}

void FeedbackComponent::send() {
    typed();
    copied_ = false;
    outbox_.send();
}

void FeedbackComponent::close() {
    // After this key or click is done with: onClose may delete the form, and JUCE still uses
    // the field or button that called.
    juce::MessageManager::callAsync([self = juce::Component::SafePointer<FeedbackComponent>(this)] {
        if (self != nullptr && self->onClose) {
            const auto closing = self->onClose; // a copy: it may go with the form
            closing();
        }
    });
}

void FeedbackComponent::copyMessage() {
    copier_(outbox_.draft().message);
    copied_ = true;
    refresh();
    announce(problem_.getText(), false);
}

void FeedbackComponent::writeEmailInstead() {
    // The message by clipboard: a mail link has a limit that a message can pass.
    const ScreenText& t = text();
    const juce::String subject =
        t(outbox_.draft().kind == FeedbackKind::Bug ? Msg::FeedbackBug : Msg::FeedbackIdea) + " (" +
        details() + ")";
    copyMessage();
    opener_("mailto:" + supportEmail_ + "?subject=" + juce::URL::addEscapeChars(subject, false));
}

void FeedbackComponent::refresh() {
    using State = FeedbackOutbox::State;
    using Problem = FeedbackOutbox::Problem;
    const ScreenText& t = text();
    const bool hadFocus = hasKeyboardFocus(true);
    const bool thanks = thanking();
    const State before = std::exchange(shown_, outbox_.state());
    const Problem problem = outbox_.problem();
    const Problem problemBefore = std::exchange(shownProblem_, problem);

    eyebrow_.setWords(eyebrowWords(branding_, t));
    eyebrow_.setVisible(eyebrow_.getText().isNotEmpty());
    headline_.setWords(t(thanks                     ? Msg::FeedbackSentTitle
                         : problem != Problem::None ? Msg::FeedbackNotSentTitle
                                                    : Msg::FeedbackTitle));
    headline_.setVisible(true);
    if (thanks) { // before the fields go, so that the focus has somewhere to be
        const FeedbackOutbox::Draft& sent = outbox_.sent();
        thanks_.setWords(
            t(sent.kind == FeedbackKind::Bug ? Msg::FeedbackThanksBug : Msg::FeedbackThanksIdea));
        thanksNote_.setWords(
            sent.email.isEmpty()
                ? t(Msg::FeedbackThanks, {{"product", productName()}})
                : t(Msg::FeedbackThanksReply, {{"product", productName()}, {"email", sent.email}}));
    }
    for (auto* c : std::initializer_list<juce::Component*>{&thanks_, &thanksNote_, &another_}) {
        c->setVisible(thanks);
    }
    done_.setVisible(thanks && onClose != nullptr);
    setButtonRole(another_, onClose != nullptr ? ButtonRole::Secondary : ButtonRole::Primary);
    if (shown_ != before) {
        turn_ = 0;
        ringDrawn_ = 0;
        lastFrameMs_ = juce::Time::getMillisecondCounterHiRes();
    }
    refreshProblem();
    applyColours();
    resized();
    if (thanks && shown_ != before) {
        focusFirst(hadFocus); // off the fields before they hide
    }
    refreshFields();
    if (shown_ != before || (problem != Problem::None && problem != problemBefore)) {
        sayWhatChanged(hadFocus);
    }
    animate();
    repaint();
}

/// The fields as the draft and the state want them. One that stays is never hidden and shown
/// again, nor its text set again: either would take the keyboard, or text still being composed.
void FeedbackComponent::refreshFields() {
    using State = FeedbackOutbox::State;
    const ScreenText& t = text();
    const bool thanks = thanking();
    const bool sending = outbox_.state() == State::Sending;
    const FeedbackOutbox::Draft& draft = outbox_.draft();
    if (draft.message != synced_.message) {
        message_.setText(draft.message, false);
    }
    if (draft.email != synced_.email) {
        email_.setText(draft.email, false);
    }
    synced_ = draft;
    kinds_.select(draft.kind == FeedbackKind::Idea ? 1 : 0);
    message_.setHint(
        t(draft.kind == FeedbackKind::Idea ? Msg::FeedbackIdeaHint : Msg::FeedbackBugHint));
    for (auto* c : std::initializer_list<juce::Component*>{&kinds_, &message_, &email_, &emailNote_,
                                                           &note_, &send_}) {
        c->setVisible(!thanks);
    }
    kinds_.setEnabled(!sending);
    message_.setReadOnly(sending);
    email_.setReadOnly(sending);
    setFieldError(email_, outbox_.problem() == FeedbackOutbox::Problem::BadEmail);
    setFieldError(message_, outbox_.problem() == FeedbackOutbox::Problem::BadMessage);
    // While sending it stays enabled, so that it keeps the focus; the outbox ignores a press.
    send_.setEnabled(sending || outbox_.canSend());
    setButtonBusy(send_, sending);
}

void FeedbackComponent::refreshProblem() {
    using Problem = FeedbackOutbox::Problem;
    using State = FeedbackOutbox::State;
    const ScreenText& t = text();
    const Problem p = outbox_.problem();
    const bool sending = outbox_.state() == State::Sending;
    const bool inBox = p != Problem::None && p != Problem::BadEmail; // that one by its field
    const bool other =
        p == Problem::Unreachable || p == Problem::TooMany || p == Problem::Unavailable;
    supportEmail_ = !other                    ? juce::String()
                    : supportEmail_.isEmpty() ? outbox_.supportEmail()
                                              : supportEmail_;
    problem_.setWords(!copied_ ? problemWords()
                      : supportEmail_.isEmpty()
                          ? t(Msg::FeedbackCopied)
                          : t(Msg::FeedbackEmailCopied, {{"email", supportEmail_}}));
    problem_.setVisible(inBox);
    instead_.setVisible(other);
    instead_.setButtonText(
        t(supportEmail_.isEmpty() ? Msg::FeedbackCopy : Msg::FeedbackEmailInstead));
    emailNote_.setWords(p == Problem::BadEmail ? problemWords() : t(Msg::FeedbackEmailWhy));
    note_.setWords(sending ? t(Msg::FeedbackKeepsSending)
                           : t(Msg::FeedbackSentWith, {{"details", details()}}));
    send_.setButtonText(t(sending
                              ? (outbox_.retrying() ? Msg::FeedbackRetrying : Msg::FeedbackSending)
                          : p == Problem::Unreachable ? Msg::FeedbackTryAgain
                                                      : Msg::FeedbackSend));
    const int left = FeedbackOutbox::kMaxMessage - outbox_.messageLength();
    count_.setWords(left < 0 ? t(Msg::FeedbackOver, {{"count", juce::String(-left)}})
                             : t(Msg::FeedbackLeft, {{"count", juce::String(left)}}));
    count_.setVisible(!thanking() && left <= kCountFrom);
}

/// The state or the problem changed: said to a screen reader, and the keyboard put where the
/// user goes on, if it is in the form: an answer may come while they are in the host.
void FeedbackComponent::sayWhatChanged(bool hadFocus) {
    using Problem = FeedbackOutbox::Problem;
    const Problem problem = outbox_.problem();
    if (!isShowing() || outbox_.state() == FeedbackOutbox::State::Sending) {
        return;
    }
    if (thanking()) {
        announce(headline_.getText() + ". " + thanks_.getText() + ".", false);
    } else if (problem != Problem::None) {
        announce(headline_.getText() + ". " + problemWords(), true);
    }
    if (hadFocus && problem == Problem::BadEmail) {
        email_.grabKeyboardFocus();
        email_.selectAll();
    } else {
        focusFirst(hadFocus);
    }
}

void FeedbackComponent::animate() {
    const bool sending = outbox_.state() == FeedbackOutbox::State::Sending;
    if (prefersReducedMotion()) {
        ringDrawn_ = 1.0F;
    }
    const bool moving = (sending && !prefersReducedMotion()) || (thanking() && ringDrawn_ < 1.0F);
    if (!moving || !showing_) {
        stopTimer();
    } else if (!isTimerRunning()) {
        lastFrameMs_ = juce::Time::getMillisecondCounterHiRes();
        startTimer(kFeedbackFrameMs);
    }
}

void FeedbackComponent::timerCallback() {
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double ms = std::min(kMaxStepMs, now - std::exchange(lastFrameMs_, now));
    if (thanking()) {
        ringDrawn_ = std::min(1.0F, ringDrawn_ + static_cast<float>(ms / kRingMs));
        repaint(ring_.expanded(4));
        if (ringDrawn_ >= 1.0F) {
            stopTimer();
        }
        return;
    }
    turn_ = std::fmod(turn_ + static_cast<float>(ms / kSpinnerTurnMs), 1.0F);
    setSpinnerTurn(send_, turn_);
    repaint(logoArea_.expanded(8));
}

std::unique_ptr<juce::AccessibilityHandler> FeedbackComponent::createAccessibilityHandler() {
    return std::make_unique<juce::AccessibilityHandler>(*this,
                                                        juce::AccessibilityRole::dialogWindow);
}

} // namespace afterglow::juce_adapter
