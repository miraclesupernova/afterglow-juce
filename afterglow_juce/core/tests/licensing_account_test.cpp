// Activation by account: the code to show, the polls while the customer decides in
// the browser, and the activation the approval brings, once.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::decodeLicenseCache;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {
/// A fresh install that asked for a code; the grant's user code.
std::string signingIn(World& w, Format& f) {
    f->load(w.ms);
    const Outcome out = f->beginAccountSignIn(w.ms);
    REQUIRE(out.kind == Outcome::Kind::Waiting);
    const auto in = f->accountSignIn();
    REQUIRE(in);
    return in->userCode;
}

int polls(const FakeApi& api) {
    return api.calls("/device_grants/poll");
}
} // namespace

TEST_CASE("account sign-in: a code to show, polls while waiting, then the activation",
          "[account]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto& m = w.machine();
    auto f = m.format();
    const std::string code = signingIn(w, *f);
    const auto in = (*f)->accountSignIn();
    CHECK(code == "KQ7-4M2");
    CHECK(in->verificationUriComplete == "https://portal.example.com/activate?code=" + code);
    CHECK(in->expiresAtUnix == w.server.nowUnixSeconds() + 900);
    CHECK((*f)->nextTickUnix() == w.server.nowUnixSeconds() + 5);

    (*f)->tick(w.ms); // not due yet
    CHECK(polls(w.api) == 0);
    w.pass(5);
    Outcome out = (*f)->tick(w.ms);
    CHECK(out.kind == Outcome::Kind::Waiting);
    CHECK(out.accountSignIn);
    CHECK(polls(w.api) == 1);
    CHECK(f->state() == S::Unlicensed);

    w.api.approveGrant(code, "SERIAL-1");
    w.pass(5);
    out = (*f)->tick(w.ms);
    CHECK(out.kind == Outcome::Kind::Ok);
    CHECK(out.accountSignIn);
    CHECK(f->state() == S::Licensed);
    CHECK_FALSE((*f)->accountSignIn());
    const auto file = decodeLicenseCache(*m.file->blob);
    REQUIRE(file);
    CHECK(file->credential.rfind("agdc_", 0) == 0);
    CHECK(file->licenseId == (*f)->licenseId());

    w.run(*f, kHour); // nothing more to poll
    CHECK(polls(w.api) == 2);
}

