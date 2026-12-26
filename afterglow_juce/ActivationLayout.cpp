// ActivationComponent's layout: the frame (header, body, foot) and the not-activated tabs. The
// other bodies are in ActivationBodies.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

namespace {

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
    body_ = f.body;
    for (auto* r : {&card_, &callout_, &noticeBox_, &codeBox_, &dropZone_, &orLine_, &stepOne_,
                    &stepTwo_, &messageIcon_}) {
        *r = {};
    }
    layOutHeader(f);
    layOutFoot(f);
    notice_.setVisible(noticeOn_ && !dropping_);
    if (layOutBody(f) > body_.getBottom() && notice_.isVisible()) {
        // The notice of a change gives way first: the headline and the body say the state too.
        notice_.setVisible(false);
        noticeBox_ = {};
        layOutBody(f);
    }
    if (dropping_) { // the overlay's icon, title and words, centred on the body
        const auto over = body_.expanded(8);
        const int words = std::min(280, over.getWidth() - 32);
        const int textH = overlayText_.heightFor(words);
        const int y = over.getCentreY() - (28 + 8 + 22 + 8 + textH) / 2;
        overlayTitle_.setBounds(over.getX(), y + 36, over.getWidth(), 22);
        overlayText_.setBounds(over.getCentreX() - words / 2, y + 66, words, textH);
    }
    if (sheet_.isVisible()) {
        sheet_.setBounds(getLocalBounds());
    }
}

void ActivationComponent::layOutHeader(const ScreenFrame& f) {
    logoArea_ = placeHeader(f, theme(), getWidth(), eyebrow_, headline_);
}

void ActivationComponent::layOutFoot(const ScreenFrame& f) {
    const Theme& t = theme();
    footTop_ = getHeight() - f.footer;
    const int small = t.controls.smallButtonHeight;
    const int y = footTop_ + (f.footer - small) / 2;
    setButtonRole(diagnostics_, ButtonRole::Secondary);
    setButtonSmall(diagnostics_, true);
    setButtonIcon(diagnostics_, Icon::Copy);
    const int dw = diagnostics_.getBestWidthForHeight(small);
    diagnostics_.setBounds(f.pad, y, dw, small);
    // "Powered by Afterglow" at the right, its link 32 pixels tall to hit.
    const int badge = poweredBy_.place(getWidth() - (f.pad - 4), y, small);
    const int noteX = diagnostics_.getRight() + 10;
    copiedNote_.setBounds(noteX, y + 8, std::max(0, badge - 10 - noteX), 16);
}

