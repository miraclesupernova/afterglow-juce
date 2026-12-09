// The logo tile's choice (Logo.h): the precedence, the monogram's letter, the build's embedded
// logo and the plugin's icon, decoded. Included by afterglow_juce.cpp.

#include <array>
#include <cstring>
#include <mutex>
#include <optional>

#if AFTERGLOW_JUCE_LICENCE_LOGO
// Written by afterglow_juce_licence_logo() into the plugin's own target.
namespace afterglow::juce_adapter::licence_logo {
extern const unsigned char data[];
extern const std::size_t size;
} // namespace afterglow::juce_adapter::licence_logo
#endif

namespace afterglow::juce_adapter::detail {
namespace logo_detail {
namespace {

bool isCombiningMark(juce::juce_wchar c) {
    return (c >= 0x0300 && c <= 0x036F) || (c >= 0x1AB0 && c <= 0x1AFF) ||
           (c >= 0x1DC0 && c <= 0x1DFF) || (c >= 0x20D0 && c <= 0x20FF) ||
           (c >= 0xFE20 && c <= 0xFE2F);
}

/// Whether c can stand for the name: a letter or digit of any script. Outside ASCII, the
/// blocks of punctuation, symbols, marks, emoji and private use are left out.
bool isMonogramLetter(juce::juce_wchar c) {
    if (c < 0x80) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    }
    if (c < 0xC0 || c == 0xD7 || c == 0xF7 || isCombiningMark(c)) {
        return false; // Latin-1's signs and punctuation, times and divide
    }
    const bool symbol = (c >= 0x2000 && c <= 0x2BFF) || // punctuation, arrows, dingbats
                        (c >= 0x3000 && c <= 0x303F) || // CJK punctuation
                        (c >= 0xD800 && c <= 0xF8FF) || // surrogates, private use
                        (c >= 0xFE00 && c <= 0xFE0F) || // variation selectors
                        (c >= 0xFF00 && c <= 0xFF0F) || // full-width punctuation
                        c >= 0x1F000;                   // emoji and pictographs
    return !symbol;
}

/// c in upper case. The C library's towupper, which JUCE uses, knows only ASCII in a
/// plugin's usual "C" locale, so Latin, Greek and Cyrillic are mapped here too.
juce::juce_wchar upperOf(juce::juce_wchar c) {
    if (const auto up = juce::CharacterFunctions::toUpperCase(c); up != c) {
        return up;
    }
    const bool oddUpper = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3CB && c != 0x3C2) ||
        (c >= 0x430 && c <= 0x44F)) {
        return c - 0x20;
    }
    if (c == 0xFF) {
        return 0x178;
    }
    if (c == 0x3C2) {
        return 0x3A3; // final sigma
    }
    if (c >= 0x450 && c <= 0x45F) {
        return c - 0x50;
    }
    if (c >= 0x100 && c <= 0x17F && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F &&
        (c % 2 == 1) != oddUpper) {
        return c - 1; // Latin Extended-A: each lower case after its capital
    }
    return c;
}

/// A 32-bit DIB as an icon stores it: the header, then BGRA rows bottom up (its height counts
/// the mask too), then the AND mask, one bit a pixel in rows of whole 32-bit words. An icon
/// made before alpha has every alpha byte zero: the mask then says which pixels show (a 0 bit),
/// and without one the whole image does.
juce::Image decodeDib(const std::vector<std::uint8_t>& b) {
    const auto at32 = [&b](std::size_t i) {
        return static_cast<std::int32_t>(static_cast<std::uint32_t>(b[i]) |
                                         (static_cast<std::uint32_t>(b[i + 1]) << 8U) |
                                         (static_cast<std::uint32_t>(b[i + 2]) << 16U) |
                                         (static_cast<std::uint32_t>(b[i + 3]) << 24U));
    };
    if (b.size() < 40 || at32(0) < 40) {
        return {};
    }
    const std::size_t header = static_cast<std::size_t>(at32(0));
    const int w = at32(4), h = at32(8) / 2;
    const int bits = b[14] | (b[15] << 8);
    if (w <= 0 || w > 1024 || h != w || bits != 32 || at32(16) != 0 ||
        b.size() < header + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4U) {
        return {};
    }
    const auto side = static_cast<std::size_t>(w);
    const std::size_t pixels = header + side * side * 4U;
    bool hasAlpha = false;
    for (std::size_t i = header + 3; i < pixels && !hasAlpha; i += 4) {
        hasAlpha = b[i] != 0;
    }
    const std::size_t maskRow = (side + 31U) / 32U * 4U;
    const bool hasMask = !hasAlpha && b.size() >= pixels + maskRow * side;
    juce::Image image(juce::Image::ARGB, w, h, true);
    for (int y = 0; y < h; ++y) {
        const auto stored = static_cast<std::size_t>(h - 1 - y); // rows are bottom up
        const std::size_t row = header + stored * side * 4U;
        for (int x = 0; x < w; ++x) {
            const auto column = static_cast<std::size_t>(x);
            const std::uint8_t* p = b.data() + row + column * 4U;
            std::uint8_t alpha = p[3];
            if (!hasAlpha) {
                const std::uint8_t mask = hasMask ? b[pixels + stored * maskRow + column / 8U] : 0;
                alpha = ((mask >> (7U - column % 8U)) & 1U) != 0 ? 0 : 0xFF;
            }
            image.setPixelAt(x, y, juce::Colour(p[2], p[1], p[0], alpha));
        }
    }
    return image;
}

