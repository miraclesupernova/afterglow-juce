// An update's installer, fetched by the plugin: SHA-256 against NIST's vectors, the name it is
// saved under, the check of its bytes, and the link the server gives a seat.
#include "afterglow/api_client.hpp"
#include "afterglow/download.hpp"
#include "afterglow/sha256.hpp"
#include "fake_api.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace afterglow;
using namespace afterglow::test;

namespace {

std::string sha(std::string_view text) {
    Sha256 h;
    h.update(text);
    return h.finishHex();
}

const std::string kAbc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";

Installer installer(std::string bytes, std::string name = "Meridian 1.4.0.pkg") {
    return Installer{"art_01jdq8m5x3t0b6s8m4w2c9v7ra", std::move(name), bytes.size(), sha(bytes)};
}

} // namespace

TEST_CASE("sha256: NIST's vectors, whole and in pieces", "[download]") {
    CHECK(sha("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha("abc") == kAbc);
    CHECK(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(sha("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklm"
              "nopqrlmnopqrsmnopqrstnopqrstu") ==
          "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");
    Sha256 million;
    const std::string chunk(997, 'a'); // pieces that never line up with a block
    std::size_t left = 1'000'000;
    while (left > 0) {
        const std::size_t n = std::min(left, chunk.size());
        million.update(chunk.substr(0, n));
        left -= n;
    }
    CHECK(million.finishHex() ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // Every split of a two-block message hashes the same.
    const std::string text(130, 'x');
    const std::string whole = sha(text);
    for (std::size_t cut = 0; cut <= text.size(); ++cut) {
        Sha256 h;
        h.update(std::string_view(text).substr(0, cut));
        h.update(std::string_view(text).substr(cut));
        CHECK(h.finishHex() == whole);
    }
}

TEST_CASE("download: the saved name is the server's, made safe", "[download]") {
    CHECK(installerFileName("Meridian 1.4.0.pkg") == "Meridian 1.4.0.pkg");
    CHECK(installerFileName("../../Library/LaunchAgents/evil.plist") == "evil.plist");
    CHECK(installerFileName("C:\\Windows\\System32\\x.dll") == "x.dll");
    CHECK(installerFileName("..") == "");
    CHECK(installerFileName("") == "");
    CHECK(installerFileName("/") == "");
    CHECK(installerFileName(".hidden.pkg") == "hidden.pkg");
    // "~" leading a path is a home folder ("~root") to juce::File and to shells.
    CHECK(installerFileName("~meridian.pkg") == "meridian.pkg");
    CHECK(installerFileName("~root") == "root");
    CHECK(installerFileName(". ~.~x.pkg") == "x.pkg");
    CHECK(installerFileName("~") == "");
    CHECK(installerFileName("Meridian~1.pkg") == "Meridian~1.pkg");
    CHECK(installerFileName("setup.exe. . ") == "setup.exe");
    CHECK(installerFileName("a<b>c:d\"e|f?g*h\x01.zip") == "abcdefgh.zip");
    CHECK(installerFileName("CON.exe") == "_CON.exe");
    CHECK(installerFileName("lpt1") == "_lpt1");
    CHECK(installerFileName("COM10.exe") == "COM10.exe");
    // A right-to-left override would show "Meridian\u202Egpj.exe" as "Meridianexe.jpg".
    CHECK(installerFileName("Meridian\xE2\x80\xAEgpj.exe") == "Meridiangpj.exe");
    CHECK(installerFileName("M\xC3\xA9ridien.pkg") == "M\xC3\xA9ridien.pkg");
    CHECK(installerFileName("bad\xFF.pkg") == "");
    const std::string longName = std::string(200, 'e') + "\xC3\xA9" + ".pkg";
    const std::string kept = installerFileName(longName);
    CHECK(kept.size() <= 120);
    CHECK(kept.substr(kept.size() - 4) == ".pkg");
    CHECK(installerFileName(std::string(119, 'a') + "\xC3\xA9") == std::string(119, 'a'));
}

TEST_CASE("download: every name Windows reserves for a device gets a prefix", "[download]") {
    CHECK(installerFileName("conin$.exe") == "_conin$.exe");
    CHECK(installerFileName("CONOUT$") == "_CONOUT$");
    CHECK(installerFileName("CONIN$X.exe") == "CONIN$X.exe");
    // Windows reads a superscript one, two or three as the digit: COM¹ is COM1.
    CHECK(installerFileName("COM\xC2\xB9.exe") == "_COM\xC2\xB9.exe");
    CHECK(installerFileName("lpt\xC2\xB2") == "_lpt\xC2\xB2");
    CHECK(installerFileName("LPT\xC2\xB3.pkg") == "_LPT\xC2\xB3.pkg");
    CHECK(installerFileName("COM\xC2\xB9\xC2\xB9.exe") == "COM\xC2\xB9\xC2\xB9.exe");
    CHECK(installerFileName("COM\xC2\xBC.exe") == "COM\xC2\xBC.exe"); // a quarter: not a digit
    CHECK(installerFileName("LPT0.exe") == "_LPT0.exe");
}

// Windows drops a trailing space or dot from a name, so a name cut to end in one would be
// saved under another name than the screen reports.
TEST_CASE("download: a cut name never ends in a space or a dot", "[download]") {
    for (const char* end : {" ", ".", " . "}) {
        const std::string kept =
            installerFileName(std::string(119, 'a') + end + std::string(60, 'b'));
        INFO(kept);
        CHECK(kept == std::string(119, 'a'));
    }
    const std::string withExtension = std::string(115, 'a') + " " + std::string(60, 'b') + ".pkg";
    CHECK(installerFileName(withExtension) == std::string(115, 'a') + " .pkg");
}

TEST_CASE("download: a taken name gets a number before its extension", "[download]") {
    CHECK(numberedFileName("Meridian 1.4.0.pkg", 1) == "Meridian 1.4.0.pkg");
    CHECK(numberedFileName("Meridian 1.4.0.pkg", 2) == "Meridian 1.4.0 (2).pkg");
    CHECK(numberedFileName("Meridian 1.4.0", 3) == "Meridian 1.4.0 (3)");
    CHECK(numberedFileName("Meridian.tar.gz", 2) == "Meridian.tar (2).gz");
}

TEST_CASE("download: the bytes must be the installer's, in size and hash", "[download]") {
    const std::string bytes = "abc";
    {
        InstallerCheck c(installer(bytes));
        CHECK(c.add(reinterpret_cast<const std::uint8_t*>("ab"), 2));
        CHECK(c.fraction() > 0.6);
        CHECK(c.add(reinterpret_cast<const std::uint8_t*>("c"), 1));
        CHECK(c.received() == 3);
        CHECK(c.matches());
    }
    {
        InstallerCheck c(installer(bytes));
        CHECK(c.add(reinterpret_cast<const std::uint8_t*>("ab"), 2));
        CHECK_FALSE(c.matches()); // short
    }
    {
        InstallerCheck c(installer(bytes));
        CHECK(c.add(reinterpret_cast<const std::uint8_t*>("xyz"), 3));
        CHECK_FALSE(c.matches()); // the same size, other bytes
    }
    {
        InstallerCheck c(installer(bytes));
        CHECK_FALSE(c.add(reinterpret_cast<const std::uint8_t*>("abcd"), 4));
        CHECK_FALSE(c.add(reinterpret_cast<const std::uint8_t*>(""), 0)); // stays refused
        CHECK_FALSE(c.matches());
    }
}

TEST_CASE("download: what an installer must be to be fetched", "[download]") {
    Installer ok = installer("abc");
    CHECK(installerShaped(ok));
    auto broken = [&](auto change) {
        Installer i = ok;
        change(i);
        return !installerShaped(i);
    };
    CHECK(broken([](Installer& i) { i.id = "lic_01jdq8m5x3t0b6s8m4w2c9v7ra"; }));
    CHECK(broken([](Installer& i) { i.id = "art_../x"; }));
    CHECK(broken([](Installer& i) { i.size = 0; }));
    CHECK(broken([](Installer& i) { i.size = kMaxInstallerBytes + 1; }));
    CHECK(broken([](Installer& i) { i.sha256 = kAbc.substr(1); }));
    CHECK(broken([](Installer& i) { i.sha256 = std::string(64, 'A'); }));
    CHECK(broken([](Installer& i) { i.fileName = ".."; }));
}

TEST_CASE("download: the build says its chip", "[download]") {
    const auto arch = buildArch();
    CHECK((arch == "arm64" || arch == "x64" || arch.empty()));
#if defined(__aarch64__) || defined(_M_ARM64) || defined(__x86_64__) || defined(_M_X64)
    CHECK_FALSE(arch.empty());
#endif
}
