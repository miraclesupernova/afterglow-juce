// The icon parsers on damaged and random input: .icns files and Windows icon groups, each a
// valid one then cut, grown, and with bytes changed at random (a fixed seed, so a failure
// repeats). Whatever the bytes, the parsers return what lies inside them and never read past
// them; built with sanitizers, a stray read fails here.
#include "afterglow/platform/module_icon.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

using afterglow::platform::icnsImages;
using afterglow::platform::iconGroupEntries;

namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr int kRounds = 20'000;

const Bytes kPng = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3, 4};

void putBigEndian(Bytes& out, std::size_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>((v >> static_cast<unsigned>(shift)) & 0xFFU));
    }
}

Bytes validIcns() {
    Bytes body;
    for (const char* type : {"icp4", "ic07", "is32", "ic10", "TOC "}) {
        body.insert(body.end(), type, type + 4);
        putBigEndian(body, kPng.size() + 8);
        body.insert(body.end(), kPng.begin(), kPng.end());
    }
    Bytes out = {'i', 'c', 'n', 's'};
    putBigEndian(out, body.size() + 8);
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

Bytes validGroup() {
    Bytes group = {0, 0, 1, 0, 3, 0};
    for (const int size : {16, 48, 0}) { // 0 stands for 256
        const auto w = static_cast<std::uint8_t>(size);
        const auto id = static_cast<std::uint8_t>(size + 1);
        const Bytes entry = {w, w, 0, 0, 1, 0, 32, 0, 0x10, 0, 0, 0, id, 0};
        group.insert(group.end(), entry.begin(), entry.end());
    }
    return group;
}

/// bytes changed one way or another: cut, grown, a few bytes set at random, or all random.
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
        for (int i = static_cast<int>(at(64)) + 1; i > 0; --i) {
            bytes.push_back(static_cast<std::uint8_t>(byte(rng)));
        }
        break;
    case 2:
    case 3:
        for (int i = static_cast<int>(at(8)) + 1; i > 0 && !bytes.empty(); --i) {
            bytes[at(bytes.size())] = static_cast<std::uint8_t>(byte(rng));
        }
        break;
    default:
        bytes.resize(at(256));
        for (auto& b : bytes) {
            b = static_cast<std::uint8_t>(byte(rng));
        }
    }
    return bytes;
}

/// The data on the heap at exactly its size, so a sanitizer sees a read past its end.
template <typename F> void onHeap(const Bytes& bytes, F&& parse) {
    std::unique_ptr<std::uint8_t[]> copy(new std::uint8_t[bytes.size()]);
    if (!bytes.empty()) {
        std::memcpy(copy.get(), bytes.data(), bytes.size());
    }
    parse(bytes.empty() ? nullptr : copy.get(), bytes.size());
}

} // namespace

TEST_CASE("fuzz: an icns gives only PNG images that lie inside it", "[module_icon][fuzz]") {
    std::mt19937 rng(0x1C05);
    const Bytes seed = validIcns();
    REQUIRE(icnsImages(seed.data(), seed.size()).size() == 3);
    for (int round = 0; round < kRounds; ++round) {
        const Bytes input = mutated(seed, rng);
        onHeap(input, [&](const std::uint8_t* data, std::size_t size) {
            const auto images = icnsImages(data, size);
            std::size_t total = 0;
            for (const auto& image : images) {
                INFO("round " << round);
                REQUIRE(image.size >= 16);
                REQUIRE(image.size <= 1024);
                REQUIRE(image.bytes.size() >= 8);
                REQUIRE(std::memcmp(image.bytes.data(), kPng.data(), 8) == 0);
                total += image.bytes.size() + 8;
            }
            REQUIRE(total <= size);
        });
    }
}

TEST_CASE("fuzz: an icon group gives no more entries than its bytes hold", "[module_icon][fuzz]") {
    std::mt19937 rng(0x6209);
    const Bytes seed = validGroup();
    REQUIRE(iconGroupEntries(seed.data(), seed.size()).size() == 3);
    for (int round = 0; round < kRounds; ++round) {
        const Bytes input = mutated(seed, rng);
        onHeap(input, [&](const std::uint8_t* data, std::size_t size) {
            const auto entries = iconGroupEntries(data, size);
            INFO("round " << round);
            REQUIRE(6 + entries.size() * 14 <= std::max<std::size_t>(size, 6));
            for (const auto& e : entries) {
                REQUIRE(e.size >= 1);
                REQUIRE(e.size <= 256);
                REQUIRE(e.id >= 0);
                REQUIRE(e.id <= 0xFFFF);
            }
        });
    }
}