/// Lays out the notice, the state's body and the message under it; returns the message's bottom.
int ActivationComponent::layOutBody(const ScreenFrame& f) {
    int bottom = layOutNotice(f, body_);
    const auto rest = body_.withTop(bottom);
    switch (model_.body) {
    case ScreenBody::Tabs:
        bottom = layOutTabs(f, rest);
        break;
    case ScreenBody::SignIn:
        bottom = layOutSignIn(f, rest);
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

int ActivationComponent::layOutNotice(const ScreenFrame& f, juce::Rectangle<int> area) {
    if (!notice_.isVisible()) {
        return area.getY();
    }
    const int inner = area.getWidth() - 2 * 15 - 16 - 10;
    const int h = notice_.heightFor(inner);
    noticeBox_ = area.withHeight(h + 26);
    notice_.setBounds(area.getX() + 41, area.getY() + 13, inner, h);
    return noticeBox_.getBottom() + f.section;
}

int ActivationComponent::layOutMessage(juce::Rectangle<int> area, int top) {
    if (!message_.isVisible()) {
        return top;
    }
    const int indent = messageIsError_ ? 20 : 0; // the alert icon's room
    const int h = message_.heightFor(area.getWidth() - indent);
    message_.setBounds(area.getX() + indent, top, area.getWidth() - indent, h);
    if (messageIsError_) {
        messageIcon_ = {area.getX(), top + 1, 14, 14};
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
    const Theme& t = theme();
    tabs_.setBounds(area.getX(), area.getY(), area.getWidth(), t.controls.segmentedHeight);
    const auto rest = area.withTop(tabs_.getBottom() + f.tabsGap);
    section_.setBounds(rest.getX(), rest.getY(), rest.getWidth(), 20);
    switch (tab()) {
    case Tab::Activate:
        return layOutActivate(f, rest.withTrimmedTop(28));
    case Tab::Trial:
        return layOutTrial(f, rest.withTrimmedTop(28));
    case Tab::Offline:
        return layOutOffline(f, rest.withTrimmedTop(30));
    }
    return rest.getY();
}

int ActivationComponent::layOutActivate(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    const int h = t.controls.buttonHeight;
    const int aw = std::max(activate_.getBestWidthForHeight(h), buttonBusy(activate_) ? 120 : 0);
    int y = area.getY();
    if (f.wide) { // the field and Activate on one row
        serial_.setBounds(area.getX(), y, area.getWidth() - aw - 8, t.controls.fieldHeight);
        activate_.setBounds(area.getRight() - aw, y, aw, h);
        y += h;
    } else { // Activate under the field, at the right
        serial_.setBounds(area.getX(), y, area.getWidth(), t.controls.fieldHeight);
        y += t.controls.fieldHeight + 8;
        activate_.setBounds(area.getRight() - aw, y, aw, h);
        y += h;
    }
    y += 8;
    const int indent = fieldRefused_ ? 20 : 0;
    const int hintH = hint_.heightFor(area.getWidth() - indent);
    hint_.setBounds(area.getX() + indent, y, area.getWidth() - indent, hintH);
    if (fieldRefused_) {
        messageIcon_ = {area.getX(), y + 1, 14, 14};
    }
    y += hintH + f.tabsGap;
    // The "or" line only where it fits: a two-line refusal at the smallest size takes its room.
    const bool orFits = y + 16 + f.tabsGap + h <= area.getBottom();
    or_.setVisible(orOffered_ && !dropping_ && orFits);
    if (or_.isVisible()) {
        const int orW = or_.naturalWidth();
        orLine_ = {area.getX(), y, area.getWidth(), 16};
        or_.setBounds(area.getCentreX() - orW / 2, y, orW, 16);
        y += 16 + f.tabsGap;
    }
    const int bw = buy_.isVisible() ? buy_.getBestWidthForHeight(h) : 0;
    signIn_.setBounds(area.getX(), y, area.getWidth() - (bw > 0 ? bw + 8 : 0), h);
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
        // Measured: a line that wraps takes its rows, and its tick stays by its first.
        const int w = area.getWidth() - 22;
        const int h = includes_.heightFor(w) - 2; // the last row's 2 apart left out
        includes_.setBounds(area.getX() + 22, y, w, h);
        tickTops_ = includes_.paragraphTops(w);
        y += h + f.tabsGap;
    }
    email_.setBounds(area.getX(), y, area.getWidth(), t.controls.fieldHeight);
    y += t.controls.fieldHeight + 8;
    const int h = t.controls.buttonHeight;
    const int tw = trial_.getBestWidthForHeight(h);
    trial_.setBounds(area.getRight() - tw, y, tw, h);
    news_.changeWidthToFitText();
    // As tall as the button beside it: Tab reads the row left to right, from the same top.
    news_.setBounds(area.getX(), y, std::min(news_.getWidth(), area.getWidth() - tw - 8), h);
    return y + h;
}

int ActivationComponent::layOutOffline(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    const int h = t.controls.buttonHeight;
    int y = area.getY();
    const std::pair<ScreenLabel*, juce::TextButton*> steps[] = {{&step1_, &saveRequest_},
                                                                {&step2_, &loadFile_}};
    for (const auto& [words, button] : steps) {
        const int bw = button->getBestWidthForHeight(h);
        const int textX = area.getX() + 32;
        const int textW = area.getWidth() - 32 - 12 - bw;
        const int textH = words->heightFor(textW);
        const int rowH = std::max(h, textH);
        auto& circle = words == &step1_ ? stepOne_ : stepTwo_;
        circle = {area.getX(), y + (rowH - 20) / 2, 20, 20};
        words->setBounds(textX, y + (rowH - textH) / 2, textW, textH);
        button->setBounds(area.getRight() - bw, y + (rowH - h) / 2, bw, h);
        y += rowH + 10;
    }
    y += f.tabsGap - 10;
    const int zoneH = f.wide ? 56 : 48;
    const int message = message_.isVisible() ? f.row + message_.heightFor(area.getWidth()) : 0;
    // The drop zone gives way to a message where both don't fit: the whole window takes a
    // dropped file all the same.
    dropHint_.setVisible(dropOffered_ && !dropping_ && y + zoneH + message <= area.getBottom());
    if (!dropHint_.isVisible()) {
        return y - f.tabsGap + 10;
    }
    dropZone_ = {area.getX(), y, area.getWidth(), zoneH};
    const int words = dropHint_.naturalWidth();
    const int x = area.getCentreX() - (16 + 8 + words) / 2 + 24;
    dropHint_.setBounds(x, y + (zoneH - 16) / 2, words, 16);
    return y + zoneH;
}

} // namespace afterglow::juce_adapter
