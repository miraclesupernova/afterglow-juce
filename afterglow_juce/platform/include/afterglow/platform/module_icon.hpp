/// @file module_icon.hpp
/// The icon built into the binary that holds this code: a plugin's own, as its build put it
/// there (JUCE's ICON_BIG and ICON_SMALL). On macOS the bundle's icon file (Info.plist's
/// CFBundleIconFile, in Contents/Resources); on Windows the module's IDI_ICON1 icon resource;
/// on Linux there is none. Read as bytes: decoding them is the caller's.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace afterglow::platform {

/// One image of an icon: its width in pixels (icons are square) and its encoded bytes, a PNG
/// or a 32-bit Windows DIB (a BITMAPINFOHEADER, then the pixels bottom up, then a mask).
struct IconImage {
    int size = 0;
    std::vector<std::uint8_t> bytes;
};

/// The images of the icon built into the binary holding this code, or none: no icon, not in
/// a bundle, an unreadable file. Never throws; reads the disk or the module's resources each
/// call, so callers keep what it returns.
std::vector<IconImage> ownModuleIcon();

/// The PNG images of an .icns file, each with its size. Other kinds of image (Apple's older
/// formats, JPEG 2000) and anything that isn't an .icns give none.
std::vector<IconImage> icnsImages(const std::uint8_t* data, std::size_t size);

/// One image of a Windows icon group resource (GRPICONDIR): its width and the ID of the
/// RT_ICON resource that holds it.
struct IconGroupEntry {
    int size = 0;
    int id = 0;
};

/// A Windows icon group resource's images. Anything malformed gives none.
std::vector<IconGroupEntry> iconGroupEntries(const std::uint8_t* data, std::size_t size);

/// The bundle's Contents folder for a binary inside one ("X.vst3/Contents/MacOS/X" gives
/// "X.vst3/Contents"); empty for a binary that isn't in a bundle.
std::string bundleContentsOf(const std::string& binaryPath);

/// The icon of the bundle whose Contents folder this is (macOS; none elsewhere).
std::vector<IconImage> bundleIcon(const std::string& contentsDir);

} // namespace afterglow::platform
