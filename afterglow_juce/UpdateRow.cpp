// UpdateRow: the update offer and its download. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

const UpdateOffer* shownOffer(const View& v) {
    if (!v.update) {
        return nullptr;
    }
    const UpdateCheck& u = *v.update;
    // A reference into the view, never a copy: the caller keeps the pointer.
    const UpdateOffer* offer = nullptr;
    if (u.kind == UpdateCheck::Kind::Available && u.update) {
        offer = &*u.update;
    } else if (u.kind == UpdateCheck::Kind::NotCovered && u.newest) {
        offer = &*u.newest;
    }
    if (offer == nullptr) {
        return nullptr;
    }
    // A download of it under way or done still shows, so it can be cancelled or found.
    const bool downloading =
        v.download.phase != DownloadView::Phase::Idle && v.download.version == offer->version;
    return offer->version == v.skippedVersion && !downloading ? nullptr : offer;
}

bool fromSellerOnly(const View& v, const UpdateOffer& offer) {
    const DownloadView& d = v.download;
    const bool refused = d.version == offer.version && d.phase == DownloadView::Phase::Failed &&
                         d.failure == kTrialNoDownload;
    return refused || (!offer.installer && v.claims && v.claims->trial);
}

UpdateRow::UpdateRow(juce::Component& parent, LicenseController& controller)
    : controller_(controller) {
    line_.setJustificationType(juce::Justification::centredLeft);
    line_.setMinimumHorizontalScale(1.0F); // wraps to two lines rather than squeezing
    parent.addChildComponent(line_);
    parent.addChildComponent(primary_);
    parent.addChildComponent(secondary_);
    primary_.onClick = [this] { clicked(primaryDoes_); };
    secondary_.onClick = [this] { clicked(secondaryDoes_); };
}

void UpdateRow::clicked(Do what) {
    switch (what) {
    case Do::Download:
        controller_.downloadUpdate();
        break;
    case Do::Cancel:
        controller_.cancelDownload();
        break;
    case Do::OpenPage:
        if (openPage && !page_.empty()) {
            openPage(juce::String(page_));
        }
        break;
    case Do::OpenBuy:
        if (openPage && !buy_.empty()) {
            openPage(juce::String(buy_));
        }
        break;
    case Do::Reveal:
        if (reveal && saved_.existsAsFile()) {
            reveal(saved_);
        }
        break;
    case Do::Skip:
        controller_.skipUpdate();
        break;
    case Do::Nothing:
        break;
    }
}

void UpdateRow::set(const juce::String& words, Do first, const juce::String& firstWords, Do second,
                    const juce::String& secondWords) {
    line_.setText(words, juce::dontSendNotification);
    primary_.setButtonText(firstWords);
    secondary_.setButtonText(secondWords);
    primaryDoes_ = first;
    secondaryDoes_ = second;
}

void UpdateRow::show(const View& v, const ScreenText& t, bool inUse) {
    const DownloadView& d = v.download;
    primaryDoes_ = secondaryDoes_ = Do::Nothing;
    if (d.active()) {
        // Whatever the offer or the licence did since, a download under way can be seen and
        // stopped: a newer offer waits for it, and Cancel is never disabled.
        const juce::String version(d.version);
        set(d.phase == DownloadView::Phase::Asking
                ? t(Msg::UpdateAsking, {{"version", version}})
                : t(Msg::UpdateDownloading,
                    {{"version", version}, {"percent", juce::String(d.percent())}}),
            Do::Cancel, t(Msg::ButtonCancel), Do::Nothing, {});
    } else if (const UpdateOffer* offer = inUse ? shownOffer(v) : nullptr) {
        page_ = v.update->downloadUrl;
        showOffer(v, *offer, t);
    }
    line_.setVisible(primaryDoes_ != Do::Nothing);
    primary_.setVisible(primaryDoes_ != Do::Nothing);
    secondary_.setVisible(secondaryDoes_ != Do::Nothing);
    primary_.setEnabled(primaryDoes_ == Do::Cancel || !v.busy);
    secondary_.setEnabled(!v.busy);
}

