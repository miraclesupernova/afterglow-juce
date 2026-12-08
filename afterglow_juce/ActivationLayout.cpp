// Where ActivationComponent puts each part. Each button is at least as wide as its words, which
// a translation makes longer. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// A button's width: at least min, and enough for its text.
int widthFor(juce::TextButton& b, int min) {
    return std::max(min, b.getBestWidthForHeight(28));
}

} // namespace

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
        b->setBounds(r.removeFromLeft(widthFor(*b, b == &openPage_ ? 170 : 110)));
        r.removeFromLeft(8);
    }
}

/// "Powered by Afterglow", right-aligned in the foot row: the words before the link, the
/// link, the words after.
void ActivationComponent::layOutBadge(juce::Rectangle<int> foot) {
    const auto width = [](juce::Label& l) {
        return l.getText().isEmpty()
                   ? 0
                   : juce::roundToInt(std::ceil(compat::textWidth(l.getFont(), l.getText())));
    };
    badgeAfter_.setBounds(foot.removeFromRight(width(badgeAfter_)));
    badgeLink_.setBounds(foot.removeFromRight(badgeLink_.textWidth()));
    badgeBefore_.setBounds(foot.removeFromRight(width(badgeBefore_)));
}

void ActivationComponent::resized() {
    auto area = getLocalBounds().reduced(16);
    // A wide window keeps the screens one column, centred, rather than fields a screen long.
    if (area.getWidth() > kMaxColumnWidth) {
        area = area.withSizeKeepingCentre(kMaxColumnWidth, area.getHeight());
    }
    // For support, in every state: at the foot, out of the way of the licence's own actions.
    auto foot = area.removeFromBottom(24);
    diagnostics_.setBounds(
        foot.removeFromLeft(std::max(140, diagnostics_.getBestWidthForHeight(24))));
    layOutBadge(foot);
    area.removeFromBottom(8);
    const auto row = [&area](int h) {
        auto r = area.removeFromTop(h);
        area.removeFromTop(8);
        return r;
    };
    auto top = row(28);
    logoArea_ = {};
    if (branding_.logo) { // left of the headline, at its height, its own shape kept
        const auto shape = branding_.logo->getDrawableBounds();
        const int width = shape.getHeight() > 0.0F
                              ? juce::roundToInt(28.0F * shape.getWidth() / shape.getHeight())
                              : 28;
        logoArea_ = top.removeFromLeft(std::clamp(width, 1, 160)).toFloat();
        top.removeFromLeft(10);
    }
    headline_.setBounds(top);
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
        activate_.setBounds(r.removeFromRight(widthFor(activate_, 110)));
        r.removeFromRight(8);
        serial_.setBounds(r);
        if (trial_.isVisible()) {
            r = row(28);
            trial_.setBounds(r.removeFromRight(widthFor(trial_, 110)));
            r.removeFromRight(8);
            email_.setBounds(r);
            layOutTrialExtras(area);
        }
        r = row(28);
        if (buy_.isVisible()) { // under Activate and Start trial: the other way to a licence
            buy_.setBounds(r.removeFromRight(widthFor(buy_, 110)));
            r.removeFromRight(8);
        }
        signIn_.setBounds(r.removeFromLeft(widthFor(signIn_, 220)));
        if (check_.isVisible()) { // an expired licence: ask the server again
            const int w = widthFor(check_, 130);
            r.removeFromLeft(8);
            if (w > r.getWidth()) { // beside Buy it may not fit: a row of its own then
                r = row(28);
            }
            check_.setBounds(r.removeFromLeft(w));
        }
        r = row(28); // offline: no network on this machine
        saveRequest_.setBounds(r.removeFromLeft(widthFor(saveRequest_, 170)));
        r.removeFromLeft(8);
        loadFile_.setBounds(r.removeFromLeft(widthFor(loadFile_, 170)));
    } else {
        details_.setBounds(row(details_.getText().containsChar('\n') ? 40 : 24));
        if (includes_.isVisible()) { // a trial: what it includes
            includes_.setBounds(row(18 * std::min(4, branding_.trialIncludes.size())));
        }
        auto r = row(28);
        // Buy first in a trial; then the everyday actions; removing the licence last. A button
        // that doesn't fit the row starts the next, rather than being cut short (a narrow
        // window, a translation's longer words).
        bool rowUsed = false;
        for (auto* b : {&buy_, &check_, &release_, &lease_, &borrow_, &deactivate_}) {
            if (b->isVisible()) {
                const int w = widthFor(*b, 130);
                if (rowUsed && w > r.getWidth()) {
                    r = row(28);
                }
                b->setBounds(r.removeFromLeft(w));
                r.removeFromLeft(8);
                rowUsed = true;
            }
        }
        beta_.setSize(beta_.getWidth(), 24); // measured at the height it gets
        beta_.changeWidthToFitText();
        beta_.setBounds(row(24).removeFromLeft(std::max(240, beta_.getWidth())));
        update_.layOut(area);
    }
}

// Under the trial's email: the news box (once an address is typed) and what the trial
// includes. Both showing, the box sits beside the list when the list leaves it room, so a full
// list keeps the rows below theirs; otherwise the box takes a row of its own.
void ActivationComponent::layOutTrialExtras(juce::Rectangle<int>& area) {
    const auto row = [&area](int h) {
        auto r = area.removeFromTop(h);
        area.removeFromTop(8);
        return r;
    };
    int boxWidth = 0;
    if (news_.isVisible()) {
        news_.setSize(news_.getWidth(), 24); // measured at the height it gets
        news_.changeWidthToFitText();
        boxWidth = std::max(240, news_.getWidth());
    }
    if (!includes_.isVisible()) {
        if (boxWidth > 0) {
            news_.setBounds(row(24).removeFromLeft(boxWidth));
        }
        return;
    }
    auto block = row(18 * std::min(4, branding_.trialIncludes.size()));
    int widest = 0;
    for (const auto& line : branding_.trialIncludes) {
        widest = std::max(
            widest, juce::roundToInt(std::ceil(compat::textWidth(includes_.getFont(), line))));
    }
    if (boxWidth > 0 && block.getWidth() - boxWidth - 16 >= widest + 8) {
        news_.setBounds(block.removeFromRight(boxWidth).withHeight(24));
        block.removeFromRight(16);
    } else if (boxWidth > 0) {
        news_.setBounds(row(24).removeFromLeft(boxWidth));
    }
    includes_.setBounds(block);
}

} // namespace afterglow::juce_adapter
