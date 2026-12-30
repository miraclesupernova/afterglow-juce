// ActivationComponent's layout of the bodies past the tabs: signing in, the licence's card and
// its updates, and a problem's callout. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

int ActivationComponent::layOutSignIn(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    // "Waiting for approval" over the code, a spinner before it: centred together.
    const int line = skin_->linePitch(TextRole::Caption);
    const int codeH = skin_->linePitch(TextRole::Code);
    const int pad = f.compact ? 11 : 16;
    codeBox_ = area.withHeight(line + codeH + 2 * pad);
    const int capW = codeCaption_.naturalWidth();
    const int top = codeBox_.getY() + pad;
    codeCaption_.setBounds(codeBox_.getCentreX() - (capW - 21) / 2, top, capW, line);
    code_.setBounds(codeBox_.getX() + 8, top + line, codeBox_.getWidth() - 16, codeH);
    int y = codeBox_.getBottom() + f.section;
    const int textH = signInText_.heightFor(area.getWidth());
    signInText_.setBounds(area.getX(), y, area.getWidth(), textH);
    y += textH + f.section;
    const int h = t.controls.buttonHeight;
    // One row where the words allow it. A wide font gives up the icons first, Copy link's before
    // the page's, and only then takes a second row.
    const int cw = cancelSignIn_.getBestWidthForHeight(h);
    const auto fits = [&] {
        return openPage_.getBestWidthForHeight(h) + 8 + copyLink_.getBestWidthForHeight(h) + 8 +
                   cw <=
               area.getWidth();
    };
    setButtonIcon(openPage_, Icon::External);
    setButtonIcon(copyLink_, Icon::Copy);
    for (auto* b : {&copyLink_, &openPage_}) {
        if (!fits()) {
            setButtonIcon(*b, Icon::Empty);
        }
    }
    const int bottom = buttonRow(area, y, {&openPage_, &copyLink_});
    const bool beside = copyLink_.getRight() + 8 + cw <= area.getRight();
    y = beside ? copyLink_.getY() : bottom + 8;
    cancelSignIn_.setBounds(area.getRight() - cw, y, cw, h);
    return y + h;
}

int ActivationComponent::layOutCard(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    const int padX = f.cardX;
    const int inner = area.getWidth() - 2 * padX;
    int y = area.getY() + f.cardTop;
    const int lineH = cardLine_.heightFor(inner);
    cardLine_.setBounds(area.getX() + padX, y, inner, lineH);
    y += lineH;
    if (cardCaption_.isVisible()) {
        const int capH = cardCaption_.heightFor(inner);
        cardCaption_.setBounds(area.getX() + padX, y + 2, inner, capH);
        y += 2 + capH;
    }
    y = buttonRow(area.reduced(padX, 0), y + (f.compact ? 9 : 12),
                  {&check_, &release_, &borrow_, &deactivate_});
    card_ = area.withBottom(y + f.cardBottom);
    y = card_.getBottom();
    if (linkLead_.isVisible() || buy_.isVisible()) { // the trial's way to a licence
        y += f.section;
        const int h = t.controls.buttonHeight;
        int x = area.getX();
        if (buy_.isVisible()) {
            const int bw = buy_.getBestWidthForHeight(h);
            buy_.setBounds(x, y, bw, h);
            x += bw + (f.compact ? 12 : 16);
        }
        y = layOutLink(area, x, y, h);
    }
    return layOutUpdates(f, area.withTop(y + std::max(f.section, 12)));
}

/// The link to the tabs with its lead words, from x on a row h tall at y; on a line of their
/// own under it where the row is too short for both. Returns the bottom.
int ActivationComponent::layOutLink(juce::Rectangle<int> area, int x, int y, int h) {
    constexpr int apart = 8, target = 32, words = 20; // the link's hit area, taller than its words
    const int line = skin_->linePitch(TextRole::Caption);
    const int lead = linkLead_.naturalWidth();
    const int link = serialLink_.getBestWidthForHeight(target);
    int bottom = y + h;
    if (x > area.getX() && x + lead + apart + link > area.getRight()) {
        x = area.getX();
        y = bottom + target / 4;
        h = words;
        bottom = y + words;
    }
    linkLead_.setBounds(x, y + (h - line) / 2, lead, line);
    serialLink_.setBounds(x + lead + apart, y + (h - target) / 2,
                          std::min(link, area.getRight() - x - lead - apart), target);
    return bottom;
}

