// ActivationComponent's licence files: saving a request, loading a licence file by chooser or
// by dropping it on the screen. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

void ActivationComponent::chooseRequestFile() {
    chooser_ = std::make_unique<juce::FileChooser>(
        text()(Msg::ChooserSaveRequest),
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
            .getChildFile("afterglow-request.txt"),
        "*.txt");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode |
                              juce::FileBrowserComponent::warnAboutOverwriting,
                          [this](const juce::FileChooser& c) {
                              if (c.getResult() != juce::File()) {
                                  controller_.saveOfflineRequest(c.getResult());
                              }
                          });
}

void ActivationComponent::chooseLicenseFile() {
    chooser_ = std::make_unique<juce::FileChooser>(
        text()(Msg::ChooserLoadFile),
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory), "*.agl");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode |
                              juce::FileBrowserComponent::canSelectFiles,
                          [this](const juce::FileChooser& c) {
                              if (c.getResult().existsAsFile()) {
                                  controller_.importLicenseFile(c.getResult());
                              }
                          });
}

bool ActivationComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    // Not while the sheet asks: a dropped licence would change the state it asks about.
    return !sheet_.isVisible() && files.size() == 1 && files[0].endsWithIgnoreCase(".agl");
}

void ActivationComponent::fileDragEnter(const juce::StringArray&, int, int) {
    dropping_ = true; // JUCE asks isInterestedInFileDrag first: only a licence file gets here
    refresh();
    repaint();
}

void ActivationComponent::fileDragExit(const juce::StringArray&) {
    dropping_ = false;
    refresh();
    repaint();
}

void ActivationComponent::filesDropped(const juce::StringArray& files, int, int) {
    dropping_ = false;
    refresh();
    repaint();
    if (isInterestedInFileDrag(files)) {
        controller_.importLicenseFile(juce::File(files[0]));
    }
}

void ActivationComponent::setFileRevealer(std::function<void(const juce::File&)> reveal) {
    if (!reveal) {
        reveal = [](const juce::File& f) { f.revealToUser(); };
    }
    update_.reveal = std::move(reveal);
}

} // namespace afterglow::juce_adapter
