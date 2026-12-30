// ActivationComponent's layout: the frame (header, body, foot) and the not-activated tabs. The
// other bodies are in ActivationBodies.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

namespace {

constexpr int kAlertRoom = 24;   ///< An error's icon and the gap to its words.
constexpr int kShortField = 262; ///< The serial field keeps this much beside its button.

int bestWidth(juce::Button& b, int height) {
    if (auto* t = dynamic_cast<juce::TextButton*>(&b)) {
        return t->getBestWidthForHeight(height);
    }
    return b.getWidth();
}

} // namespace

void ActivationComponent::resized() {
    const Theme& t = theme();
    const ScreenFrame f = screenFrame(t, getWidth(), getHeight(), kMaxColumnWidth);
    if (skin_->setCompact(f.compact)) {
        applyColours(); // the fields' and the foot's type follow the size
    }
    body_ = f.body;
    for (auto* r : {&card_, &callout_, &noticeBox_, &codeBox_, &dropZone_, &orLine_, &stepOne_,
                    &stepTwo_, &messageIcon_}) {
        *r = {};
    }
    layOutHeader(f);
    layOutFoot(f);
    fitBody(f);
    if (dropping_) { // the overlay's icon, title and words, centred on the body
        const auto over = body_.expanded(8);
        const int words = std::min(280, over.getWidth() - 32);
        const int textH = overlayText_.heightFor(words);
        const int y = over.getCentreY() - (28 + 8 + 24 + 6 + textH) / 2;
        overlayTitle_.setBounds(over.reduced(16, 0).withY(y + 36).withHeight(24));
        overlayText_.setBounds(over.getCentreX() - words / 2, y + 66, words, textH);
    }
    if (sheet_.isVisible()) {
        sheet_.setBounds(getLocalBounds());
    }
}

/// Lays the body out, and again with less while it is too tall for the window: first its parts
/// closer together, then without the notice of a change (the headline and the body say the
/// state too), then without the "Updates" row and the beta box, and last without the offer. A
/// download under way stays: it can always be seen and stopped.
void ActivationComponent::fitBody(const ScreenFrame& f) {
    const ScreenFrame tight = tightened(f);
    for (int less = 0; less <= 4; ++less) {
        noticeBox_ = {};
        message_.setVisible(message_.getText().isNotEmpty());
        notice_.setVisible(noticeOn_ && !dropping_ && less < 2);
        updatesHeading_ = updateShown_ && less < 3;
        update_.setShown(!dropping_ && (less < 4 || update_.downloading()));
        if (layOutBody(less == 0 ? f : tight) <= body_.getBottom()) {
            return;
        }
    }
}

void ActivationComponent::layOutHeader(const ScreenFrame& f) {
    logoArea_ = placeHeader(f, getWidth(), eyebrow_, headline_, &testMode_);
}

void ActivationComponent::layOutFoot(const ScreenFrame& f) {
    const Theme& t = theme();
    footTop_ = getHeight() - f.footer;
    const int tall = t.controls.smallButtonHeight;
    const int y = footTop_ + (f.footer - tall) / 2;
    setButtonRole(diagnostics_, ButtonRole::Secondary);
    setButtonSmall(diagnostics_, true);
    setButtonIcon(diagnostics_, Icon::Copy);
    const int dw = diagnostics_.getBestWidthForHeight(tall);
    diagnostics_.setBounds(f.pad, y, dw, tall);
    // "Powered by Afterglow" at the right, its link 32 pixels tall to hit.
    const int badge = poweredBy_.place(getWidth() - (f.pad - 4), y, tall);
    const int noteX = diagnostics_.getRight() + 10;
    const int line = skin_->linePitch(TextRole::Caption);
    copiedNote_.setBounds(noteX, y + (tall - line) / 2, std::max(0, badge - 10 - noteX), line);
}

/// Lays out the notice, the state's body and the message under it; returns the message's bottom.
int ActivationComponent::layOutBody(const ScreenFrame& f) {
    int bottom = layOutNotice(f, body_);
    const auto rest = body_.withTop(bottom);
    switch (model_.body) {
    case ScreenBody::Tabs:
        bottom = layOutDownload(f, layOutTabs(f, rest));
        break;
    case ScreenBody::SignIn:
        bottom = layOutDownload(f, layOutSignIn(f, rest));
        break;
    case ScreenBody::Card:
        bottom = layOutCard(f, rest);
        break;
    case ScreenBody::Problem:
        bottom = layOutProblem(f, rest);
        break;
    }
    return message_.isVisible() ? layOutMessage(body_, bottom + f.row) : bottom;
}

