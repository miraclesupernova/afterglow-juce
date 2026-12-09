// ActivationComponent's bodies: which parts each state shows, in which roles. Where they go is
// in ActivationLayout.cpp and ActivationBodies.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

bool activated(LicenseState s) {
    return s == LicenseState::Licensed || s == LicenseState::Trial ||
           s == LicenseState::GracePeriod || s == LicenseState::FloatingLeased ||
           s == LicenseState::FloatingLeaseLost;
}

void show(juce::Button& b, ButtonRole role, Icon icon = Icon::none, bool small = false) {
    setButtonRole(b, role);
    setButtonIcon(b, icon);
    setButtonSmall(b, small);
    b.setVisible(true);
}

/// The code spelled out for a screen reader: "K Q 7 dash 4 M X" rather than a word.
juce::String spelled(const juce::String& code) {
    juce::StringArray parts;
    for (const auto c : code) {
        parts.add(juce::String::charToString(c));
    }
    return parts.joinIntoString(" ");
}

} // namespace

void ActivationComponent::showTabs(const View& v, bool on) {
    const ScreenText& t = text();
    const LicenseState s = v.snapshot.state;
    // A trial only where there has been no licence: the server refuses one to a computer whose
    // trial ended (TRIAL_USED), and a lapsed licence wants renewing, not a trial. A product
    // without a trial offers none.
    const bool offerTrial = (s == LicenseState::Unlicensed || s == LicenseState::Loading) &&
                            v.trialOffered && !enteringSerial_;
    const Tab was = tab();
    tabKinds_ = {Tab::activate};
    juce::StringArray names{t(Msg::TabActivate)};
    if (offerTrial) {
        tabKinds_.push_back(Tab::trial);
        names.add(t(Msg::TabTrial));
    }
    tabKinds_.push_back(Tab::offline);
    names.add(t(Msg::TabOffline));
    tabs_.setSegments(names);
    // The tab shown stays where it still is; one that went (the server has no trial) leaves
    // the window on Activate, not on whichever tab took its place.
    int at = 0;
    for (std::size_t i = 0; i < tabKinds_.size(); ++i) {
        if (tabKinds_[i] == was) {
            at = static_cast<int>(i);
        }
    }
    tabs_.select(at);
    const bool idle = !v.busy && s != LicenseState::Loading;
    tabs_.setVisible(on);
    tabs_.setEnabled(idle);
    section_.setVisible(on);
    switch (tab()) {
    case Tab::activate: {
        section_.setWords(t(Msg::CaptionActivate));
        const bool activating = v.busy && pending_ == &activate_;
        activate_.setButtonText(t(activating ? Msg::ButtonActivating : Msg::ButtonActivate));
        show(activate_, ButtonRole::primary);
        setButtonBusy(activate_, activating);
        activate_.setEnabled(idle || activating); // busy, not disabled: it shows the work
        serial_.setVisible(true);
        serial_.setEnabled(idle);
        hint_.setVisible(true);
        orOffered_ = true; // shown by the layout, where it fits
        show(signIn_, ButtonRole::secondary, Icon::user);
        if (!v.buyLink().empty()) {
            buy_.setButtonText(t(Msg::ButtonBuy));
            show(buy_, ButtonRole::secondary, Icon::bag);
        }
        break;
    }
    case Tab::trial:
        section_.setWords(t(Msg::CaptionTrial));
        includes_.setWords(branding_.trialIncludes.joinIntoString("\n"));
        includes_.setLinePitch(22); // 20 of text and 2 apart, as the ticks are drawn
        includes_.setVisible(!branding_.trialIncludes.isEmpty());
        email_.setVisible(true);
        // Unticked until the customer ticks it; it counts only with an address to send to.
        news_.setVisible(true);
        news_.setEnabled(idle);
        show(trial_, ButtonRole::primary);
        break;
    case Tab::offline:
        section_.setWords(t(Msg::CaptionOffline));
        step1_.setVisible(true);
        step2_.setVisible(true);
        // Once a request is saved, loading the file that comes back is the next step.
        show(saveRequest_, requestSaved_ ? ButtonRole::secondary : ButtonRole::primary,
             Icon::fileDown);
        show(loadFile_, requestSaved_ ? ButtonRole::primary : ButtonRole::secondary, Icon::fileUp);
        dropOffered_ = true; // shown by the layout, where it fits
        break;
    }
    for (auto* b : {&trial_, &saveRequest_, &loadFile_, &signIn_, &buy_}) {
        b->setEnabled(idle);
        setButtonBusy(*b, v.busy && pending_ == b);
    }
    email_.setEnabled(idle);
}

