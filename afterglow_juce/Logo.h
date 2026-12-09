/// @file Logo.h
/// What the licence window's logo tile shows. The first of these that the plugin has wins:
/// Branding::logo, set in code; the logo its build embedded with CMake's
/// afterglow_juce_licence_logo(); the plugin's own icon (JUCE's ICON_BIG or ICON_SMALL, read
/// from its bundle on macOS or its resources on Windows); a monogram, the first letter of the
/// product's name on the logo colours; a waveform. Used by the window; public for tests.
#pragma once

#include <afterglow/platform/module_icon.hpp>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace afterglow::juce_adapter::detail {

/// Where the logo tile's picture comes from, in the order the window tries them.
enum class LogoSource { branding, build, pluginIcon, monogram, glyph };

/// What the logo tile shows.
struct LogoChoice {
    LogoSource source = LogoSource::glyph;
    std::shared_ptr<const juce::Drawable> drawable; ///< The branding's or the build's logo.
    juce::Image icon;                               ///< The plugin's icon.
    juce::String letter;                            ///< The monogram.
};

/// How many times a window has worked out its logo tile (chosen it, and placed a monogram):
/// once per tile size and branding, never per paint.
inline std::atomic<int> logoTileLayouts{0};

/// The first of the logos that is there. icon is asked only when neither drawable is set, so
/// the plugin's icon is never read for a window that has a logo.
LogoChoice chooseLogo(std::shared_ptr<const juce::Drawable> branding,
                      std::shared_ptr<const juce::Drawable> build,
                      const std::function<juce::Image()>& icon, const juce::String& productName);

/// The monogram for a product's name: its first letter or digit, upper case, with any accents
/// that follow it. Spaces, punctuation, symbols and emoji before it are skipped; empty when
/// the name has none.
juce::String monogramOf(const juce::String& productName);

/// A new copy of the logo afterglow_juce_licence_logo() embedded in this build, or null.
std::shared_ptr<const juce::Drawable> buildLogo();

/// Of an icon's image sizes, the one to draw at px pixels: the smallest at least that large,
/// else the largest. -1 for none.
int iconSizeFor(const std::vector<int>& sizes, int px);

/// An icon image decoded: a whole PNG (each chunk's checksum right), or a 32-bit Windows DIB
/// (one without alpha cut out by its AND mask, else opaque). Invalid for anything else.
juce::Image decodeIconImage(const std::vector<std::uint8_t>& bytes);

/// The image of an icon to draw at px pixels, decoded and scaled down to px (never up): of
/// the size iconSizeFor() picks, else, where none of that size decodes, the next best size
/// that does. Invalid when none does.
juce::Image iconImageFor(const std::vector<platform::IconImage>& images, int px);

/// The plugin's own icon to draw at px pixels (platform::ownModuleIcon(), read once and kept),
/// or an invalid image: no icon, or one that can't be read. Never throws.
juce::Image pluginIcon(int px);

} // namespace afterglow::juce_adapter::detail