// A poll is due at almost every tick, and a floating seat ends long before a code does.
TEST_CASE("account sign-in: while it waits, the seat in use is renewed and the file read",
          "[account]") {
    World w;
    w.api.addLicense("SERIAL-1", true);
    auto& m = w.machine();
    auto f = m.format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    REQUIRE(f->state() == S::FloatingLeased);
    const auto leasedUntil = (*f)->claims()->leaseUntil;
    REQUIRE((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    w.run(*f, 800, 5); // as its controller would: when the next poll is due
    CHECK(polls(w.api) > 100);
    CHECK((*f)->accountSignIn());
    CHECK(f->state() == S::FloatingLeased);
    CHECK((*f)->claims()->leaseUntil > leasedUntil);

    m.file->blob.reset(); // another format removed the licence
    w.pass(5);
    (*f)->tick(w.ms);
    CHECK(f->state() == S::Unlicensed);
}

TEST_CASE("account sign-in: denied in the browser, or expired, it stops", "[account]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    const std::string code = signingIn(w, *f);
    w.api.denyGrant(code);
    w.pass(5);
    Outcome out = (*f)->tick(w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(out.code == "ACCESS_DENIED");
    CHECK_FALSE((*f)->accountSignIn());
    CHECK(f->state() == S::Unlicensed);

    REQUIRE((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    w.api.down = true; // offline for the whole grant: it keeps trying, then gives up
    w.run(*f, 15 * kMinute, 5);
    out = (*f)->tick(w.ms);
    CHECK_FALSE((*f)->accountSignIn());
    CHECK(f->state() == S::Unlicensed);
}

TEST_CASE("account sign-in: offline for a while, it keeps polling and still activates",
          "[account]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    const std::string code = signingIn(w, *f);
    w.api.down = true;
    w.pass(5);
    CHECK((*f)->tick(w.ms).kind == Outcome::Kind::Unreachable);
    CHECK((*f)->accountSignIn());
    w.api.down = false;
    w.api.approveGrant(code, "SERIAL-1");
    w.pass(5);
    CHECK((*f)->tick(w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("account sign-in: a full licence answers its refusal, and the grant ends", "[account]") {
    World w;
    auto& lic = w.api.addLicense("SERIAL-1");
    lic.maxActivations = 0;
    auto f = w.machine().format();
    const std::string code = signingIn(w, *f);
    w.api.approveGrant(code, "SERIAL-1");
    w.pass(5);
    const Outcome out = (*f)->tick(w.ms);
    CHECK(out.kind == Outcome::Kind::Denied);
    CHECK(out.code == "TOO_MANY_ACTIVATIONS");
    CHECK_FALSE((*f)->accountSignIn());
    CHECK(f->state() == S::Unlicensed);
}

TEST_CASE("account sign-in: cancelled, the code ends at the server and nothing is polled",
          "[account]") {
    World w;
    auto f = w.machine().format();
    const std::string code = signingIn(w, *f);
    CHECK_FALSE(w.api.grantEnded(code));
    (*f)->cancelAccountSignIn();
    CHECK(w.api.calls("/device_grants/cancel") == 1);
    CHECK(w.api.grantEnded(code));
    w.run(*f, 10 * kMinute, 5);
    CHECK(polls(w.api) == 0);
    CHECK_FALSE((*f)->accountSignIn());
    (*f)->cancelAccountSignIn(); // nothing in progress: nothing to tell
    CHECK(w.api.calls("/device_grants/cancel") == 1);
}

TEST_CASE("account sign-in: a new code ends the one it replaces", "[account]") {
    World w;
    auto f = w.machine().format();
    const std::string first = signingIn(w, *f);
    REQUIRE((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    const std::string second = (*f)->accountSignIn()->userCode;
    CHECK(second != first);
    CHECK(w.api.grantEnded(first));
    CHECK_FALSE(w.api.grantEnded(second));
}

TEST_CASE("account sign-in: a grant answer that isn't one shows no code", "[account]") {
    World w;
    auto f = w.machine().format();
    (*f)->load(w.ms);
    // Both links changed alike, so only the shape of a page can refuse them.
    for (const std::string& bad :
         {std::string("javascript:alert(1)//"), std::string("file:///etc/"),
          std::string("https://ok/ x"), std::string("https://ok/$(id)/"),
          std::string("https://ok/`id`/")}) {
        w.api.tamper = [&](std::string& body) {
            const std::string base = "https://portal.example.com/";
            for (auto at = body.find(base); at != std::string::npos;
                 at = body.find(base, at + bad.size())) {
                body.replace(at, base.size(), bad);
            }
        };
        CHECK((*f)->beginAccountSignIn(w.ms).kind == Outcome::Kind::Unreachable);
        CHECK_FALSE((*f)->accountSignIn());
    }
}

namespace {
/// The API, with every request taking seconds of the machine's clock.
class SlowApi final : public afterglow::Transport {
  public:
    SlowApi(FakeApi& api, FakeClock& clock, std::int64_t seconds)
        : api_(api), clock_(clock), seconds_(seconds) {}
    afterglow::HttpResponse send(const afterglow::HttpRequest& r) override {
        clock_.advance(seconds_);
        return api_.send(r);
    }

  private:
    FakeApi& api_;
    FakeClock& clock_;
    std::int64_t seconds_;
};
} // namespace

TEST_CASE("account sign-in: the next poll counts from the answer, not the question", "[account]") {
    World w;
    auto& m = w.machine();
    SlowApi slow(w.api, m.clock, 3);
    MemoryStorage storage(m.file);
    FakeFingerprint fingerprint(m.machineId);
    CountingEntropy entropy;
    afterglow::Licensing l(w.api.config(), afterglow::LicensingPorts{slow, storage, m.lock, m.clock,
                                                                     fingerprint, entropy});
    l.load(w.ms);
    REQUIRE(l.beginAccountSignIn(w.ms).kind == Outcome::Kind::Waiting);
    m.clock.advance(5);
    const Outcome out = l.tick(w.ms);
    REQUIRE(out.kind == Outcome::Kind::Waiting);
    CHECK(l.nextTickUnix() ==
          m.clock.nowUnixSeconds() + 5); // after the 3-second reply, not before it
}

TEST_CASE("account sign-in: an approval whose token doesn't verify ends it, saying so",
          "[account]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    const std::string code = signingIn(w, *f);
    w.api.approveGrant(code, "SERIAL-1");
    w.api.tamper = [](std::string& body) { // a token that cannot verify
        if (const auto at = body.find("\"token\":\""); at != std::string::npos) {
            body.replace(at + 9, 4, "xxxx");
        }
    };
    w.pass(5);
    const Outcome out = (*f)->tick(w.ms);
    CHECK(out.kind == Outcome::Kind::Failed);
    CHECK(out.code == afterglow::outcome::kNotTrusted);
    CHECK_FALSE((*f)->accountSignIn());
    CHECK(f->state() == S::Unlicensed);
    w.run(*f, kMinute, 5);
    CHECK(polls(w.api) == 1); // not polled again into "expired"
}

// A hotel's or a cafe's network answers every request with its own sign-in page, often with
// a 200. That is no answer about the grant: the code stays on screen and the polls go on.
TEST_CASE("account: a page that is not the server's does not end the sign-in", "[account]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    const std::string code = signingIn(w, *f);
    for (const char* page : {"<html><body>Sign in to the Wi-Fi</body></html>", "",
                             R"({"portal":"https://wifi.example/login"})", R"({"token":17})"}) {
        INFO(page);
        w.api.inTheWay = afterglow::HttpResponse{200, page};
        w.pass(5);
        const Outcome out = (*f)->tick(w.ms);
        CHECK(out.kind == Outcome::Kind::Unreachable);
        CHECK(out.code.empty());
        CHECK((*f)->accountSignIn());
    }
    w.api.inTheWay.reset(); // through the portal
    w.api.approveGrant(code, "SERIAL-1");
    w.pass(5);
    CHECK((*f)->tick(w.ms).kind == Outcome::Kind::Ok);
    CHECK(f->state() == S::Licensed);
}