/// A download still under way on a screen that offers no updates (the licence was removed while
/// it ran): under the body, where it fits. Returns the bottom.
int ActivationComponent::layOutDownload(const ScreenFrame& f, int bottom) {
    if (updateShown_ || dropping_) {
        return bottom;
    }
    update_.setShown(true);
    if (!update_.isVisible()) {
        return bottom;
    }
    const int end = update_.layOutFrom(body_.withTop(bottom + f.section),
                                       theme().controls.buttonHeight, f.row, 8);
    if (end + messageRoom(f) <= body_.getBottom() || !f.tight) {
        return end; // too tall: fitBody() lays it out again, tight
    }
    if (end <= body_.getBottom()) { // the headline has said what the message would
        message_.setVisible(false);
        return end;
    }
    update_.setShown(false); // another tab, or a taller window, has the room
    return bottom;
}

int ActivationComponent::layOutNotice(const ScreenFrame& f, juce::Rectangle<int> area) {
    if (!notice_.isVisible()) {
        return area.getY();
    }
    const int inner = area.getWidth() - kNoticeWordsX - kNoticePadX;
    const int h = notice_.heightFor(inner);
    const int pad = f.compact ? 10 : 13;
    noticeBox_ = area.withHeight(h + 2 * pad);
    notice_.setBounds(area.getX() + kNoticeWordsX, area.getY() + pad, inner, h);
    return noticeBox_.getBottom() + f.section;
}

/// What the message under the body takes, the gap over it included.
int ActivationComponent::messageRoom(const ScreenFrame& f) {
    const int width = body_.getWidth() - (messageIsError_ ? kAlertRoom : 0);
    return message_.isVisible() ? f.row + message_.heightFor(width) : 0;
}

int ActivationComponent::layOutMessage(juce::Rectangle<int> area, int top) {
    if (!message_.isVisible()) {
        return top;
    }
    const int indent = messageIsError_ ? kAlertRoom : 0;
    const int h = message_.heightFor(area.getWidth() - indent);
    message_.setBounds(area.getX() + indent, top, area.getWidth() - indent, h);
    if (messageIsError_) {
        messageIcon_ = {area.getX(), top + 1, 16, 16};
    }
    return top + h;
}

int ActivationComponent::buttonRow(juce::Rectangle<int> area, int top,
                                   const std::vector<juce::Button*>& buttons, int gap) {
    int x = area.getX();
    int bottom = top;
    for (auto* b : buttons) {
        if (!b->isVisible()) {
            continue;
        }
        const int h =
            buttonSmall(*b) ? theme().controls.smallButtonHeight : theme().controls.buttonHeight;
        const int best = bestWidth(*b, h);
        if (x > area.getX() && x + best > area.getRight()) { // no room left: the next row
            x = area.getX();
            top = bottom + gap;
        }
        const int w = std::min(best, area.getWidth());
        b->setBounds(x, top, w, h);
        x += w + gap;
        bottom = std::max(bottom, top + h);
    }
    return bottom;
}

int ActivationComponent::layOutTabs(const ScreenFrame& f, juce::Rectangle<int> area) {
    tabs_.setBounds(area.getX(), area.getY(), area.getWidth(), f.tabs);
    const auto rest = area.withTop(tabs_.getBottom() + f.section);
    auto title = rest.withHeight(20);
    if (back_.isVisible()) { // at the title's right, its target taller than its words
        constexpr int target = 32;
        const int width = back_.getBestWidthForHeight(target);
        back_.setBounds(title.removeFromRight(width).withSizeKeepingCentre(width, target));
        title.removeFromRight(12);
    }
    section_.setBounds(title);
    const auto group = rest.withTrimmedTop(20 + f.row);
    switch (tab()) {
    case Tab::Activate:
        return layOutActivate(f, group);
    case Tab::Trial:
        return layOutTrial(f, group);
    case Tab::Offline:
        return layOutOffline(f, group);
    }
    return rest.getY();
}

