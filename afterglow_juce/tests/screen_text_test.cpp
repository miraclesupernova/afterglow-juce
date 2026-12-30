// The screens' words: the catalogue a translation is made from, how overrides are checked,
// and the screens in another language.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <set>
#include <type_traits>
#include <utility>

using afterglow::LicenseState;
using afterglow::juce_adapter::Msg;
using afterglow::juce_adapter::ScreenText;
using afterglow::juce_adapter::View;

namespace {
constexpr std::int64_t kNow = 1'795'780'800; // 2026-11-27T12:00:00Z

bool validId(std::string_view id) {
    if (id.empty() || id.front() == '.' || id.back() == '.') {
        return false;
    }
    return std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
    });
}

const ScreenText::Overrides kGerman{
    {"headline.trial_days", "Testversion: {days_left}"},
    {"days_left.other", "noch {days} Testtage"},
    {"format.date", "{day}. {month} {year}"},
    {"month.11", "Nov."},
    {"details.last_checked", juce::String::fromUTF8("Zuletzt geprüft am {date_time}.")},
    {"button.activate", "Aktivieren"},
};
} // namespace

// The catalogue is a translator's template: no message the window never shows.
namespace {

/// Whether ScreenText({id, words}) compiles: one pair of braces short of an override.
template <typename Text, typename = void> struct TakesBarePair : std::false_type {};
template <typename Text>
struct TakesBarePair<
    Text, std::void_t<decltype(Text({std::declval<const char*>(), std::declval<const char*>()}))>>
    : std::true_type {};

} // namespace

// As a map of overrides, the two strings were a pair of iterators: that crashed when run, and made
// the right form, with two pairs of braces, ambiguous to GCC 11.
TEST_CASE("text: overrides are written in braces or as a map", "[text]") {
    static_assert(!TakesBarePair<ScreenText>::value);
    const ScreenText::Overrides map{{"button.buy", "Get it"}};
    CHECK(ScreenText({{"button.buy", "Get it"}})(Msg::ButtonBuy) == "Get it");
    CHECK(ScreenText{{"button.buy", "Get it"}}(Msg::ButtonBuy) == "Get it");
    CHECK(ScreenText(map)(Msg::ButtonBuy) == "Get it");
    CHECK(std::make_shared<const ScreenText>(map)->problems().isEmpty());
    const ScreenText copied = ScreenText(map); // still copied, not taken for overrides
    CHECK(ScreenText(copied)(Msg::ButtonBuy) == "Get it");
}

TEST_CASE("screen text: nothing in the catalogue goes unshown", "[text]") {
    for (const auto& e : ScreenText::catalogue()) {
        INFO(e.id);
        CHECK(e.id != "meter.title");
        CHECK(e.id != "card.seat");
        CHECK(e.id != "sign_in.code");
    }
}

// The IDs are what translations are keyed by: unique, and spelled one way.
TEST_CASE("screen text: the catalogue", "[text]") {
    const auto& entries = ScreenText::catalogue();
    REQUIRE(entries.size() > 100);
    std::set<std::string_view> ids;
    for (const auto& e : entries) {
        INFO(e.id);
        CHECK(validId(e.id));
        CHECK(ids.insert(e.id).second);
        CHECK_FALSE(e.english.empty());
    }
    CHECK(ScreenText::english()(Msg::ButtonActivate) == "Activate");
    CHECK(ScreenText::english()(Msg::ButtonRemove) == "Remove from this computer");
    CHECK(ScreenText::english()(Msg::ButtonCopyDiagnostics) ==
          afterglow::juce_adapter::kCopyDiagnosticsLabel);
    CHECK(ScreenText::english()(Msg::MessageDiagnosticsCopied) ==
          afterglow::juce_adapter::kDiagnosticsCopied);
}

TEST_CASE("screen text: placeholders", "[text]") {
    using afterglow::juce_adapter::placeholders;
    CHECK(placeholders("Trial: {days_left}") == std::vector<std::string>{"days_left"});
    CHECK(placeholders("{b} and {a} and {b}") == std::vector<std::string>{"a", "b"});
    CHECK(placeholders("{} {Upper} {two words} {unclosed").empty());
    const ScreenText& en = ScreenText::english();
    CHECK(en(Msg::UpdateDownload, {{"version", "1.4.0"}}) == "Download 1.4.0");
    CHECK(en(Msg::FormatDateTime, {{"time", "14:00"}, {"date", "27 Nov 2026"}}) ==
          "27 Nov 2026 14:00");
    CHECK(en(Msg::UpdateDownload) == "Download {version}"); // no value: left as written
    CHECK(en(Msg::FormatThen, {{"first", "{second}"}, {"second", "B"}}) == "{second} B");
}

// A mistake in a translation shows English there, and says which and why.
TEST_CASE("screen text: overrides that don't fit are left out", "[text]") {
    const ScreenText text({{"headline.licensed", "Lizenziert"},
                           {"headline.licenced", "typo"},
                           {"headline.trial_days", "Testversion"},
                           {"update.download", "{version} herunterladen"}});
    CHECK(text(Msg::HeadlineLicensed) == "Lizenziert");
    CHECK(text(Msg::UpdateDownload, {{"version", "2.0"}}) == "2.0 herunterladen");
    CHECK(text(Msg::HeadlineTrialDays, {{"days_left", "9 days left"}}) == "Trial: 9 days left");
    const ScreenText blank({{"button.activate", "  "}});
    CHECK(blank(Msg::ButtonActivate) == "Activate"); // a translation file's empty entry
    CHECK(blank.problems().joinIntoString("").contains("button.activate: empty"));
    REQUIRE(text.problems().size() == 2);
    CHECK(text.problems().joinIntoString("\n").contains("headline.licenced: no such message"));
    CHECK(text.problems().joinIntoString("\n").contains("headline.trial_days: the placeholders"));
    CHECK(ScreenText(kGerman).problems().isEmpty());
}

TEST_CASE("screen text: the screens' words in another language", "[text]") {
    const ScreenText de(kGerman);
    View v;
    v.snapshot.state = LicenseState::Trial;
    afterglow::Claims trial;
    trial.exp = kNow + 9 * 86'400;
    trial.trial = true;
    v.claims = trial;
    CHECK(afterglow::juce_adapter::headline(v, kNow, de) == "Testversion: noch 9 Testtage");
    CHECK(afterglow::juce_adapter::headline(v, kNow) == "Trial: 9 days left");

    v.snapshot.state = LicenseState::Licensed;
    afterglow::Claims licensed;
    licensed.validatedAt = kNow;
    licensed.exp = kNow + 86'400;
    v.claims = licensed;
    // Local time, as the screens show it: the day too, in a zone far enough east.
    const juce::Time local(kNow * 1000);
    const juce::String time = local.formatted("%H:%M");
    const juce::String day(local.getDayOfMonth());
    CHECK(afterglow::juce_adapter::detailsLine(v, kNow, de) ==
          juce::String::fromUTF8("Zuletzt geprüft am ") + day + ". Nov. 2026 " + time + ".");
    CHECK(afterglow::juce_adapter::detailsLine(v, kNow) ==
          "Last checked " + day + " Nov 2026 " + time + ".");
}