/// While a code waits for approval: the code, and the ways to reach the page. The window
/// that asked opens the page once per code; others only show it.
void ActivationComponent::showSignIn(const View& v) {
    const juce::String code(v.signIn->userCode);
    code_.setWords(code);
    code_.setSpokenTitle(spelled(code));
    for (auto* l : {&code_, &codeCaption_, &signInText_}) {
        l->setVisible(true);
    }
    show(openPage_, ButtonRole::primary, Icon::external);
    show(copyLink_, ButtonRole::secondary, Icon::copy);
    show(cancelSignIn_, ButtonRole::secondary);
    if (startedHere_ && v.signIn->userCode != openedCode_) {
        openedCode_ = v.signIn->userCode;
        // Spent on this code: the next one is opened only by the window whose click asked for
        // it, even when this window never saw the sign-in end between the two.
        startedHere_ = false;
        opener_(juce::String(v.signIn->verificationUriComplete));
    }
}

void ActivationComponent::showCard(const View& v) {
    const ScreenText& t = text();
    const std::int64_t now = v.nowUnix;
    const LicenseState s = v.snapshot.state;
    View plain = v; // the details without the licence line: the ID has a span of its own
    plain.licenseId.clear();
    const juce::String details = detailsLine(plain, now, t).replace("\n", " ");
    const auto licence = licenceSpans(juce::String(v.licenseId), t);
    std::vector<ScreenLabel::Span> caption;
    if (s == LicenseState::Trial) {
        cardLine_.setWords(details);
    } else if (const auto holder = v.licensedTo()) {
        const juce::String sentence = t(Msg::CardLicensedTo, {{"holder", "{holder}"}});
        const int at = sentence.indexOf("{holder}");
        std::vector<ScreenLabel::Span> spans{{sentence.substring(0, at), TextRole::body}};
        if (holder->name.isNotEmpty()) {
            spans.push_back({holder->name, TextRole::strong});
            if (holder->email.isNotEmpty()) {
                spans.push_back({" (" + holder->email + ")", TextRole::body});
            }
        } else {
            spans.push_back({holder->email, TextRole::strong});
        }
        spans.push_back({sentence.substring(at + 8), TextRole::body});
        cardLine_.setSpans(spans);
        caption.push_back({details, TextRole::caption});
    } else {
        cardLine_.setWords(details.isNotEmpty() ? details : t(Msg::HeadlineLicensed));
    }
    if (!licence.empty()) {
        if (!caption.empty() && caption.front().text.isNotEmpty()) {
            caption.push_back(
                {t(Msg::FormatJoined, {{"first", ""}, {"second", ""}}), TextRole::caption});
        } else {
            caption.clear();
        }
        caption.insert(caption.end(), licence.begin(), licence.end());
    }
    cardCaption_.setSpans(caption);
    cardLine_.setVisible(true);
    cardCaption_.setVisible(!caption.empty());
    const bool floating = s == LicenseState::FloatingLeased;
    if (!floating) {
        show(check_, ButtonRole::secondary, Icon::refresh, true);
    }
    if (floating) {
        show(release_, ButtonRole::secondary, Icon::none, true);
        if (!v.borrowingOff) {
            show(borrow_, ButtonRole::secondary, Icon::none, true);
        }
    }
    // A borrow counts on the server until its end, and the server refuses to deactivate the
    // computer until then (BORROWED_SEAT_HELD): the details line says why.
    if (v.borrowHeldUntil <= now) {
        show(deactivate_, ButtonRole::danger, Icon::none, true);
    }
    bool primaryTaken = false;
    if (s == LicenseState::Trial) {
        if (!v.buyLink().empty()) {
            buy_.setButtonText(t(Msg::ButtonBuy));
            show(buy_, ButtonRole::primary, Icon::bag);
            primaryTaken = true;
        }
        linkLead_.setWords(t(Msg::LinkAlreadyBought));
        serialLink_.setButtonText(t(Msg::LinkActivateSerial));
        linkLead_.setVisible(true);
        serialLink_.setVisible(true);
    }
    updatesTitle_.setVisible(true);
    beta_.setVisible(true);
    beta_.setEnabled(!v.busy);
    beta_.setToggleState(v.betaUpdates, juce::dontSendNotification);
    update_.show(v, t, true, !primaryTaken);
    for (auto* b : {&check_, &release_, &borrow_, &deactivate_, &buy_}) {
        b->setEnabled(!v.busy);
        setButtonBusy(*b, v.busy && pending_ == b);
    }
}

