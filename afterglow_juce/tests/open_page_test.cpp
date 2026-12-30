// OpenPage: what the links and buttons may open; on Linux, that no shell reads it.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace afterglow::juce_adapter;

TEST_CASE("open page: only web and mail addresses", "[openpage]") {
    CHECK_FALSE(detail::openPage({}));
    CHECK_FALSE(detail::openPage("file:///etc/passwd"));
    CHECK_FALSE(detail::openPage("javascript:alert(1)"));
    CHECK_FALSE(detail::openPage("/usr/bin/true"));
}

#if JUCE_LINUX || JUCE_BSD
namespace {

/// An xdg-open that writes its argument down, first in $PATH while this lives.
class FakeDesktop {
  public:
    FakeDesktop() {
        dir.createDirectory();
        const juce::File script = dir.getChildFile("xdg-open");
        script.replaceWithText("#!/bin/sh\ncd '" + dir.getFullPathName() +
                                   "'\nprintf '%s' \"$1\" > new; mv new got\n",
                               false, false, "\n");
        script.setExecutePermission(true);
        ::setenv("PATH", (dir.getFullPathName() + ":" + before_).toRawUTF8(), 1);
    }
    ~FakeDesktop() {
        ::setenv("PATH", before_.toRawUTF8(), 1);
        dir.deleteRecursively();
    }
    /// What it was last asked to open.
    juce::String opened() const {
        const juce::File got = dir.getChildFile("got");
        afterglow::test::waitFor([&] { return got.existsAsFile(); }, 10'000);
        const juce::String text = got.loadFileAsString();
        got.deleteFile();
        return text;
    }
    const juce::File dir =
        juce::File::createTempFile("desktop").getSiblingFile("d" + juce::Uuid().toString());

  private:
    juce::String before_ = juce::SystemStats::getEnvironmentVariable("PATH", "/usr/bin:/bin");
};

} // namespace

TEST_CASE("open page: an address or a folder's name can't run a command", "[openpage]") {
    const FakeDesktop desktop;
    const juce::File ran = desktop.dir.getChildFile("ran");
    const juce::String command = "$(touch${IFS}" + ran.getFullPathName() + ")";
    REQUIRE(detail::openPage("https://p.example/" + command));
    CHECK(desktop.opened() == "https://p.example/" + command);

    const juce::File folder = desktop.dir.getChildFile("$(touch ran)`touch ran`");
    REQUIRE(folder.createDirectory());
    const juce::File file = folder.getChildFile("Meridian 1.4.0.tar.gz");
    REQUIRE(file.replaceWithText("x"));
    detail::revealFile(file);
    CHECK(desktop.opened() == folder.getFullPathName());
    CHECK_FALSE(ran.exists());
}

TEST_CASE("open page: Buy opens the seller's link without a shell", "[openpage]") {
    using namespace afterglow::test;
    const FakeDesktop desktop;
    const juce::File ran = desktop.dir.getChildFile("ran");
    const juce::String link = "https://p.example/$(touch${IFS}" + ran.getFullPathName() + ")";
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller([&] {
        auto b = std::make_unique<FakeBackend>(api, machine, api);
        b->buy = link.toStdString();
        return b;
    });
    ActivationComponent screens(controller);
    screens.setSize(520, 500);
    controller.start();
    REQUIRE(waitFor([&] { return visibleButtonTexts(screens).count("Buy") == 1; }));
    button(screens, "Buy").onClick();
    CHECK(desktop.opened() == link);
    screens.setPageOpener({}); // back to the default
    button(screens, "Buy").onClick();
    CHECK(desktop.opened() == link);
    CHECK_FALSE(ran.exists());
}
#endif
