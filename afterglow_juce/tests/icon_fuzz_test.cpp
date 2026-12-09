// The icon image decoder on damaged and random input: 32-bit DIBs with and without their AND
// mask, and PNG images, cut, grown and with bytes changed at random (a fixed seed, so a failure
// repeats). Whatever the bytes, an image comes back square and no larger than an icon's, or
// not at all; built with sanitizers, a stray read fails here.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <random>
#include <vector>

using afterglow::juce_adapter::detail::decodeIconImage;
using afterglow::juce_adapter::detail::iconImageFor;
using afterglow::platform::IconImage;

namespace {

using Bytes = std::vector<std::uint8_t>;

/// A 16-pixel 32-bit DIB as an icon stores it, alpha or none, its mask after the pixels.
Bytes dib(int size, std::uint8_t alpha) {
    Bytes b(40, 0);
    const auto put32 = [&b](std::size_t at, std::uint32_t v) {
        for (std::size_t i = 0; i < 4; ++i) {
            b[at + i] = static_cast<std::uint8_t>((v >> (8U * i)) & 0xFFU);
        }
    };
    put32(0, 40);
    put32(4, static_cast<std::uint32_t>(size));
    put32(8, static_cast<std::uint32_t>(size * 2));
    b[12] = 1;
    b[14] = 32;
    for (int i = 0; i < size * size; ++i) {
        b.insert(b.end(), {0x20, 0x40, 0x80, alpha});
    }
    b.resize(b.size() + static_cast<std::size_t>((size + 31) / 32 * 4 * size), 0x0F);
    return b;
}

Bytes png() {
    juce::Image image(juce::Image::ARGB, 16, 16, true);
    image.clear(image.getBounds(), juce::Colours::orange);
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream(image, out);
    const auto* p = static_cast<const std::uint8_t*>(out.getData());
    return {p, p + out.getDataSize()};
}

/// bytes changed one way or another: cut, grown, header or other bytes set at random.
Bytes mutated(Bytes bytes, std::mt19937& rng) {
    std::uniform_int_distribution<int> kind(0, 4);
    std::uniform_int_distribution<int> byte(0, 255);
    const auto at = [&rng](std::size_t n) {
        return n == 0 ? std::size_t{0} : std::uniform_int_distribution<std::size_t>(0, n - 1)(rng);
    };
    switch (kind(rng)) {
    case 0:
        bytes.resize(at(bytes.size() + 1));
        break;
    case 1:
        bytes.resize(bytes.size() + at(512), static_cast<std::uint8_t>(byte(rng)));
        break;
    case 2: // the header, where the sizes are
        for (int i = static_cast<int>(at(4)) + 1; i > 0 && bytes.size() > 40; --i) {
            bytes[at(40)] = static_cast<std::uint8_t>(byte(rng));
        }
        break;
    case 3:
        for (int i = static_cast<int>(at(16)) + 1; i > 0 && !bytes.empty(); --i) {
            bytes[at(bytes.size())] = static_cast<std::uint8_t>(byte(rng));
        }
        break;
    default:
        bytes.resize(at(128));
        for (auto& b : bytes) {
            b = static_cast<std::uint8_t>(byte(rng));
        }
    }
    bytes.shrink_to_fit(); // its own size on the heap: a sanitizer sees a read past it
    return bytes;
}

void checkImage(const juce::Image& image) {
    if (image.isValid()) {
        REQUIRE(image.getWidth() == image.getHeight());
        REQUIRE(image.getWidth() >= 1);
        REQUIRE(image.getWidth() <= 1024);
    }
}

} // namespace

TEST_CASE("fuzz: an icon image decodes square, or not at all", "[logo][fuzz]") {
    std::mt19937 rng(0xD1B5);
    const std::vector<Bytes> seeds = {dib(16, 0xFF), dib(16, 0), dib(33, 0), png()};
    for (const auto& seed : seeds) {
        REQUIRE(decodeIconImage(seed).isValid());
    }
    for (int round = 0; round < 6'000; ++round) {
        INFO("round " << round);
        const Bytes input = mutated(seeds[static_cast<std::size_t>(round) % seeds.size()], rng);
        checkImage(decodeIconImage(input));
    }
}

TEST_CASE("fuzz: an icon of damaged images gives one that decodes, or none", "[logo][fuzz]") {
    std::mt19937 rng(0x1C0F);
    const Bytes good = dib(16, 0xFF);
    std::uniform_int_distribution<int> sizes(0, 300);
    for (int round = 0; round < 1'000; ++round) {
        INFO("round " << round);
        std::vector<IconImage> images;
        for (int i = round % 4; i >= 0; --i) {
            images.push_back({sizes(rng), mutated(good, rng)});
        }
        const int px = sizes(rng);
        const auto image = iconImageFor(images, px);
        checkImage(image);
        if (image.isValid() && px > 0) {
            REQUIRE(image.getWidth() <= std::max(px, 32)); // scaled down to px, never up
        }
    }
}
