// ActivationComponent's layout of the bodies past the tabs: signing in, the licence's card and
// its updates, and a problem's callout. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

int ActivationComponent::layOutSignIn(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    const int boxH = f.wide ? 104 : 84;
    codeBox_ = area.withHeight(boxH);
    // "Waiting for approval" over the code, a spinner before it: centred together.
    const int capW = codeCaption_.naturalWidth();
    const int block = 16 + 6 + 40;
    const int top = codeBox_.getY() + (boxH - block) / 2;
    codeCaption_.setBounds(codeBox_.getCentreX() - (capW - 18) / 2, top, capW, 16);
    code_.setBounds(codeBox_.getX(), top + 22, codeBox_.getWidth(), 40);
    int y = codeBox_.getBottom() + f.calloutGap - 4;
    const int textH = signInText_.heightFor(area.getWidth());
    signInText_.setBounds(area.getX(), y, area.getWidth(), textH);
    y += textH + f.calloutGap - 4;
    const int h = t.controls.buttonHeight;
    // One row where the words allow it. A wide font gives up the icons first, Copy link's before
    // the page's, and only then takes a second row.
    const int cw = cancelSignIn_.getBestWidthForHeight(h);
    const auto fits = [&] {
        return openPage_.getBestWidthForHeight(h) + 8 + copyLink_.getBestWidthForHeight(h) + 8 +
                   cw <=
               area.getWidth();
    };
    setButtonIcon(openPage_, Icon::external);
    setButtonIcon(copyLink_, Icon::copy);
    for (auto* b : {&copyLink_, &openPage_}) {
        if (!fits()) {
            setButtonIcon(*b, Icon::none);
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
    const int padX = 17, padY = 15; // the padding inside the card's 1-pixel edge
    const int inner = area.getWidth() - 2 * padX;
    int y = area.getY() + padY;
    const int lineH = cardLine_.heightFor(inner);
    cardLine_.setBounds(area.getX() + padX, y, inner, lineH);
    y += lineH;
    if (cardCaption_.isVisible()) {
        const int capH = cardCaption_.heightFor(inner);
        cardCaption_.setBounds(area.getX() + padX, y + 2, inner, capH);
        y += 2 + capH;
    }
    y = buttonRow(area.reduced(padX, 0), y + (f.wide ? 12 : 10),
                  {&check_, &release_, &borrow_, &deactivate_});
    card_ = area.withBottom(y + padY);
    y = card_.getBottom();
    if (linkLead_.isVisible() || buy_.isVisible()) { // the trial's way to a licence
        y += f.tabsGap;
        const int h = t.controls.buttonHeight;
        int x = area.getX();
        if (buy_.isVisible()) {
            const int bw = buy_.getBestWidthForHeight(h);
            buy_.setBounds(x, y, bw, h);
            x += bw + 16;
        }
        const int lead = linkLead_.naturalWidth();
        linkLead_.setBounds(x, y + (h - 16) / 2, lead, 16);
        const int lw = serialLink_.getBestWidthForHeight(32);
        serialLink_.setBounds(x + lead + 6, y + (h - 32) / 2,
                              std::min(lw, area.getRight() - x - lead - 6), 32);
        y += h;
    }
    return layOutUpdates(f, area.withTop(y + f.tabsGap));
}

int ActivationComponent::layOutUpdates(const ScreenFrame& f, juce::Rectangle<int> area) {
    if (!updatesTitle_.isVisible()) {
        return area.getY() - f.tabsGap;
    }
    // "Updates" at the left, the beta box at the right, on one 32-pixel row.
    int y = area.getY();
    beta_.changeWidthToFitText();
    const int bw = std::min(beta_.getWidth(), area.getWidth() / 2 + 60);
    beta_.setBounds(area.getRight() - bw, y, bw, 32);
    updatesTitle_.setBounds(area.getX(), y + 6, area.getWidth() - bw - 8, 20);
    y += 32 + 2;
    if (!update_.isVisible()) {
        return y - 2;
    }
    return update_.layOutFrom(area.withTop(y), theme().controls.buttonHeight, f.wide ? 10 : 8, 8);
}

int ActivationComponent::layOutProblem(const ScreenFrame& f, juce::Rectangle<int> area) {
    const Theme& t = theme();
    // Inside the 1-pixel edge: 14 across, the 16-pixel icon and 10 beside it; 12 down.
    const int inner = area.getWidth() - 2 * 15 - 16 - 10;
    const int x = area.getX() + 15 + 16 + 10;
    int y = area.getY() + 13;
    const int textH = calloutText_.heightFor(inner);
    calloutText_.setBounds(x, y, inner, textH);
    y += textH;
    if (calloutCaption_.isVisible()) {
        const int capH = calloutCaption_.heightFor(inner);
        calloutCaption_.setBounds(x, y + 4, inner, capH);
        y += 4 + capH;
    }
    callout_ = area.withBottom(y + 13);
    y = callout_.getBottom() + f.calloutGap;
    // The primary leads the row, whichever button it is.
    std::vector<juce::Button*> row{&buy_, &check_, &lease_, &otherSerial_, &deactivate_};
    std::stable_sort(row.begin(), row.end(), [](juce::Button* a, juce::Button* b) {
        return buttonRole(*a) == ButtonRole::primary && buttonRole(*b) != ButtonRole::primary;
    });
    int bottom = buttonRow(area, y, row);
    if (serialLink_.isVisible()) { // its lead words go with it, room allowing
        const int lead = linkLead_.naturalWidth();
        const int lw = serialLink_.getBestWidthForHeight(32);
        const int message = message_.isVisible() ? f.row + message_.heightFor(area.getWidth()) : 0;
        int end = area.getX(); // where the button row ends
        for (auto* b : row) {
            if (b->isVisible() && b->getY() == y) {
                end = std::max(end, b->getRight());
            }
        }
        if (bottom + f.calloutGap - 8 + 32 + message > area.getBottom() &&
            end + 16 + lw <= area.getRight()) {
            // No room for a line of its own: the link alone, at the end of the buttons' row.
            linkLead_.setVisible(false);
            linkLead_.setBounds({});
            serialLink_.setBounds(end + 16, y + (t.controls.buttonHeight - 32) / 2, lw, 32);
        } else {
            y = bottom + f.calloutGap - 8; // the link's 32-pixel target reaches 8 above its words
            linkLead_.setVisible(true);
            linkLead_.setBounds(area.getX(), y + 8, lead, 16);
            serialLink_.setBounds(area.getX() + lead + 6, y,
                                  std::min(lw, area.getWidth() - lead - 6), 32);
            bottom = y + 32;
        }
    }
    const int updates = layOutUpdates(f, area.withTop(bottom + f.tabsGap));
    if (updates <= area.getBottom() || !updatesTitle_.isVisible()) {
        return updates;
    }
    // Updates give way where the state's own actions take the room: they can wait for the
    // licence to be back.
    for (auto* c : std::initializer_list<juce::Component*>{&updatesTitle_, &beta_}) {
        c->setVisible(false);
    }
    update_.show(controller_.view(), text(), false);
    return bottom;
}

} // namespace afterglow::juce_adapter
