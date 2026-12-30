// Every licence state with every kind of update beside it, in the smallest window up to the
// default one: what doesn't fit gives way, whole, and nothing is squeezed, cut or overlapping.
#include "juce_harness.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <vector>

using namespace afterglow::juce_adapter;
using afterglow::Claims;
using afterglow::Installer;
using afterglow::LicenseState;
using afterglow::UpdateCheck;
using afterglow::UpdateOffer;
using afterglow::test::findButton;
using afterglow::test::misfits;

namespace {

constexpr std::int64_t kNow = 1'795'780'800;
constexpr std::int64_t kDay = 86'400;

struct Made {
    const char* name;
    std::function<void(View&)> make;
};

void holds(View& v, LicenseState state, bool trial = false) {
    v.snapshot.state = state;
    v.licenseId = "lic_01jpreview0000000000000000";
    Claims c;
    c.valid = true;
    c.code = "VALID";
    c.sub = v.licenseId;
    c.iat = c.validatedAt = kNow - 3'600;
    c.exp = kNow + 14 * kDay;
    c.trial = trial;
    c.trialUntil = trial ? kNow + 9 * kDay : 0;
    v.claims = c;
}

const std::vector<Made>& licences() {
    static const std::vector<Made> all = {
        {"licensed", [](View& v) { holds(v, LicenseState::Licensed); }},
        {"trial", [](View& v) { holds(v, LicenseState::Trial, true); }},
        {"grace", [](View& v) { holds(v, LicenseState::GracePeriod); }},
        {"build refused",
         [](View& v) {
             holds(v, LicenseState::GracePeriod);
             v.serviceProblem = "CLIENT_UPGRADE_REQUIRED";
         }},
        {"answer not trusted",
         [](View& v) {
             holds(v, LicenseState::GracePeriod);
             v.serviceProblem = "ANSWER_NOT_TRUSTED";
         }},
        {"leased", [](View& v) { holds(v, LicenseState::FloatingLeased); }},
        {"borrowed",
         [](View& v) {
             holds(v, LicenseState::FloatingLeased);
             v.borrowHeldUntil = kNow + 7 * kDay;
         }},
        {"no seat", [](View& v) { holds(v, LicenseState::FloatingLeaseLost); }},
        {"expired", [](View& v) { holds(v, LicenseState::Expired); }},
        {"clock behind",
         [](View& v) {
             holds(v, LicenseState::Expired);
             v.clockBehind = true;
         }},
        {"revoked", [](View& v) { holds(v, LicenseState::Revoked); }},
        {"unlicensed", [](View& v) { v.snapshot.state = LicenseState::Unlicensed; }}};
    return all;
}

void offer(View& v, UpdateCheck::Kind kind, bool installer) {
    UpdateCheck u;
    u.kind = kind;
    UpdateOffer o{"1.4.0", "", std::nullopt};
    if (installer) {
        o.installer = Installer{"art_1", "Meridian-1.4.0.pkg", 100, ""};
    }
    (kind == UpdateCheck::Kind::NotCovered ? u.newest : u.update) = o;
    u.downloadUrl = "https://example.com/downloads";
    v.update = u;
}

void download(View& v, DownloadView::Phase phase, const char* failure = "") {
    offer(v, UpdateCheck::Kind::Available, true);
    v.download.phase = phase;
    v.download.version = "1.4.0";
    v.download.received = 40;
    v.download.size = 100;
    v.download.folder = juce::File("/tmp/Downloads");
    v.download.file = juce::File("/tmp/Downloads/Meridian-1.4.0.pkg");
    v.download.failure = failure;
}

const std::vector<Made>& updates() {
    using Kind = UpdateCheck::Kind;
    using Phase = DownloadView::Phase;
    static const std::vector<Made> all = {
        {"none", [](View&) {}},
        {"offered", [](View& v) { offer(v, Kind::Available, true); }},
        {"no installer", [](View& v) { offer(v, Kind::Available, false); }},
        {"not covered", [](View& v) { offer(v, Kind::NotCovered, false); }},
        {"downloading", [](View& v) { download(v, Phase::Downloading); }},
        {"saved", [](View& v) { download(v, Phase::Saved); }},
        {"failed",
         [](View& v) { download(v, Phase::Failed, detail::UpdateDownload::kInterrupted); }},
        {"not saved",
         [](View& v) { download(v, Phase::Failed, detail::UpdateDownload::kNotSaved); }}};
    return all;
}

void checkEveryState(ScreenLanguage language, bool noticed) {
    LicenseController controller([] { return std::unique_ptr<Backend>(); });
    for (const bool sells : {true, false}) {
        ActivationComponent s(controller);
        s.setText(ScreenText::in(language));
        Branding b;
        b.productName = "Meridian";
        b.productVersion = "1.3.2";
        s.setBranding(b);
        std::uint32_t notices = noticed ? 1 : 0;
        for (const auto& licence : licences()) {
            for (const auto& update : updates()) {
                View v;
                v.nowUnix = kNow;
                v.buyUrl = sells ? "https://example.com/buy" : "";
                v.notices = notices;
                licence.make(v);
                update.make(v);
                detail::showMadeUpView(controller, v);
                for (const auto& [w, h] : {std::pair{440, 380}, std::pair{480, 440},
                                           std::pair{520, 420}, std::pair{520, 500}}) {
                    if (!sells && w > 440) {
                        continue; // Buy only adds to what has to fit
                    }
                    s.setSize(w, h);
                    INFO(static_cast<int>(language)
                         << ", " << licence.name << ", " << update.name << ", " << w << "x" << h
                         << (sells ? ", buy" : "") << (noticed ? ", notice" : ""));
                    for (const auto& wrong : misfits(s)) {
                        FAIL_CHECK(wrong);
                    }
                    int lowest = 0;
                    for (auto* c : s.getChildren()) {
                        if (c->isVisible() && c->getY() < h - 44) {
                            lowest = std::max(lowest, c->getBottom());
                        }
                    }
                    CHECK(lowest <= h - 44); // clear of the foot
                    if (v.download.active() && !v.licenseId.empty()) {
                        CHECK(findButton(s, ScreenText::in(language)->operator()(
                                                Msg::ButtonCancel)) != nullptr);
                    }
                }
            }
        }
    }
}

} // namespace

// Split so that a slow computer can run them side by side.
TEST_CASE("layout: every state fits with every update, in English", "[screens][update]") {
    checkEveryState(ScreenLanguage::English, false);
}
TEST_CASE("layout: every state fits under a notice, in English", "[screens][update]") {
    checkEveryState(ScreenLanguage::English, true);
}
TEST_CASE("layout: every state fits with every update, in German", "[screens][update]") {
    checkEveryState(ScreenLanguage::German, false);
}
TEST_CASE("layout: every state fits under a notice, in German", "[screens][update]") {
    checkEveryState(ScreenLanguage::German, true);
}
TEST_CASE("layout: every state fits with every update, in Japanese", "[screens][update]") {
    checkEveryState(ScreenLanguage::Japanese, false);
}
TEST_CASE("layout: every state fits under a notice, in Japanese", "[screens][update]") {
    checkEveryState(ScreenLanguage::Japanese, true);
}