int ActivationComponent::layOutUpdates(const ScreenFrame& f, juce::Rectangle<int> area) {
    updatesTitle_.setVisible(updatesHeading_);
    beta_.setVisible(updatesHeading_);
    if (!updatesHeading_) { // none, or no room for the heading: the offer alone
        return update_.isVisible()
                   ? update_.layOutFrom(area, theme().controls.buttonHeight, f.row, 8)
                   : area.getY() - std::max(f.section, 12);
    }
    // "Updates" at the left, the beta box at the right, on one row of words; the box is 32
    // pixels tall to hit, reaching into the gaps above and below.
    int y = area.getY();
    beta_.changeWidthToFitText();
    const int bw = std::min(beta_.getWidth(), area.getWidth() / 2 + 60);
    beta_.setBounds(area.getRight() - bw, y - 6, bw, 32);
    updatesTitle_.setBounds(area.getX(), y, area.getWidth() - bw - 8, 20);
    y += 20;
    if (!update_.isVisible()) {
        return y;
    }
    return update_.layOutFrom(area.withTop(y + f.row), theme().controls.buttonHeight, f.row, 8);
}

int ActivationComponent::layOutProblem(const ScreenFrame& f, juce::Rectangle<int> area) {
    const int pad = f.tight ? 7 : f.compact ? 10 : 13;
    const Theme& t = theme();
    const int inner = area.getWidth() - kNoticeWordsX - kNoticePadX;
    const int x = area.getX() + kNoticeWordsX;
    int y = area.getY() + pad;
    const int textH = calloutText_.heightFor(inner);
    calloutText_.setBounds(x, y, inner, textH);
    y += textH;
    if (calloutCaption_.isVisible()) {
        const int capH = calloutCaption_.heightFor(inner);
        const int gap = f.compact ? 2 : 4;
        calloutCaption_.setBounds(x, y + gap, inner, capH);
        y += gap + capH;
    }
    callout_ = area.withBottom(y + pad);
    y = callout_.getBottom() + (f.tight ? 5 : f.section);
    // The primary leads the row, whichever button it is.
    std::vector<juce::Button*> row{&buy_, &check_, &lease_, &otherSerial_, &deactivate_};
    std::stable_sort(row.begin(), row.end(), [](juce::Button* a, juce::Button* b) {
        return buttonRole(*a) == ButtonRole::Primary && buttonRole(*b) != ButtonRole::Primary;
    });
    int bottom = buttonRow(area, y, row);
    if (serialLink_.isVisible()) { // its lead words go with it, room allowing
        const int lw = serialLink_.getBestWidthForHeight(32);
        // What must fit under the link too: the message, and a download under way.
        int under = messageRoom(f);
        if (f.tight && update_.downloading()) {
            under += std::max(f.section, 12) +
                     update_.layOutFrom(area.withY(0), t.controls.buttonHeight, f.row, 8);
        }
        int end = area.getX(); // where the button row ends
        for (auto* b : row) {
            if (b->isVisible() && b->getY() == y) {
                end = std::max(end, b->getRight());
            }
        }
        const int apart = f.compact ? 12 : 16;
        const bool beside = bottom == y + t.controls.buttonHeight &&
                            end + apart + linkLead_.naturalWidth() + 8 + lw <= area.getRight();
        const bool ownLine = bottom + f.section + 20 + under <= area.getBottom();
        linkLead_.setVisible(beside || ownLine || end + 16 + lw > area.getRight());
        if (beside) {
            bottom = layOutLink(area, end + apart, y, t.controls.buttonHeight);
        } else if (linkLead_.isVisible()) {
            bottom = layOutLink(area, area.getX(), bottom + f.section, 20);
        } else { // no room for a line of its own: the link alone, at the end of the buttons' row
            linkLead_.setBounds({});
            serialLink_.setBounds(end + 16, y + (t.controls.buttonHeight - 32) / 2, lw, 32);
        }
    }
    // Clear of the link above it, whose target reaches past its words as the box's does.
    return layOutUpdates(f, area.withTop(bottom + std::max(f.section, 12)));
}

} // namespace afterglow::juce_adapter
