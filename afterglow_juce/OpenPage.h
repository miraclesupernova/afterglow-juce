/// @file OpenPage.h
/// How the screens open a page in the browser and show a file in its folder. Internal: every
/// link and button that does either goes through these.
#pragma once

namespace afterglow::juce_adapter::detail {

/// Opens an https:, http: or mailto: address in the system's browser or mail program, and
/// nothing else: another scheme could open anything. On Linux without a shell, which
/// juce::URL::launchInDefaultBrowser() would hand the address to (platform/desktop.hpp).
bool openPage(const juce::String& url);

/// Shows file in Finder or Explorer; on Linux opens its folder, also without a shell.
void revealFile(const juce::File& file);

} // namespace afterglow::juce_adapter::detail
