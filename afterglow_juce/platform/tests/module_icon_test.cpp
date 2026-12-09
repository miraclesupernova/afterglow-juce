// The plugin's own icon: the .icns and icon group parsers, finding the bundle from the binary,
// and reading a bundle's icon; anything missing or malformed gives no icon, never a failure.
#include "afterglow/platform/module_icon.hpp"
#include "temp_dir.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using afterglow::platform::bundleContentsOf;
using afterglow::platform::bundleIcon;
using afterglow::platform::icnsImages;
using afterglow::platform::iconGroupEntries;
using afterglow::platform::ownModuleIcon;

namespace {

using Bytes = std::vector<std::uint8_t>;

const Bytes kPng = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3};

void putBigEndian(Bytes& out, std::size_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>((v >> static_cast<unsigned>(shift)) & 0xFFU));
    }
}

/// An .icns file of these entries, each a type and its bytes.
Bytes icns(const std::vector<std::pair<std::string, Bytes>>& entries) {
    Bytes body;
    for (const auto& [type, bytes] : entries) {
        body.insert(body.end(), type.begin(), type.end());
        putBigEndian(body, bytes.size() + 8);
        body.insert(body.end(), bytes.begin(), bytes.end());
    }
    Bytes out = {'i', 'c', 'n', 's'};
    putBigEndian(out, body.size() + 8);
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

} // namespace

TEST_CASE("an icns gives its PNG images with their sizes", "[module_icon]") {
    const Bytes argb = {'A', 'R', 'G', 'B'};
    const Bytes file = icns({{"icp4", kPng},
                             {"ic07", kPng},
                             {"is32", argb},
                             {"ic08", argb},
                             {"ic10", kPng},
                             {"TOC ", argb}});
    const auto images = icnsImages(file.data(), file.size());
    REQUIRE(images.size() == 3); // the 32-bit RGB, non-PNG and table of contents entries skipped
    CHECK(images[0].size == 16);
    CHECK(images[1].size == 128);
    CHECK(images[2].size == 1024);
    CHECK(images[2].bytes == kPng);
}

TEST_CASE("a malformed icns gives what came before the fault, or nothing", "[module_icon]") {
    CHECK(icnsImages(nullptr, 0).empty());
    const Bytes notIcns = {'i', 'c', 'n', 'x', 0, 0, 0, 8};
    CHECK(icnsImages(notIcns.data(), notIcns.size()).empty());
    Bytes file = icns({{"icp5", kPng}, {"ic07", kPng}});
    file[8 + 8 + kPng.size() + 7] = 0xFF; // the second entry claims more than the file holds
    const auto images = icnsImages(file.data(), file.size());
    REQUIRE(images.size() == 1);
    CHECK(images[0].size == 32);
    file.resize(12); // cut inside the first entry's header
    CHECK(icnsImages(file.data(), file.size()).empty());
}

TEST_CASE("an icon group gives each image's size and resource ID", "[module_icon]") {
    Bytes group = {0, 0, 1, 0, 3, 0};
    for (const int w : {16, 48, 0}) { // 0 stands for 256
        const auto width = static_cast<std::uint8_t>(w);
        const std::uint8_t id = static_cast<std::uint8_t>(w + 1);
        const Bytes entry = {width, width, 0, 0, 1, 0, 32, 0, 0x10, 0, 0, 0, id, 0};
        group.insert(group.end(), entry.begin(), entry.end());
    }
    const auto entries = iconGroupEntries(group.data(), group.size());
    REQUIRE(entries.size() == 3);
    CHECK(entries[0].size == 16);
    CHECK(entries[0].id == 17);
    CHECK(entries[2].size == 256);
    CHECK(entries[2].id == 1);
    group.pop_back(); // the last entry cut short: the directory is not trusted
    CHECK(iconGroupEntries(group.data(), group.size()).empty());
    const Bytes cursor = {0, 0, 2, 0, 0, 0};
    CHECK(iconGroupEntries(cursor.data(), cursor.size()).empty());
}

TEST_CASE("a binary in a bundle names its Contents folder", "[module_icon]") {
    CHECK(bundleContentsOf("/Library/Audio/Plug-Ins/VST3/Kestrel.vst3/Contents/MacOS/Kestrel") ==
          "/Library/Audio/Plug-Ins/VST3/Kestrel.vst3/Contents");
    CHECK(bundleContentsOf("/usr/local/bin/afterglow_platform_tests").empty());
    CHECK(bundleContentsOf("/Contents/MacOS/x").empty()); // no bundle folder over Contents
    CHECK(bundleContentsOf("Kestrel").empty());
    CHECK(bundleContentsOf("").empty());
}

TEST_CASE("the test binary has no icon of its own", "[module_icon]") {
    CHECK(ownModuleIcon().empty()); // not in a bundle, no resource: none, and no failure
}

#if defined(__APPLE__)
namespace {

void write(const std::string& path, const Bytes& bytes) {
    std::ofstream out(fsPath(path), std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

/// A bundle in dir whose Info.plist names iconFile (none when empty).
std::string makeBundle(const std::string& dir, const std::string& iconFile) {
    const std::string contents = dir + "/Kestrel.vst3/Contents";
    std::filesystem::create_directories(fsPath(contents + "/Resources"));
    std::filesystem::create_directories(fsPath(contents + "/MacOS"));
    std::string plist = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
                        "<key>CFBundleIdentifier</key><string>audio.afterglow.test.k" +
                        std::to_string(std::hash<std::string>{}(dir)) + "</string>";
    if (!iconFile.empty()) {
        plist += "<key>CFBundleIconFile</key><string>" + iconFile + "</string>";
    }
    plist += "</dict></plist>\n";
    write(contents + "/Info.plist", Bytes(plist.begin(), plist.end()));
    return contents;
}

} // namespace

TEST_CASE("a bundle's icon is the file its Info.plist names", "[module_icon]") {
    TempDir dir;
    const std::string contents = makeBundle(dir.path(), "AppIcon"); // the extension left out
    CHECK(bundleIcon(contents).empty());                            // named, but not there yet
    write(contents + "/Resources/AppIcon.icns", icns({{"ic07", kPng}, {"ic08", kPng}}));
    const auto images = bundleIcon(contents);
    REQUIRE(images.size() == 2);
    CHECK(images[1].size == 256);
    CHECK(bundleIcon(contents + "/Resources").empty()); // not a Contents folder
}

TEST_CASE("a bundle without an icon, the CLAP logo, or one outside Resources gives none",
          "[module_icon]") {
    TempDir plain;
    CHECK(bundleIcon(makeBundle(plain.path(), "")).empty());
    TempDir clap; // the CLAP wrapper's stock icon, in every CLAP bundle
    const std::string clapContents = makeBundle(clap.path(), "clap.icns");
    write(clapContents + "/Resources/clap.icns", icns({{"ic07", kPng}}));
    CHECK(bundleIcon(clapContents).empty());
    TempDir escaping;
    const std::string contents = makeBundle(escaping.path(), "../Info.icns");
    write(contents + "/Info.icns", icns({{"ic07", kPng}}));
    CHECK(bundleIcon(contents).empty());
}
#endif
