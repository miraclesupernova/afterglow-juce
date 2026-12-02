/// @file device_details.hpp
/// What the plugin says about the computer it runs on: sent online on activation
/// and validation, and written into an offline device request (offline_file.hpp).
#pragma once

#include <string>

namespace afterglow {

/// What the plugin says about the computer it runs on, so its owner and the
/// merchant recognise it in the portal and the console: "Studio Mac · macOS 15.2 · VST3 in
/// Ableton Live 12 · v2.4.1". Every field is optional and only shown to people; nothing is
/// decided from it. Sent on activation and validation when any field is set.
struct DeviceDetails {
    std::string name;          ///< The computer's name, as its owner set it.
    std::string os;            ///< "macOS 15.2".
    std::string host;          ///< The host application: "Ableton Live 12".
    std::string format;        ///< "VST3", "AU", "AAX", "CLAP", "Standalone".
    std::string pluginVersion; ///< "2.4.1".

    /// Whether nothing is set (then nothing is sent).
    bool empty() const noexcept {
        return name.empty() && os.empty() && host.empty() && format.empty() &&
               pluginVersion.empty();
    }
};

} // namespace afterglow
