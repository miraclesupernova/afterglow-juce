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

namespace detail {

Meter::Meter() {
    setInterceptsMouseClicks(false, false);
    setAccessible(false);
}

void Meter::setPercent(int percent) {
    percent = std::clamp(percent, 0, 100);
    if (percent != percent_) {
        percent_ = percent;
        repaint();
    }
}

void Meter::paint(juce::Graphics& g) {
    const Theme& t = themeOf(*this);
    const auto track = getLocalBounds().toFloat();
    juce::Path clip;
    clip.addRoundedRectangle(track, t.radii.meter);
    g.reduceClipRegion(clip);
    g.setColour(t.sunken);
    g.fillRect(track);
    const auto done = track.withWidth(track.getWidth() * static_cast<float>(percent_) / 100.0F);
    g.setGradientFill(
        juce::ColourGradient::horizontal(t.accentPress, track.getX(), t.accentHover,
                                         std::max(track.getX() + 1.0F, done.getRight())));
    g.fillRoundedRectangle(done, t.radii.meter);
}

} // namespace detail

UpdateRow::UpdateRow(juce::Component& parent, LicenseController& controller)
    : controller_(controller) {
    parent.addChildComponent(line_);
    parent.addChildComponent(meter_);
    parent.addChildComponent(primary_);
    parent.addChildComponent(secondary_);
    primary_.onClick = [this] { clicked(primaryDoes_); };
    secondary_.onClick = [this] { clicked(secondaryDoes_); };
    setButtonRole(secondary_, ButtonRole::Secondary);
    for (auto* b : {&primary_, &secondary_}) {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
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
        if (!saved_.existsAsFile()) {
            gone_ = saved_;
            if (changed) {
                changed();
            }
        } else if (reveal) {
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
    line_.setWords(words);
    primary_.setButtonText(firstWords);
    secondary_.setButtonText(secondWords);
    primaryDoes_ = first;
    secondaryDoes_ = second;
}

void UpdateRow::show(const View& v, const ScreenText& t, bool inUse, bool primary) {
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
    setShown(true);
    meter_.setPercent(d.phase == DownloadView::Phase::Asking ? 0 : d.percent());
    primary_.setEnabled(primaryDoes_ == Do::Cancel || !v.busy);
    // Download (or its retry) is the primary when nothing else is; the rest stay secondary.
    const bool lead = primary && (primaryDoes_ == Do::Download || primaryDoes_ == Do::OpenPage);
    setButtonRole(primary_, lead ? ButtonRole::Primary : ButtonRole::Secondary);
    setButtonIcon(primary_, primaryDoes_ == Do::Download   ? Icon::Download
                            : primaryDoes_ == Do::OpenPage ? Icon::External
                            : primaryDoes_ == Do::OpenBuy  ? Icon::Bag
                                                           : Icon::Empty);
    secondary_.setEnabled(!v.busy);
}

void UpdateRow::setShown(bool shown) {
    line_.setVisible(shown && primaryDoes_ != Do::Nothing);
    meter_.setVisible(shown && downloading());
    primary_.setVisible(shown && primaryDoes_ != Do::Nothing);
    secondary_.setVisible(shown && secondaryDoes_ != Do::Nothing);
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
        const juce::String folder = d.file.getParentDirectory().getFileName();
        // Looked for again: a new download may have the same name, and finish between two
        // refreshes.
        if (d.file == gone_ && !gone_.existsAsFile()) {
            set(t(Msg::UpdateGone, {{"version", version}, {"folder", folder}}),
                offer.installer ? Do::Download : Do::OpenPage, download, Do::Skip, skip);
        } else {
            set(t(Msg::UpdateSaved,
                  {{"version", version}, {"folder", folder}, {"file", d.file.getFileName()}}),
                Do::Reveal, t(Msg::UpdateShowFile), Do::Nothing, {});
        }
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
    if (isVisible()) {
        constexpr int gap = 8;
        area.setTop(std::min(area.getBottom(), layOutFrom(area, 28, gap, gap) + gap));
    }
}

int UpdateRow::layOutFrom(juce::Rectangle<int> area, int rowHeight, int gap, int across) {
    if (!isVisible()) {
        return area.getY();
    }
    if (meter_.isVisible()) { // the words over the bar, Cancel beside them
        constexpr int bar = 8, apart = 18;
        const int width = primary_.getBestWidthForHeight(rowHeight);
        auto left = area.withTrimmedRight(width + apart);
        const int words = line_.heightFor(left.getWidth());
        const int height = std::max(rowHeight, words + bar + bar);
        primary_.setBounds(area.getRight() - width, area.getY() + (height - rowHeight) / 2, width,
                           rowHeight);
        left = left.withHeight(height).withSizeKeepingCentre(left.getWidth(), words + bar + bar);
        line_.setBounds(left.removeFromTop(words));
        meter_.setBounds(left.removeFromBottom(bar));
        return area.getY() + height;
    }
    area.setHeight(1 << 20); // all it needs, so its caller can tell when that is too much
    line_.setBounds(area.removeFromTop(line_.heightFor(area.getWidth())));
    area.removeFromTop(gap);
    auto r = area.removeFromTop(rowHeight);
    bool placed = false; // a button is on the row: the next needs room beside it
    for (auto* b : {&primary_, &secondary_}) {
        if (!b->isVisible()) {
            continue;
        }
        const int width = b->getBestWidthForHeight(rowHeight);
        if (placed && width > r.getWidth()) {
            area.removeFromTop(gap);
            r = area.removeFromTop(rowHeight);
        }
        b->setBounds(r.removeFromLeft(std::min(r.getWidth(), width)));
        r.removeFromLeft(across);
        placed = true;
    }
    return r.getBottom();
}

} // namespace afterglow::juce_adapter
