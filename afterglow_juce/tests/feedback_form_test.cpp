// FeedbackComponent: what the form shows in each state, at each size and in each look.
#include "feedback_server.hpp"
#include "screen_probe.hpp"

#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <utility>

using namespace afterglow::test;
using afterglow::juce_adapter::Branding;
using afterglow::juce_adapter::FeedbackComponent;
using afterglow::juce_adapter::FeedbackOutbox;
using afterglow::juce_adapter::ScreenText;
using Kind = FeedbackOutbox::Kind;
using Problem = FeedbackOutbox::Problem;
using State = FeedbackOutbox::State;

namespace {

const char* const kMessage =
    "When I bypass the plugin and turn it on again, the output meter stays at the level it had "
    "before. It moves again only once I change a preset.\n\nEvery time, in a new project too.";

/// n lines of 60 characters: JUCE takes long over one paragraph of thousands.
juce::String lines(int n) {
    return juce::String::repeatedString(juce::String::repeatedString("meter ", 9) + "meter\n", n);
}

Branding look(Branding::Appearance appearance, std::optional<juce::Colour> accent = {}) {
    Branding b;
    b.appearance = appearance;
    b.accent = accent;
    b.productName = "Meridian";
    b.productVersion = "1.4.2";
    return b;
}

/// A form over an outbox and a server, in one state.
struct Scene {
    FeedbackServer server;
    FeedbackOutbox outbox{server.ports()};
    std::unique_ptr<FeedbackComponent> form;

    void show(const Branding& branding = look(Branding::Appearance::dark), int w = 520,
              int h = 500) {
        form = std::make_unique<FeedbackComponent>(outbox);
        form->onClose = [] {};
        form->setBranding(branding);
        form->setSize(w, h);
        form->setVisible(true);
    }
    void send(afterglow::HttpResponse answer, const juce::String& email = "mira@example.com") {
        server.answers = {std::move(answer)};
        outbox.setDraft({Kind::Bug, juce::String(kMessage), email});
        outbox.send();
        outbox.finishNow();
    }
};

/// Every state the form has, by name.
const std::vector<std::pair<const char*, std::function<void(Scene&)>>>& states() {
    static const std::vector<std::pair<const char*, std::function<void(Scene&)>>> all = {
        {"empty", [](Scene&) {}},
        {"idea", [](Scene& s) { s.outbox.setDraft({Kind::Idea, {}, {}}); }},
        {"filled",
         [](Scene& s) {
             s.outbox.setDraft({Kind::Bug, juce::String(kMessage), "mira@example.com"});
         }},
        {"nearly-full", [](Scene& s) { s.outbox.setDraft({Kind::Bug, lines(65), {}}); }},
        {"too-long", [](Scene& s) { s.outbox.setDraft({Kind::Bug, lines(70), {}}); }},
        {"sending",
         [](Scene& s) {
             s.server.hold();
             s.outbox.setDraft({Kind::Bug, juce::String(kMessage), "mira@example.com"});
             s.outbox.send();
         }},
        {"unreachable", [](Scene& s) { s.send({0, ""}); }},
        {"too-many", [](Scene& s) { s.send(FeedbackServer::error(429, "RATE_LIMITED")); }},
        {"unavailable",
         [](Scene& s) { s.send(FeedbackServer::error(403, "FEEDBACK_NOT_ENABLED")); }},
        {"unavailable-no-address",
         [](Scene& s) {
             s.server.support.clear();
             s.send(FeedbackServer::error(403, "FEEDBACK_NOT_ENABLED"));
         }},
        {"bad-email", [](Scene& s) { s.send(FeedbackServer::taken(), "mira@example"); }},
        {"bad-message",
         [](Scene& s) { s.send(FeedbackServer::error(422, "INVALID_FEEDBACK_MESSAGE")); }},
        {"sent", [](Scene& s) { s.send(FeedbackServer::taken()); }},
        {"sent-no-email", [](Scene& s) { s.send(FeedbackServer::taken(), {}); }},
    };
    return all;
}

} // namespace

// Text set in a field without a width is wrapped letter by letter, and on older JUCE a long
// draft then holds the host's message thread for seconds each time the form opens.
TEST_CASE("feedback form: its fields have a width before a draft goes in", "[feedback]") {
    Scene s;
    s.outbox.setDraft({Kind::Bug, lines(65), "mira@example.com"});
    FeedbackComponent form(s.outbox); // not laid out yet
    int fields = 0;
    for (auto* child : form.getChildren()) {
        if (auto* e = dynamic_cast<juce::TextEditor*>(child)) {
            CHECK(e->getText().isNotEmpty());
            CHECK(e->getWidth() > FeedbackComponent::kMinWidth / 3);
            ++fields;
        }
    }
    CHECK(fields == 2);
}

TEST_CASE("feedback form: every state fits, in every look and size", "[feedback][screens]") {
    struct Look {
        const char* name;
        Branding branding;
        int w, h;
    };
    Branding plain = look(Branding::Appearance::dark, juce::Colour(0xFF7C5CFFU));
    plain.poweredBy = false;
    const Look looks[] = {
        {"dark", look(Branding::Appearance::dark), 520, 500},
        {"light", look(Branding::Appearance::light, juce::Colour(0xFFC2410CU)), 520, 500},
        {"small", look(Branding::Appearance::dark, juce::Colour(0xFFFFC062U)),
         FeedbackComponent::kMinWidth, FeedbackComponent::kMinHeight},
        {"large", plain, 960, 800},
    };
    for (const auto& l : looks) {
        for (const auto& [name, act] : states()) {
            Scene s;
            act(s);
            s.show(l.branding, l.w, l.h);
            fitsAndSnapshot(*s.form, (juce::String("feedback-") + l.name + "-" + name).toRawUTF8());
        }
    }
}