/// PNG's CRC-32 of n bytes.
std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1U) != 0 ? 0xEDB88320U ^ (c >> 1U) : c >> 1U;
            }
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < n; ++i) {
        c = table[(c ^ p[i]) & 0xFFU] ^ (c >> 8U);
    }
    return c ^ 0xFFFFFFFFU;
}

/// Whether b is a whole PNG: its chunks inside it, each with its checksum, from IHDR to IEND.
/// JUCE's decoder leaks memory on a damaged one (libpng's error jumps past its destructors),
/// so a damaged icon never reaches it.
bool wholePng(const std::vector<std::uint8_t>& b) {
    const auto be32 = [&b](std::size_t i) {
        return (std::uint32_t{b[i]} << 24U) | (std::uint32_t{b[i + 1]} << 16U) |
               (std::uint32_t{b[i + 2]} << 8U) | std::uint32_t{b[i + 3]};
    };
    static const std::uint8_t signature[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (b.size() < 8 || std::memcmp(b.data(), signature, 8) != 0) {
        return false;
    }
    for (std::size_t at = 8; at + 12 <= b.size();) {
        const std::size_t length = be32(at);
        if (length > b.size() - at - 12) {
            return false;
        }
        const std::uint8_t* type = b.data() + at + 4;
        if ((at == 8 && std::memcmp(type, "IHDR", 4) != 0) ||
            crc32(type, length + 4) != be32(at + 8 + length)) {
            return false;
        }
        if (std::memcmp(type, "IEND", 4) == 0) {
            return true;
        }
        at += length + 12;
    }
    return false;
}

} // namespace
} // namespace logo_detail

LogoChoice chooseLogo(std::shared_ptr<const juce::Drawable> branding,
                      std::shared_ptr<const juce::Drawable> build,
                      const std::function<juce::Image()>& icon, const juce::String& productName) {
    LogoChoice c;
    if (branding != nullptr) {
        c.source = LogoSource::branding, c.drawable = std::move(branding);
    } else if (build != nullptr) {
        c.source = LogoSource::build, c.drawable = std::move(build);
    } else if (auto image = icon ? icon() : juce::Image(); image.isValid()) {
        c.source = LogoSource::pluginIcon, c.icon = std::move(image);
    } else if (auto letter = monogramOf(productName); letter.isNotEmpty()) {
        c.source = LogoSource::monogram, c.letter = std::move(letter);
    }
    return c;
}

juce::String monogramOf(const juce::String& productName) {
    auto p = productName.getCharPointer();
    while (!p.isEmpty() && !logo_detail::isMonogramLetter(*p)) {
        ++p;
    }
    if (p.isEmpty()) {
        return {};
    }
    juce::String out = juce::String::charToString(logo_detail::upperOf(*p));
    for (++p; !p.isEmpty() && logo_detail::isCombiningMark(*p); ++p) {
        out += juce::String::charToString(*p); // é written as e and its accent stays whole
    }
    return out;
}

std::shared_ptr<const juce::Drawable> buildLogo() {
#if AFTERGLOW_JUCE_LICENCE_LOGO
    return std::shared_ptr<const juce::Drawable>(
        juce::Drawable::createFromImageData(licence_logo::data, licence_logo::size));
#else
    return nullptr;
#endif
}

int iconSizeFor(const std::vector<int>& sizes, int px) {
    int best = -1;
    for (const int s : sizes) {
        const bool bigEnough = s >= px, bestBigEnough = best >= px;
        if (best < 0 || (bigEnough && (!bestBigEnough || s < best)) ||
            (!bigEnough && !bestBigEnough && s > best)) {
            best = s;
        }
    }
    return best;
}

juce::Image decodeIconImage(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P') {
        return logo_detail::wholePng(bytes)
                   ? juce::PNGImageFormat::loadFrom(bytes.data(), bytes.size())
                   : juce::Image();
    }
    return logo_detail::decodeDib(bytes);
}

juce::Image iconImageFor(const std::vector<platform::IconImage>& images, int px) {
    std::vector<int> sizes;
    for (const auto& i : images) {
        sizes.push_back(i.size);
    }
    // The best size first, then the next best, and so on: an image that won't decode (a format
    // this doesn't read, a damaged one) gives way to one of another size.
    juce::Image image;
    while (!image.isValid() && !sizes.empty()) {
        const int size = iconSizeFor(sizes, px);
        sizes.erase(std::remove(sizes.begin(), sizes.end(), size), sizes.end());
        for (const auto& i : images) { // the first of that size that decodes
            if (i.size == size && !image.isValid()) {
                image = decodeIconImage(i.bytes);
            }
        }
    }
    if (!image.isValid()) {
        return {};
    }
    // Halved until under twice the size, then scaled to it: one step from an icon's 512 or
    // 1024 pixels down to 44 would skip most of them and shimmer.
    while (image.getWidth() >= 2 * px && px > 0) {
        image = image.rescaled(image.getWidth() / 2, image.getHeight() / 2,
                               juce::Graphics::highResamplingQuality);
    }
    return image.getWidth() > px && px > 0
               ? image.rescaled(px, px, juce::Graphics::highResamplingQuality)
               : image;
}

juce::Image pluginIcon(int px) {
    try {
        // Plain bytes, kept for the process: a JUCE object in a static would outlive JUCE.
        static std::mutex lock;
        static std::optional<std::vector<platform::IconImage>> images;
        const std::lock_guard<std::mutex> hold(lock);
        if (!images) {
            images = platform::ownModuleIcon();
        }
        return iconImageFor(*images, px);
    } catch (...) {
        return {}; // the monogram, then
    }
}

} // namespace afterglow::juce_adapter::detail
