// OpenPage: pages and folders opened with the system's own programs. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

bool openPage(const juce::String& url) {
    if (!url.startsWithIgnoreCase("https://") && !url.startsWithIgnoreCase("http://") &&
        !url.startsWithIgnoreCase("mailto:")) {
        return false;
    }
#if JUCE_LINUX || JUCE_BSD
    return platform::openWithDesktop(url.toStdString());
#else
    return juce::URL(url).launchInDefaultBrowser();
#endif
}

void revealFile(const juce::File& file) {
#if JUCE_LINUX || JUCE_BSD
    const juce::File folder = file.isDirectory() ? file : file.getParentDirectory();
    if (folder.isDirectory()) {
        platform::openWithDesktop(folder.getFullPathName().toStdString());
    }
#else
    file.revealToUser();
#endif
}

} // namespace afterglow::juce_adapter::detail
