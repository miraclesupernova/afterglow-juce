// Every code the client API can answer a plugin (vectors/client_codes.tsv, written by the
// server's tests from its API description) reaches the customer in words of its own. A code
// the server gains fails here until it has a sentence: "Something went wrong (CODE)" is for
// what nobody foresaw, not for what the server documents.
#include "machine.hpp"
#include "vectors.hpp"

#include <afterglow_juce/afterglow_juce.h>
#include <catch2/catch_test_macros.hpp>
#include <set>
#include <sstream>

using afterglow::Outcome;
using afterglow::juce_adapter::outcomeMessage;
using namespace afterglow::test;

namespace {

/// Routes whose answers never reach outcomeMessage(): each has a surface of its own.
bool ownSurface(const std::string& route) {
    static const std::set<std::string> routes{
        "client-send-feedback",    // the feedback form's own words (FeedbackOutbox::Problem)
        "client-check-updates",    // the update line: an answer that isn't an offer shows nothing
        "client-appcast",          // read by an updater, not by the plugin
        "client-download",         // the update's download and its own states
        "client-download-link",    //
        "client-activate-offline", // the seller's activation page, in a browser
    };
    return routes.count(route) != 0;
}

/// Whether a row is the licence window's to word: a result code, a code of every route, or
/// one of a route the window calls.
bool windowMeets(const std::string& routes) {
    std::istringstream in(routes);
    for (std::string route; in >> route;) {
        if (!ownSurface(route)) {
            return true;
        }
    }
    return false;
}

/// Not refusals: the licence is good, or the sign-in is still waiting.
bool success(const std::string& code) {
    return code == "VALID" || code == "AUTHORIZATION_PENDING" || code == "SLOW_DOWN";
}

void worded(const Outcome& out) {
    const juce::String words = outcomeMessage(out);
    CHECK(words.isNotEmpty());
    CHECK_FALSE(words.contains("Something went wrong"));
}

} // namespace

TEST_CASE("codes: every code the server can answer has a sentence", "[words][codes]") {
    World w;
    w.api.addLicense("SERIAL-1");
    auto f = w.machine().format();
    (*f)->load(w.ms);
    int checked = 0;
    std::set<std::string> seen;
    for (const auto& row : vectors::rows("client_codes.tsv", 3)) {
        const std::string& code = row[0];
        const int status = std::stoi(row[1]);
        seen.insert(code);
        if (success(code) || !windowMeets(row[2])) {
            continue;
        }
        INFO(code << " " << status);
        // As the server sends it, through the client and the licence's state.
        w.api.denyWith.clear();
        w.api.refuseWith.reset();
        if (status == 200) {
            w.api.denyWith = code;
        } else {
            w.api.refuseWith = FakeApi::Refusal{status, code};
        }
        const Outcome out = (*f)->activate("SERIAL-1", w.ms);
        CHECK(out.kind != Outcome::Kind::Ok);
        CHECK(out.code == code);
        worded(out);
        CHECK(f->state() == afterglow::LicenseState::Unlicensed);
        // And as any other call's refusal or denial would carry it.
        for (const auto kind : {Outcome::Kind::Refused, Outcome::Kind::Denied}) {
            Outcome direct;
            direct.kind = kind;
            direct.code = code;
            worded(direct);
        }
        ++checked;
    }
    CHECK(checked >= 30); // the file was read, and the exceptions above did not swallow it
    // The codes this file's exceptions and the SDK's own handling are written for.
    for (const char* known : {"VALID", "NOT_FOUND", "RATE_LIMITED", "INVALID_API_KEY",
                              "EMAIL_INVALID", "SERIAL_MALFORMED", "UNAVAILABLE"}) {
        INFO(known);
        CHECK(seen.count(known) == 1);
    }
}

// The one sentence left for a code nobody listed still names it, for support.
TEST_CASE("codes: an unknown code is quoted", "[words][codes]") {
    Outcome o;
    o.kind = Outcome::Kind::Refused;
    o.code = "SOMETHING_NEW";
    CHECK(outcomeMessage(o) ==
          "Something went wrong (SOMETHING_NEW). Please try again, or contact the seller.");
}
