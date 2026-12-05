/// @file CurlCheck.h
/// Stops a Linux build that has no HTTPS. JUCE on Linux reaches https:// URLs only through
/// curl, and juce_add_plugin turns curl off unless the plugin asks for it (NEEDS_CURL TRUE):
/// such a plugin would build, and every request to the Afterglow API would fail. Internal;
/// the module's unity source includes it after JUCE's headers.
#pragma once

#if (defined(JUCE_LINUX) && JUCE_LINUX) || (defined(JUCE_BSD) && JUCE_BSD)
#if !JUCE_USE_CURL
#error                                                                                             \
    "afterglow_juce needs curl on Linux, where JUCE has no HTTPS without it: add NEEDS_CURL TRUE to your juce_add_plugin call (and install libcurl's development package, such as libcurl4-openssl-dev)."
#endif
#endif
