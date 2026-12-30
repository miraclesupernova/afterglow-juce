// FeedbackOutbox: the draft and its sending, against a server the test plays.
#include "feedback_server.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <stdexcept>
#include <thread>

using namespace afterglow::test;
using afterglow::HttpResponse;
using afterglow::juce_adapter::FeedbackLine;
using afterglow::juce_adapter::FeedbackOutbox;
using afterglow::juce_adapter::FeedbackPorts;
using afterglow::juce_adapter::PluginConfig;
using Kind = FeedbackOutbox::Kind;
using Problem = FeedbackOutbox::Problem;
using State = FeedbackOutbox::State;

namespace {

/// Counts an outbox's changes.
struct Listener final : juce::ChangeListener {
    explicit Listener(FeedbackOutbox& o) : outbox(o) { outbox.addChangeListener(this); }
    ~Listener() override { outbox.removeChangeListener(this); }
    void changeListenerCallback(juce::ChangeBroadcaster*) override {
        ++changes;
        sawRetrying = sawRetrying || outbox.retrying();
    }
    FeedbackOutbox& outbox;
    int changes = 0;
    bool sawRetrying = false;
};

/// Writes text and sends it, waiting for the answer.
void sendAndWait(FeedbackOutbox& outbox, const juce::String& text, const juce::String& email = {}) {
    outbox.setDraft({Kind::Bug, text, email});
    outbox.send();
    outbox.finishNow();
}

double secondsTo(const std::function<void()>& act) {
    const auto start = std::chrono::steady_clock::now();
    act();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

TEST_CASE("feedback outbox: nothing happens before Send", "[feedback]") {
    FeedbackServer server;
    server.holder = "mira@example.com";
    {
        FeedbackOutbox outbox(server.ports());
        outbox.setDraft({Kind::Idea, "A quieter noise floor", {}});
        CHECK(outbox.canSend());
        CHECK(outbox.state() == State::Writing);
        CHECK(server.configs == 0);
        CHECK(server.connects == 0);
        CHECK(server.asked == 0);
    }
    CHECK(server.tries() == 0);
    // The build's own, too: these tests' pluginConfig() has no product, so a send says so.
    FeedbackOutbox own;
    CHECK(own.state() == State::Writing);
    sendAndWait(own, "Hello");
    CHECK(own.problem() == Problem::Unavailable);
}

TEST_CASE("feedback outbox: a message the server takes", "[feedback]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    Listener listener(outbox);
    outbox.setDraft({Kind::Idea, "  Presets by key \n", " mira@example.com "});
    outbox.send();
    CHECK(outbox.state() == State::Sending);
    outbox.finishNow();
    CHECK(outbox.state() == State::Sent);
    CHECK(outbox.problem() == Problem::NoProblem);
    CHECK(outbox.sent().message == "Presets by key");
    CHECK(outbox.sent().email == "mira@example.com");
    CHECK(outbox.draft().message.isEmpty()); // the server has it
    CHECK(outbox.draft().kind == Kind::Idea);
    CHECK(server.tries() == 1);
    CHECK(server.sent(0, "message") == "Presets by key");
    CHECK(server.sent(0, "kind") == "idea");
    CHECK(server.bodies()[0].find("MacBook") == std::string::npos);
    CHECK(outbox.from().name.empty());
    CHECK(server.asked == 1);
    CHECK(listener.changes == 3); // the draft, sending, sent

    outbox.startOver();
    CHECK(outbox.state() == State::Writing);
    CHECK_FALSE(outbox.canSend());
}

TEST_CASE("feedback outbox: one ID for one message", "[feedback]") {
    FeedbackServer server;
    server.answers = {{0, ""}};
    FeedbackOutbox outbox(server.ports({250, 250}));
    Listener listener(outbox);
    outbox.setDraft({Kind::Bug, "The meter sticks", {}});
    outbox.send();
    REQUIRE(waitFor([&] { return outbox.state() == State::Writing; }));
    CHECK(server.tries() == 3); // the first and a retry after each pause
    CHECK(listener.sawRetrying);
    CHECK(outbox.state() == State::Writing);
    CHECK(outbox.problem() == Problem::Unreachable);
    CHECK(outbox.draft().message == "The meter sticks");

    // Sent again by hand, untouched, or touched and put back: the same message.
    outbox.setDraft({Kind::Bug, "The meter sticks!", {}});
    CHECK(outbox.problem() == Problem::NoProblem);
    outbox.setDraft({Kind::Bug, "The meter sticks ", {}});
    outbox.send();
    outbox.finishNow();
    const auto all = server.bodies();
    REQUIRE(all.size() == 6);
    for (const auto& body : all) {
        CHECK(body == all[0]); // to the byte: the server compares the content too
    }

    server.answers = {FeedbackServer::taken()};
    sendAndWait(outbox, "The meter sticks at -6 dB");
    CHECK(server.sent(6, "submission_id") != server.sent(0, "submission_id"));
    // The same words again, once taken, are another message.
    outbox.startOver();
    sendAndWait(outbox, "The meter sticks at -6 dB");
    CHECK(server.sent(7, "submission_id") != server.sent(6, "submission_id"));
}

TEST_CASE("feedback outbox: what each answer does", "[feedback]") {
    struct Case {
        HttpResponse answer;
        Problem problem;
        int tries;
    };
    const Case cases[] = {
        {{0, ""}, Problem::Unreachable, 3},
        {{200, "<html>Hotel wifi</html>"}, Problem::Unreachable, 3},
        {{302, ""}, Problem::Unreachable, 3},
        {FeedbackServer::error(503, "UNAVAILABLE"), Problem::Unreachable, 3},
        {FeedbackServer::error(429, "RATE_LIMITED"), Problem::TooMany, 1},
        {FeedbackServer::error(403, "FEEDBACK_NOT_ENABLED"), Problem::Unavailable, 1},
        {FeedbackServer::error(404, "NOT_FOUND"), Problem::Unavailable, 1},
        {FeedbackServer::error(422, "INVALID_EMAIL"), Problem::BadEmail, 1},
        {FeedbackServer::error(422, "INVALID_FEEDBACK_MESSAGE"), Problem::BadMessage, 1},
        {FeedbackServer::error(409, "FEEDBACK_ID_REUSED"), Problem::Unreachable, 2},
    };
    for (const auto& c : cases) {
        INFO(c.answer.status << " " << c.answer.body);
        FeedbackServer server;
        server.answers = {c.answer};
        FeedbackOutbox outbox(server.ports());
        sendAndWait(outbox, "Hello", "a@b.co");
        CHECK(outbox.problem() == c.problem);
        CHECK(outbox.state() == State::Writing);
        CHECK(outbox.draft().message == "Hello");
        CHECK(server.tries() == c.tries);
        CHECK(outbox.canSend()); // the user may always try again
    }
}

TEST_CASE("feedback outbox: a reused ID gets a new one, once", "[feedback]") {
    FeedbackServer server;
    server.answers = {FeedbackServer::error(409, "FEEDBACK_ID_REUSED"),
                      {0, ""},
                      {0, ""},
                      {0, ""},
                      FeedbackServer::taken()};
    FeedbackOutbox outbox(server.ports());
    sendAndWait(outbox, "Hello");
    CHECK(outbox.problem() == Problem::Unreachable);
    REQUIRE(server.tries() == 4);
    CHECK(server.sent(1, "submission_id") != server.sent(0, "submission_id"));
    outbox.send();
    outbox.finishNow();
    CHECK(outbox.state() == State::Sent);
    CHECK(server.sent(4, "submission_id") ==
          server.sent(1, "submission_id")); // the new one is kept
}

TEST_CASE("feedback outbox: what can be sent", "[feedback]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    CHECK_FALSE(outbox.canSend());
    outbox.setDraft({Kind::Bug, " \n\t ", {}});
    CHECK_FALSE(outbox.canSend());
    const juce::String piano = juce::String::fromUTF8("\xF0\x9F\x8E\xB9");
    outbox.setDraft({Kind::Bug, juce::String::repeatedString(piano, 4000), {}});
    CHECK(outbox.messageLength() == 4000);
    CHECK(outbox.canSend());
    // One too many is the user's to shorten: never cut short behind their back.
    outbox.setDraft({Kind::Bug, juce::String::repeatedString(piano, 4001), {}});
    CHECK_FALSE(outbox.canSend());
    outbox.send();
    CHECK(outbox.state() == State::Writing);
    CHECK(server.connects == 0);

    sendAndWait(outbox, "Hello", "mira@example"); // no round trip for a typo
    CHECK(outbox.problem() == Problem::BadEmail);
    CHECK(server.connects == 0);
}

TEST_CASE("feedback outbox: the licence holder's address, offered once", "[feedback]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    outbox.offerHolderEmail(); // none known yet
    CHECK(outbox.draft().email.isEmpty());
    server.holder = "not an address";
    outbox.offerHolderEmail();
    CHECK(outbox.draft().email.isEmpty());
    server.holder = "mira@example.com";
    outbox.offerHolderEmail();
    CHECK(outbox.draft().email == "mira@example.com");
    outbox.setDraft({Kind::Bug, "Hello", {}}); // cleared: it stays so
    outbox.offerHolderEmail();
    CHECK(outbox.draft().email.isEmpty());
    outbox.offerEmail("mira@example.com"); // nor by the plugin's own offer
    CHECK(outbox.draft().email.isEmpty());

    FeedbackOutbox typed(server.ports());
    typed.setDraft({Kind::Bug, {}, "k@example.com"});
    typed.offerHolderEmail();
    CHECK(typed.draft().email == "k@example.com");
}

TEST_CASE("feedback outbox: the support address", "[feedback]") {
    FeedbackServer server;
    FeedbackOutbox outbox(server.ports());
    CHECK(outbox.supportEmail() == "help@example.com");
    server.support = "https://example.com/help";
    CHECK(outbox.supportEmail().isEmpty());
}

TEST_CASE("feedback outbox: the draft holds still while sending", "[feedback]") {
    FeedbackServer server;
    server.hold();
    FeedbackOutbox outbox(server.ports());
    outbox.setDraft({Kind::Bug, "First", {}});
    outbox.send();
    outbox.setDraft({Kind::Bug, "Second", {}});
    CHECK(outbox.draft().message == "First");
    CHECK_FALSE(outbox.canSend());
    outbox.send(); // a second press: nothing
    server.release();
    REQUIRE(waitFor([&] { return outbox.state() == State::Sent; })); // by the message loop
    CHECK(server.tries() == 1);
}

// The host closes the plugin with a message on its way: at once, whatever the network does.
TEST_CASE("feedback outbox: destroyed while sending", "[feedback]") {
    FeedbackServer server;
    server.hold();
    double took = 0;
    took = secondsTo([&] {
        FeedbackOutbox outbox(server.ports());
        outbox.setDraft({Kind::Bug, "Hello", {}});
        outbox.send();
        REQUIRE(waitFor([&] { return server.tries() == 1; }));
    });
    CHECK(took < 1.0);

    // And in the pause before another try.
    server.release();
    server.answers = {{0, ""}};
    took = secondsTo([&] {
        FeedbackOutbox outbox(server.ports({60'000}));
        outbox.setDraft({Kind::Bug, "Hello", {}});
        outbox.send();
        REQUIRE(waitFor([&] { return outbox.retrying(); }));
    });
    CHECK(took < 1.0);
    CHECK(server.tries() == 2);

    // Answered, but destroyed before the message loop could say so: nobody is called.
    server.answers = {FeedbackServer::taken()};
    {
        FeedbackOutbox outbox(server.ports());
        outbox.setDraft({Kind::Bug, "Hello", {}});
        outbox.send();
        for (int ms = 0; ms < 5'000 && server.tries() < 3; ++ms) { // without the message loop
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(server.tries() == 3);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
}

TEST_CASE("feedback outbox: a real connection cut on destruction", "[feedback]") {
    juce::StreamingSocket silent; // accepts, and never answers
    REQUIRE(silent.createListener(0, "127.0.0.1"));
    FeedbackServer server;
    FeedbackPorts ports = FeedbackOutbox::pluginPorts();
    ports.config = [config = server.ports().config, port = silent.getBoundPort()] {
        PluginConfig c = config();
        c.apiBase = "http://127.0.0.1:" + juce::String(port);
        return c;
    };
    const double took = secondsTo([&] {
        FeedbackOutbox outbox(ports);
        outbox.setDraft({Kind::Bug, "Hello", {}});
        outbox.send();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        CHECK(outbox.state() == State::Sending);
    });
    CHECK(took < 2.0);
}

// The host must never see an exception: not from the thread, nor from the plugin's own code.
TEST_CASE("feedback outbox: exceptions stay inside", "[feedback]") {
    class Throwing final : public FeedbackLine {
      public:
        HttpResponse send(const afterglow::HttpRequest&) override {
            throw std::runtime_error("no");
        }
        void cancel() override {}
    };
    FeedbackServer server;
    FeedbackPorts ports = server.ports();
    ports.connect = [](const PluginConfig&) { return std::make_unique<Throwing>(); };
    FeedbackOutbox thrown(ports);
    sendAndWait(thrown, "Hello");
    CHECK(thrown.problem() == Problem::Unreachable);
    CHECK(thrown.draft().message == "Hello");

    ports.config = []() -> PluginConfig { throw std::runtime_error("no"); };
    ports.from = {};
    ports.holderEmail = []() -> juce::String { throw std::runtime_error("no"); };
    FeedbackOutbox broken(ports);
    broken.offerHolderEmail();
    CHECK(broken.supportEmail().isEmpty());
    CHECK(broken.from().empty());
    sendAndWait(broken, "Hello");
    CHECK(broken.problem() == Problem::Unavailable);

    ports = server.ports();
    ports.connect = [](const PluginConfig&) { return std::unique_ptr<FeedbackLine>(); };
    FeedbackOutbox none(ports);
    sendAndWait(none, "Hello");
    CHECK(none.problem() == Problem::Unavailable);
}

TEST_CASE("feedback outbox: instances are independent", "[feedback]") {
    FeedbackServer busy, free;
    busy.hold();
    FeedbackOutbox a(busy.ports()), b(free.ports());
    a.setDraft({Kind::Bug, "From A", {}});
    a.send();
    sendAndWait(b, "From B");
    CHECK(b.state() == State::Sent);
    CHECK(a.state() == State::Sending);
    CHECK(a.draft().message == "From A");
    busy.release();
    a.finishNow();
    CHECK(a.state() == State::Sent);
}

TEST_CASE("feedback outbox: this build's details have no computer name", "[feedback]") {
    const auto build = afterglow::juce_adapter::thisBuild();
    CHECK(build.name.empty());
    CHECK_FALSE(build.os.empty());
    CHECK(afterglow::juce_adapter::thisComputer().os == build.os);
}