void ActivationComponent::showProblem(const View& v) {
    const ScreenText& t = text();
    const LicenseState s = v.snapshot.state;
    const std::int64_t now = v.nowUnix;
    calloutText_.setWords(model_.callout.text);
    calloutCaption_.setSpans(model_.callout.caption);
    calloutText_.setVisible(true);
    calloutCaption_.setVisible(!model_.callout.caption.empty());
    const bool trial = v.claims && v.claims->trial;
    const bool canBuy = !v.buyLink().empty() && !v.clockBehind;
    // The way to the tabs, as a link under the actions: "Already bought?" for a trial.
    const auto offerSerialLink = [&] {
        linkLead_.setWords(t(trial ? Msg::LinkAlreadyBought : Msg::LinkHaveAnother));
        serialLink_.setButtonText(t(trial ? Msg::LinkActivateSerial : Msg::ButtonOtherSerial));
        linkLead_.setVisible(true);
        serialLink_.setVisible(true);
    };
    // Renew: a licence (not a trial) that expired, a lapsed subscription among them.
    buy_.setButtonText(t(s == LicenseState::Expired && !trial ? Msg::ButtonRenew : Msg::ButtonBuy));
    switch (s) {
    case LicenseState::GracePeriod:
        show(check_, ButtonRole::primary, Icon::refresh);
        break;
    case LicenseState::Revoked:
        show(otherSerial_, ButtonRole::primary, Icon::key);
        if (canBuy) {
            show(buy_, ButtonRole::secondary, Icon::bag);
        }
        break;
    case LicenseState::FloatingLeaseLost:
        show(lease_, ButtonRole::primary, Icon::refresh);
        if (canBuy) {
            show(buy_, ButtonRole::secondary, Icon::bag);
        }
        if (model_.offersOtherSerial) {
            offerSerialLink();
        }
        break;
    case LicenseState::Expired: {
        // An expired licence asks again on request: a renewal reaches the plugin at the
        // server's next answer, and a clock set right at a fresh one. An ended trial has
        // nothing to renew; one whose token ran out offline only needs to ask again.
        const bool waits = v.trialAwaitsConnection(now) || v.clockBehind;
        const bool renewable = !v.licenseId.empty() && (!trial || waits);
        const bool buyLeads = canBuy && !waits;
        if (buyLeads) {
            show(buy_, ButtonRole::primary, Icon::bag);
        }
        if (renewable) {
            show(check_, buyLeads ? ButtonRole::secondary : ButtonRole::primary, Icon::refresh);
        }
        if (canBuy && waits && !v.clockBehind) {
            show(buy_, ButtonRole::secondary, Icon::bag);
        }
        if (model_.offersOtherSerial) {
            offerSerialLink();
        }
        break;
    }
    case LicenseState::Loading:
    case LicenseState::Unlicensed:
    case LicenseState::Trial:
    case LicenseState::Licensed:
    case LicenseState::FloatingLeased:
        break;
    }
    const bool on = activated(s);
    if (on && v.borrowHeldUntil <= now) {
        show(deactivate_, ButtonRole::danger);
    }
    if (on) {
        updatesTitle_.setVisible(true);
        beta_.setVisible(true);
        beta_.setEnabled(!v.busy);
        beta_.setToggleState(v.betaUpdates, juce::dontSendNotification);
        update_.show(v, t, true, false);
    }
    for (auto* b : {&check_, &lease_, &buy_, &deactivate_, &otherSerial_, &serialLink_}) {
        b->setEnabled(!v.busy);
        setButtonBusy(*b, v.busy && pending_ == b);
    }
}

/// Every part of every body hidden, before the state's are shown.
void ActivationComponent::hideBody() {
    orOffered_ = dropOffered_ = false;
    for (juce::Component* c : std::initializer_list<juce::Component*>{
             &section_,     &updatesTitle_,   &hint_,       &includes_,    &step1_,
             &step2_,       &dropHint_,       &or_,         &cardLine_,    &cardCaption_,

             &calloutText_, &calloutCaption_, &linkLead_,   &codeCaption_, &code_,
             &signInText_,  &tabs_,

             &beta_,        &news_,           &serial_,     &email_,       &activate_,
             &trial_,       &check_,          &deactivate_, &release_,     &lease_,
             &borrow_,      &saveRequest_,    &loadFile_,   &signIn_,      &openPage_,
             &copyLink_,    &cancelSignIn_,   &buy_,        &otherSerial_, &serialLink_}) {
        c->setVisible(false);
    }
    for (auto* b :
         {&activate_, &trial_, &check_, &deactivate_, &release_, &lease_, &borrow_, &saveRequest_,
          &loadFile_, &signIn_, &openPage_, &copyLink_, &cancelSignIn_, &buy_, &otherSerial_}) {
        setButtonRole(*b, ButtonRole::secondary);
        setButtonSmall(*b, false);
        setButtonBusy(*b, false);
    }
    setButtonRole(serialLink_, ButtonRole::link);
    update_.show(controller_.view(), text(), false);
}

} // namespace afterglow::juce_adapter
