// A server that answers and won't check the licence for this build: one too old for it, a refusal
// this version has never heard of, a token it can't verify. The customer is told, and the licence
// lasts exactly as long as it would offline. What may be nobody's answer, or may pass, says
// nothing.
#include "afterglow/licensing.hpp"
#include "machine.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::HttpResponse;
using afterglow::Outcome;
using S = afterglow::LicenseState;
using namespace afterglow::test;

namespace {

std::unique_ptr<Format> licensed(World& w) {
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    REQUIRE((*f)->activate("SERIAL-1", w.ms).kind == Outcome::Kind::Ok);
    return f;
}

std::string error(const std::string& code) {
    return R"({"error":{"type":"invalid_request","code":")" + code + R"(","message":"no"}})";
}

/// Every token the server signs from now on is one this build can't verify.
void spoilTokens(World& w) {
    w.api.tamper = [](std::string& body) {
        if (const auto at = body.find("\"token\":\""); at != std::string::npos) {
            body.replace(at + 9, 4, "xxxx");
        }
    };
}

/// The hours a licence activated now goes on for, once the server answers like this.
int hoursLeft(const std::function<void(World&)>& from) {
    World w;
    auto f = licensed(w);
    from(w);
    int hours = 0;
    while (f->state() != S::Expired && hours < 24 * 60) {
        w.run(*f, kHour, kHour);
        ++hours;
    }
    return hours;
}

} // namespace

TEST_CASE("unserved: a check the server refuses is said once, by its code",
          "[licensing][unserved]") {
    struct Case {
        HttpResponse answer;
        std::string problem;
    };
    for (const Case& c : {Case{{426, error("CLIENT_UPGRADE_REQUIRED")}, "CLIENT_UPGRADE_REQUIRED"},
                          Case{{400, error("SCHEMA_2_RETIRED")}, "SCHEMA_2_RETIRED"},
                          Case{{404, error("NOT_FOUND")}, "NOT_FOUND"},
                          Case{{410, error("GONE_FOR_GOOD")}, "GONE_FOR_GOOD"}}) {
        INFO(c.problem);
        World w;
        auto f = licensed(w);
        w.api.inTheWay = c.answer;
        const Outcome first = (*f)->check(w.ms);
        CHECK(first.transition.showNotice);
        CHECK((*f)->serviceProblem() == c.problem);
        CHECK(f->state() == S::Licensed);
        CHECK_FALSE((*f)->check(w.ms).transition.showNotice);

        w.api.inTheWay.reset(); // the server takes it back
        (void)(*f)->check(w.ms);
        CHECK((*f)->serviceProblem().empty());
        CHECK(f->state() == S::Licensed);
    }
}

TEST_CASE("unserved: a token that doesn't verify is a problem of its own",
          "[licensing][unserved]") {
    World w;
    auto f = licensed(w);
    spoilTokens(w);
    const Outcome out = (*f)->check(w.ms);
    CHECK(out.kind == Outcome::Kind::Unreachable);
    CHECK(out.code == afterglow::outcome::kNotTrusted); // not "check your connection"
    CHECK(out.transition.showNotice);
    CHECK((*f)->serviceProblem() == afterglow::outcome::kNotTrusted);
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("unserved: an answer that may be nobody's, or may pass, says nothing",
          "[licensing][unserved]") {
    for (const HttpResponse& answer :
         {HttpResponse{0, {}}, HttpResponse{200, "<html>Sign in to the Wi-Fi</html>"},
          HttpResponse{200, "{}"}, HttpResponse{302, {}}, HttpResponse{403, "<html>Blocked</html>"},
          HttpResponse{407, {}}, HttpResponse{511, "<html>Log in</html>"},
          HttpResponse{408, error("REQUEST_TIMEOUT")}, HttpResponse{429, error("RATE_LIMITED")},
          HttpResponse{500, error("INTERNAL")}, HttpResponse{503, error("UNAVAILABLE")}}) {
        INFO(answer.status << " " << answer.body);
        World w;
        auto f = licensed(w);
        w.api.inTheWay = answer;
        CHECK_FALSE((*f)->check(w.ms).transition.showNotice);
        w.run(*f, 2 * kDay, kHour);
        CHECK((*f)->serviceProblem().empty());
    }
}

// What the customer asked for is answered on the spot; only a refusal of the build itself says
// anything about the licence they have.
TEST_CASE("unserved: a refused request of the customer's is no trouble with the licence",
          "[licensing][unserved]") {
    World w;
    auto f = licensed(w);
    w.api.inTheWay = HttpResponse{409, error("OFFLINE_FILE_HOLDS_SEAT")};
    CHECK((*f)->deactivate(w.ms).code == "OFFLINE_FILE_HOLDS_SEAT");
    CHECK((*f)->serviceProblem().empty());
    w.api.inTheWay = HttpResponse{422, error("SERIAL_MALFORMED")}; // another serial, mistyped
    const Outcome typo = (*f)->activate("SERIAL-2", w.ms);
    CHECK(typo.code == "SERIAL_MALFORMED");
    CHECK_FALSE(typo.transition.showNotice);
    CHECK((*f)->serviceProblem().empty());
    CHECK(f->state() == S::Licensed);
}

TEST_CASE("unserved: no such answer ends a licence sooner than no connection",
          "[licensing][unserved]") {
    const int offline = hoursLeft([](World& w) { w.api.inTheWay = HttpResponse{0, {}}; });
    CHECK(offline > 24 * 7);
    CHECK(hoursLeft([](World& w) {
              w.api.inTheWay = HttpResponse{426, error("CLIENT_UPGRADE_REQUIRED")};
          }) == offline);
    CHECK(hoursLeft([](World& w) {
              w.api.inTheWay = HttpResponse{400, error("SCHEMA_2_RETIRED")};
          }) == offline);
    CHECK(hoursLeft(spoilTokens) == offline);
}

TEST_CASE("unserved: Retry-After holds the plugin's own checks back, not the customer's",
          "[licensing][unserved]") {
    World w;
    auto f = licensed(w);
    w.run(*f, kDay - kHour, kHour);
    auto asked = w.api.calls("/validate");
    w.api.inTheWay = HttpResponse{503, error("UNAVAILABLE"), "3000"};
    while (w.api.calls("/validate") == asked) {
        w.run(*f, kMinute, kMinute);
    }
    ++asked;
    w.run(*f, 45 * kMinute, kMinute);
    CHECK(w.api.calls("/validate") == asked); // the usual retry would have come by now
    (void)(*f)->check(w.ms);
    CHECK(w.api.calls("/validate") == asked + 1); // the customer asked
    w.run(*f, 3 * kHour, kMinute);
    CHECK(w.api.calls("/validate") > asked + 1);
}
