// A test program of its own, built with afterglow_juce_licence_logo() and an SVG: the window
// draws the build's logo where it has none in code, and a logo in code still wins.
#include <afterglow_juce/afterglow_juce.h>
#include <catch2/catch_test_macros.hpp>

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::forEachScreenState;
using afterglow::juce_adapter::ScreenPreviewOptions;
using afterglow::juce_adapter::detail::buildLogo;
using afterglow::juce_adapter::detail::chooseLogo;
using afterglow::juce_adapter::detail::LogoSource;

namespace {

/// The colour inside the window's logo tile, clear of the fixture's circle.
juce::Colour tileColour(const Branding& b) {
    ScreenPreviewOptions o;
    o.sizes = {{520, 500}};
    juce::Colour out;
    forEachScreenState(b, o, [&](const juce::String& state, ActivationComponent& s) {
        if (state == "unlicensed") {
            out =
                s.createComponentSnapshot({0, 0, 520, 96}, true, 1.0F).getPixelAt(24 + 6, 24 + 22);
        }
    });
    return out;
}

} // namespace

TEST_CASE("the build's logo is the fixture, a fresh copy each time", "[build-logo]") {
    const auto logo = buildLogo();
    REQUIRE(logo != nullptr);
    CHECK(juce::roundToInt(logo->getDrawableBounds().getWidth()) == 44);
    CHECK(buildLogo() != logo);
}

TEST_CASE("the build's logo comes after one in code and before the icon and the name",
          "[build-logo]") {
    const auto icon = [] {
        juce::Image image(juce::Image::ARGB, 48, 48, true);
        image.clear(image.getBounds(), juce::Colours::green);
        return image;
    };
    CHECK(chooseLogo(nullptr, buildLogo(), icon, "Kestrel").source == LogoSource::build);
    const std::shared_ptr<const juce::Drawable> code = std::make_shared<juce::DrawableRectangle>();
    CHECK(chooseLogo(code, buildLogo(), icon, "Kestrel").source == LogoSource::branding);
}

TEST_CASE("the window draws the build's logo, unless the branding sets one", "[build-logo]") {
    Branding b;
    b.productName = "Kestrel";
    b.accent = juce::Colour(0xFFC9A96E);
    CHECK(tileColour(b) == juce::Colour(0xFF3E7BFA));
    auto red = std::make_shared<juce::DrawableRectangle>();
    red->setRectangle(juce::Parallelogram<float>({0.0F, 0.0F, 44.0F, 44.0F}));
    red->setFill(juce::Colours::red);
    b.logo = red;
    CHECK(tileColour(b) == juce::Colours::red);
}