void UpdateRow::showOffer(const View& v, const UpdateOffer& offer, const ScreenText& t) {
    const juce::String version(offer.version);
    const DownloadView& d = v.download;
    const bool ours = d.version == offer.version && v.update->kind == UpdateCheck::Kind::Available;
    const juce::String download = t(Msg::UpdateDownload, {{"version", version}});
    const juce::String skip = t(Msg::UpdateSkip);
    if (v.update->kind == UpdateCheck::Kind::NotCovered) {
        set(t(Msg::UpdateNotCovered, {{"version", version}}), Do::OpenPage,
            t(Msg::UpdateSeeUpgrade), Do::Skip, skip);
    } else if (ours && d.phase == DownloadView::Phase::Saved) {
        saved_ = d.file;
        set(t(Msg::UpdateSaved, {{"version", version},
                                 {"folder", d.file.getParentDirectory().getFileName()},
                                 {"file", d.file.getFileName()}}),
            Do::Reveal, t(Msg::UpdateShowFile), Do::Nothing, {});
    } else if (fromSellerOnly(v, offer)) {
        // A trial gets no installer, and the portal has nothing for it: the seller's page
        // when the build names one, else the words alone.
        buy_ = v.buyLink();
        const juce::String words = t(Msg::UpdateFromSeller, {{"version", version}});
        if (buy_.empty()) {
            set(words, Do::Skip, skip, Do::Nothing, {});
        } else {
            set(words, Do::OpenBuy, t(Msg::UpdateBuy), Do::Skip, skip);
        }
    } else if (ours && d.phase == DownloadView::Phase::Failed) {
        const bool unsaved = d.failure == UpdateDownload::kNotSaved;
        set(unsaved
                ? t(Msg::UpdateNotSaved, {{"version", version}, {"folder", d.folder.getFileName()}})
                : t(Msg::UpdateFailed, {{"version", version}}),
            unsaved ? Do::OpenPage : Do::Download, unsaved ? t(Msg::UpdateDownloadPage) : download,
            unsaved ? Do::Skip : Do::OpenPage, unsaved ? skip : t(Msg::UpdateDownloadPage));
    } else {
        // No installer for this computer: the download page, where the customer signs in.
        set(t(Msg::UpdateAvailable, {{"version", version}}),
            offer.installer ? Do::Download : Do::OpenPage, download, Do::Skip, skip);
    }
}

void UpdateRow::layOut(juce::Rectangle<int>& area) {
    if (!isVisible()) {
        return;
    }
    const auto width = [](juce::TextButton& b) {
        return b.isVisible() ? std::max(110, b.getBestWidthForHeight(28)) : 0;
    };
    const int buttons = width(primary_) + width(secondary_) + (secondary_.isVisible() ? 8 : 0);
    const int text =
        juce::roundToInt(std::ceil(compat::textWidth(line_.getFont(), line_.getText()))) +
        line_.getBorderSize().getLeftAndRight();
    if (text + 8 + buttons > area.getWidth()) {
        // The words on lines of their own (a long file name takes three), the buttons under.
        const int lines =
            std::clamp((text + area.getWidth() - 1) / std::max(1, area.getWidth()), 1, 3);
        line_.setBounds(area.removeFromTop(lines == 1 ? 24 : 18 * lines + 4));
        area.removeFromTop(8);
        auto r = area.removeFromTop(28);
        area.removeFromTop(8);
        primary_.setBounds(r.removeFromLeft(width(primary_)));
        r.removeFromLeft(8);
        secondary_.setBounds(r.removeFromLeft(width(secondary_)));
        return;
    }
    auto r = area.removeFromTop(28);
    area.removeFromTop(8);
    secondary_.setBounds(r.removeFromRight(width(secondary_)));
    if (secondary_.isVisible()) {
        r.removeFromRight(8);
    }
    primary_.setBounds(r.removeFromRight(width(primary_)));
    r.removeFromRight(8);
    line_.setBounds(r);
}

} // namespace afterglow::juce_adapter
