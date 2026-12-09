// UpdateRow on its own, as a plugin with its own screen uses it: 0.9.1's layOut(area&), which
// takes the rows it needs from the area, and layOutFrom(), whose buttons wrap rather than
// shrink to nothing when the area is narrow.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::Installer;
using afterglow::UpdateCheck;
using afterglow::UpdateOffer;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::ScreenText;
using afterglow::juce_adapter::UpdateRow;
using afterglow::juce_adapter::View;
using namespace afterglow::test;

namespace {

/// An update to 1.4.0 with an installer: Download and Skip.
View offering() {
    View v;
    UpdateCheck u;
    u.kind = UpdateCheck::Kind::Available;
    u.update = UpdateOffer{"1.4.0", "", Installer{"art_1", "Plugin-1.4.0.pkg", 100, ""}};
    u.downloadUrl = "https://example.com/downloads";
    v.update = u;
    return v;
}

struct Fixture {
    FakeClock server{1'795'780'800};
    FakeClock machine{1'795'780'800};
    FakeApi api{server};
    LicenseController controller{
        [this] { return std::make_unique<FakeBackend>(api, machine, api); }};
    juce::Component parent;
    UpdateRow row{parent, controller};
};

} // namespace

TEST_CASE("UpdateRow::layOut takes its rows from the top of the area, as in 0.9.1", "[update]") {
    Fixture f;
    juce::Rectangle<int> area(10, 20, 480, 300);
    f.row.layOut(area); // hidden: the area as it was
    CHECK(area == juce::Rectangle<int>(10, 20, 480, 300));
    f.row.show(offering(), ScreenText::english(), true);
    REQUIRE(f.row.isVisible());
    f.row.layOut(area);
    CHECK(f.row.line().getY() == 20);
    const int bottom = std::max(f.row.first().getBottom(), f.row.second().getBottom());
    CHECK(bottom > f.row.line().getBottom());
    CHECK(area.getY() > bottom); // what follows goes under the buttons
    CHECK(area.getBottom() == 320);
}

TEST_CASE("UpdateRow::layOutFrom puts a button that won't fit on a row of its own", "[update]") {
    Fixture f;
    f.row.show(offering(), ScreenText::english(), true);
    auto& first = f.row.first();
    auto& second = f.row.second();
    const int wide = f.row.layOutFrom({0, 0, 480, 300}, 36, 8, 8);
    CHECK(first.getY() == second.getY());
    CHECK(wide == first.getBottom());
    const int narrow = first.getBestWidthForHeight(36) + 20;
    const int bottom = f.row.layOutFrom({0, 0, narrow, 300}, 36, 8, 8);
    CHECK(first.getWidth() == first.getBestWidthForHeight(36));
    CHECK(second.getWidth() > 0);
    CHECK(second.getWidth() == std::min(narrow, second.getBestWidthForHeight(36)));
    CHECK(second.getY() == first.getBottom() + 8);
    CHECK(second.getX() == 0);
    CHECK(bottom == second.getBottom());
}
