/// @file module_icon.cpp
/// The icon formats' parsers, the same on every system, and Linux's: no icon.
#include "afterglow/platform/module_icon.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace afterglow::platform {
namespace {

std::uint32_t bigEndian32(const std::uint8_t* p) {
    return (std::uint32_t{p[0]} << 24U) | (std::uint32_t{p[1]} << 16U) |
           (std::uint32_t{p[2]} << 8U) | std::uint32_t{p[3]};
}

std::uint16_t littleEndian16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8U));
}

/// The width of an .icns image type that holds a PNG, or 0.
int icnsTypeSize(const std::uint8_t* type) {
    struct Kind {
        const char* code;
        int size;
    };
    static const std::array<Kind, 11> kinds{{{"icp4", 16},
                                             {"icp5", 32},
                                             {"icp6", 64},
                                             {"ic07", 128},
                                             {"ic08", 256},
                                             {"ic09", 512},
                                             {"ic10", 1024},
                                             {"ic11", 32},
                                             {"ic12", 64},
                                             {"ic13", 256},
                                             {"ic14", 512}}};
    for (const auto& k : kinds) {
        if (std::memcmp(type, k.code, 4) == 0) {
            return k.size;
        }
    }
    return 0;
}

bool isPng(const std::uint8_t* p, std::size_t n) {
    static const std::uint8_t signature[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    return n >= sizeof signature && std::memcmp(p, signature, sizeof signature) == 0;
}

} // namespace

std::vector<IconImage> icnsImages(const std::uint8_t* data, std::size_t size) {
    std::vector<IconImage> out;
    if (data == nullptr || size < 8 || std::memcmp(data, "icns", 4) != 0) {
        return out;
    }
    const std::size_t end = std::min<std::size_t>(size, bigEndian32(data + 4));
    std::size_t at = 8;
    while (at + 8 <= end) {
        const std::size_t length = bigEndian32(data + at + 4);
        if (length < 8 || length > end - at) {
            break; // a malformed entry: what came before it stands
        }
        const std::uint8_t* body = data + at + 8;
        const std::size_t bodySize = length - 8;
        if (const int px = icnsTypeSize(data + at); px > 0 && isPng(body, bodySize)) {
            out.push_back({px, std::vector<std::uint8_t>(body, body + bodySize)});
        }
        at += length;
    }
    return out;
}

std::vector<IconGroupEntry> iconGroupEntries(const std::uint8_t* data, std::size_t size) {
    constexpr std::size_t header = 6, entry = 14;
    std::vector<IconGroupEntry> out;
    if (data == nullptr || size < header || littleEndian16(data) != 0 ||
        littleEndian16(data + 2) != 1) {
        return out;
    }
    const std::size_t count = littleEndian16(data + 4);
    if (size < header + count * entry) {
        return out;
    }
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t* e = data + header + i * entry;
        const int width = e[0] == 0 ? 256 : e[0]; // a byte: 0 stands for 256
        out.push_back({width, littleEndian16(e + 12)});
    }
    return out;
}

std::string bundleContentsOf(const std::string& binaryPath) {
    const auto macOs = binaryPath.find_last_of('/');
    if (macOs == std::string::npos) {
        return {};
    }
    const std::string folder = binaryPath.substr(0, macOs); // .../Contents/MacOS
    const std::string tail = "/Contents/MacOS";
    if (folder.size() <= tail.size() ||
        folder.compare(folder.size() - tail.size(), tail.size(), tail) != 0) {
        return {};
    }
    return folder.substr(0, folder.size() - std::string("/MacOS").size());
}

#if !defined(__APPLE__)
std::vector<IconImage> bundleIcon(const std::string&) {
    return {};
}
#endif

#if !defined(__APPLE__) && !defined(_WIN32)
std::vector<IconImage> ownModuleIcon() {
    return {}; // Linux plugins carry no icon
}
#endif

} // namespace afterglow::platform
