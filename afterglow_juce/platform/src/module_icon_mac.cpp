/// @file module_icon_mac.cpp
/// macOS: the icon file of the bundle the code is in (a plugin's .component, .vst3,
/// .aaxplugin or .clap; an app), named by its Info.plist.
#include "afterglow/platform/module_icon.hpp"

#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <fstream>

namespace afterglow::platform {
namespace {

/// Larger than any icon file a build writes (a full .icns is a few megabytes).
constexpr std::streamoff kMaxIconFileBytes = 16 * 1024 * 1024;

/// Any byte in this binary: dladdr names the image that holds it.
const char kModuleAnchor = 0;

/// The bundle's CFBundleIconFile, or empty.
std::string iconFileName(const std::string& contentsDir) {
    const std::string bundleDir = contentsDir.substr(0, contentsDir.size() - 9); // "/Contents"
    const CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(bundleDir.c_str()),
        static_cast<CFIndex>(bundleDir.size()), true);
    if (url == nullptr) {
        return {};
    }
    const CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, url);
    CFRelease(url);
    if (bundle == nullptr) {
        return {};
    }
    std::string name;
    const CFTypeRef value = CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("CFBundleIconFile"));
    char buf[512] = {};
    if (value != nullptr && CFGetTypeID(value) == CFStringGetTypeID() &&
        CFStringGetCString(static_cast<CFStringRef>(value), buf, sizeof buf,
                           kCFStringEncodingUTF8)) {
        name = buf;
    }
    CFRelease(bundle);
    return name;
}

} // namespace

std::vector<IconImage> bundleIcon(const std::string& contentsDir) {
    try {
        const std::string tail = "/Contents";
        if (contentsDir.size() <= tail.size() ||
            contentsDir.compare(contentsDir.size() - tail.size(), tail.size(), tail) != 0) {
            return {};
        }
        std::string name = iconFileName(contentsDir);
        // clap.icns is the CLAP wrapper's stock icon, the CLAP logo, in every CLAP bundle
        // whatever the plugin's own: not the plugin's.
        if (name.empty() || name.find('/') != std::string::npos || name == "clap.icns") {
            return {}; // no icon, a name that would leave Resources, or the CLAP logo
        }
        if (name.find('.') == std::string::npos) {
            name += ".icns"; // the key may leave out the extension
        }
        std::ifstream in(contentsDir + "/Resources/" + name, std::ios::binary | std::ios::ate);
        if (!in || in.tellg() <= 0 || in.tellg() > kMaxIconFileBytes) {
            return {};
        }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(in.tellg()));
        in.seekg(0);
        if (!in.read(reinterpret_cast<char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()))) {
            return {};
        }
        return icnsImages(bytes.data(), bytes.size());
    } catch (...) {
        return {}; // out of memory, say: no icon, never a failure
    }
}

std::vector<IconImage> ownModuleIcon() {
    Dl_info info{};
    if (dladdr(&kModuleAnchor, &info) == 0 || info.dli_fname == nullptr) {
        return {};
    }
    try {
        return bundleIcon(bundleContentsOf(info.dli_fname));
    } catch (...) {
        return {};
    }
}

} // namespace afterglow::platform