int ActivationComponent::layOutActivate(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    const int field = t.controls.fieldHeight;
    const int h = std::max(t.controls.buttonHeight, field); // level with the field beside it
    const int aw = std::max(activate_.getBestWidthForHeight(h), buttonBusy(activate_) ? 120 : 0);
    int y = area.getY();
    if (area.getWidth() - aw - 10 >= kShortField) { // the field and Activate on one row
        serial_.setBounds(area.getX(), y + (h - field) / 2, area.getWidth() - aw - 10, field);
    } else { // Activate under the field, at the right
        serial_.setBounds(area.getX(), y, area.getWidth(), field);
        y += field + 8;
    }
    activate_.setBounds(area.getRight() - aw, y, aw, h);
    y += h + f.row;
    const int indent = fieldRefused_ ? kAlertRoom : 0;
    const int hintH = hint_.heightFor(area.getWidth() - indent);
    hint_.setBounds(area.getX() + indent, y, area.getWidth() - indent, hintH);
    if (fieldRefused_) {
        messageIcon_ = {area.getX(), y + 1, 16, 16};
    }
    y += hintH + f.section;
    // The "or" line only in a window with the room for it.
    const int line = skin_->linePitch(TextRole::Caption);
    const bool orFits = !f.compact && y + line + f.section + h <= area.getBottom();
    or_.setVisible(orOffered_ && !dropping_ && orFits);
    if (or_.isVisible()) {
        const int orW = or_.naturalWidth();
        orLine_ = {area.getX(), y, area.getWidth(), line};
        or_.setBounds(area.getCentreX() - orW / 2, y, orW, line);
        y += line + f.section;
    }
    const int bw = buy_.isVisible() ? buy_.getBestWidthForHeight(h) : 0;
    signIn_.setBounds(area.getX(), y, area.getWidth() - (bw > 0 ? bw + 10 : 0), h);
    if (bw > 0) {
        buy_.setBounds(area.getRight() - bw, y, bw, h);
    }
    return y + h;
}

int ActivationComponent::layOutTrial(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    int y = area.getY();
    tickTops_.clear();
    if (includes_.isVisible()) {
        // Measured: a line that wraps takes its rows, and its tick stays by its first. Each
        // line is centred in its pitch: half the space between two is over the first.
        const int w = area.getWidth() - 24;
        const int apart = kTickPitch - skin_->linePitch(TextRole::Body);
        const int h = includes_.heightFor(w) - apart / 2;
        includes_.setBounds(area.getX() + 24, y - apart / 2, w, h);
        tickTops_ = includes_.paragraphTops(w);
        y = includes_.getBottom() + f.section;
    }
    email_.setBounds(area.getX(), y, area.getWidth(), t.controls.fieldHeight);
    y += t.controls.fieldHeight + f.section;
    const int h = t.controls.buttonHeight;
    const int tw = trial_.getBestWidthForHeight(h);
    trial_.setBounds(area.getRight() - tw, y, tw, h);
    news_.changeWidthToFitText();
    // As tall as the button beside it: Tab reads the row left to right, from the same top.
    news_.setBounds(area.getX(), y, std::min(news_.getWidth(), area.getWidth() - tw - 8), h);
    return y + h;
}

int ActivationComponent::layOutOffline(const ScreenFrame& f, juce::Rectangle<int> area) {
    const int h = theme().controls.buttonHeight;
    const int circle = f.compact ? 21 : 24;
    const int gap = f.compact ? 9 : 12;
    int y = area.getY();
    const std::pair<ScreenLabel*, juce::TextButton*> steps[] = {{&step1_, &saveRequest_},
                                                                {&step2_, &loadFile_}};
    for (const auto& [words, button] : steps) {
        const int bw = button->getBestWidthForHeight(h);
        const int textX = area.getX() + circle + gap;
        const int textW = area.getWidth() - circle - gap - gap - bw;
        const int textH = words->heightFor(textW);
        const int rowH = std::max(h, textH);
        const juce::Rectangle<int> number(area.getX(), y + (rowH - circle) / 2, circle, circle);
        (words == &step1_ ? stepOne_ : stepTwo_) = number;
        words->setBounds(textX, y + (rowH - textH) / 2, textW, textH);
        button->setBounds(area.getRight() - bw, y + (rowH - h) / 2, bw, h);
        y += rowH + f.row;
    }
    const int stepsEnd = y - f.row;
    y = stepsEnd + f.section;
    const int zoneH = f.compact ? 36 : 54;
    const int message = message_.isVisible() ? f.row + message_.heightFor(area.getWidth()) : 0;
    // The drop zone gives way to a message where both don't fit: the whole window takes a
    // dropped file all the same.
    dropHint_.setVisible(dropOffered_ && !dropping_ && y + zoneH + message <= area.getBottom());
    if (!dropHint_.isVisible()) {
        return stepsEnd;
    }
    dropZone_ = {area.getX(), y, area.getWidth(), zoneH};
    const int words = dropHint_.naturalWidth();
    const int line = skin_->linePitch(TextRole::Caption);
    const int x = area.getCentreX() - (17 + 9 + words) / 2 + 26;
    dropHint_.setBounds(x, y + (zoneH - line) / 2, words, line);
    return y + zoneH;
}

} // namespace afterglow::juce_adapter
