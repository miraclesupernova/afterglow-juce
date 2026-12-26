// A user's message to the seller: what is sent, cleaned as the server cleans it, and what each
// answer means.
#include "afterglow/feedback.hpp"
#include "afterglow/version.hpp"
#include "fakes.hpp"
#include "json.hpp"
#include "vectors.hpp"

#include <catch2/catch_test_macros.hpp>
#include <regex>
#include <set>
#include <string>
#include <vector>

using namespace afterglow;
using namespace afterglow::test;
using Kind = FeedbackAnswer::Kind;

namespace {

/// Answers every request as told, and keeps them.
class Scripted final : public Transport {
  public:
    HttpResponse answer{202, "{\"received\":true}"};
    std::vector<HttpRequest> sent;
    HttpResponse send(const HttpRequest& r) override {
        sent.push_back(r);
        return answer;
    }
};

ApiConfig config() {
    ApiConfig c;
    c.accountId = "acc_1";
    c.productId = "prd_1abc";
    c.publishableKey = "agpk_test_abc";
    return c;
}

Feedback message(std::string text) {
    Feedback f;
    f.submissionId = "0f8fad5b-d9cb-469f-a165-70867728950e";
    f.message = std::move(text);
    f.from = {"Mira's MacBook", "macOS 15.2", "REAPER", "VST3", "1.4.2"};
    return f;
}

HttpResponse error(int status, const std::string& code) {
    return {status, "{\"error\":{\"code\":\"" + code + "\",\"message\":\"no\"}}"};
}

} // namespace

TEST_CASE("feedback: the request", "[feedback]") {
    Scripted server;
    CountingEntropy entropy;
    Feedback f = message("The \"preset\" menu\ncloses \xF0\x9F\x8E\xB9");
    f.email = "mira@example.com";
    CHECK(sendFeedback(server, entropy, config(), f).kind == Kind::Received);
    REQUIRE(server.sent.size() == 1);
    const HttpRequest& r = server.sent[0];
    CHECK(r.method == "POST");
    CHECK(r.path == "/v1/client/feedback");
    CHECK(r.headers.at("Authorization") == "Bearer agpk_test_abc");
    CHECK(r.headers.at("Content-Type") == "application/json");
    CHECK(r.headers.count(std::string(kRequestIdHeader)) == 1);
    CHECK(r.headers.at(std::string(kSdkVersionHeader)) == kSdkVersion);

    const auto doc = detail::parseJson(r.body);
    REQUIRE(doc);
    // The API refuses a field it doesn't know, so nothing more than these.
    std::set<std::string> names;
    for (const auto& [name, value] : doc->members) {
        names.insert(name);
    }
    CHECK(names == std::set<std::string>{"submission_id", "product_id", "kind", "message", "email",
                                         "context"});
    CHECK(doc->stringMember("submission_id") == f.submissionId);
    CHECK(doc->stringMember("product_id") == "prd_1abc");
    CHECK(doc->stringMember("kind") == "bug");
    CHECK(doc->stringMember("message") == f.message);
    CHECK(doc->stringMember("email") == "mira@example.com");
    const auto* context = doc->member("context");
    REQUIRE(context != nullptr);
    CHECK(context->members.size() == 4);
    CHECK(context->stringMember("app_version") == "1.4.2");
    CHECK(context->stringMember("format") == "VST3");
    CHECK(context->stringMember("host") == "REAPER");
    CHECK(context->stringMember("os") == "macOS 15.2");
    CHECK(r.body.find("MacBook") == std::string::npos); // the computer's name can be personal
}

TEST_CASE("feedback: only what there is, and never too long", "[feedback]") {
    Scripted server;
    CountingEntropy entropy;
    Feedback f = message("An idea");
    f.kind = FeedbackKind::Idea;
    f.from = {};
    (void)sendFeedback(server, entropy, config(), f);
    auto doc = detail::parseJson(server.sent.back().body);
    REQUIRE(doc);
    CHECK(doc->stringMember("kind") == "idea");
    CHECK(doc->member("email") == nullptr);
    CHECK(doc->member("context") == nullptr);

    // A host's name can be anything: one line, at most 100 characters, none cut in half.
    std::string piano;
    for (int i = 0; i < 150; ++i) {
        piano += "\xF0\x9F\x8E\xB9";
    }
    f.from.host = piano;
    f.from.format = "  Live\n\t12 \x01 Suite ";
    (void)sendFeedback(server, entropy, config(), f);
    doc = detail::parseJson(server.sent.back().body);
    REQUIRE(doc);
    REQUIRE(doc->member("context") != nullptr);
    CHECK(doc->member("context")->stringMember("host") == piano.substr(0, 400));
    CHECK(doc->member("context")->stringMember("format") == "Live 12 Suite");
}

TEST_CASE("feedback: what each answer means", "[feedback]") {
    Scripted server;
    CountingEntropy entropy;
    const auto kind = [&](HttpResponse answer) {
        server.answer = std::move(answer);
        return sendFeedback(server, entropy, config(), message("Hello")).kind;
    };
    CHECK(kind({202, ""}) == Kind::Received);
    // Not the API's: no connection, a captive portal's page, a redirect, a server error.
    CHECK(kind({0, ""}) == Kind::NoAnswer);
    CHECK(kind({200, "<html>Welcome to the hotel</html>"}) == Kind::NoAnswer);
    CHECK(kind({204, ""}) == Kind::NoAnswer);
    CHECK(kind({302, ""}) == Kind::NoAnswer);
    CHECK(kind(error(500, "INTERNAL")) == Kind::NoAnswer);
    CHECK(kind(error(503, "UNAVAILABLE")) == Kind::NoAnswer);
    CHECK(kind(error(429, "RATE_LIMITED")) == Kind::Limited);
    CHECK(kind(error(403, "FEEDBACK_NOT_ENABLED")) == Kind::Unavailable);
    CHECK(kind(error(404, "NOT_FOUND")) == Kind::Unavailable);
    CHECK(kind(error(401, "UNAUTHENTICATED")) == Kind::Unavailable);
    // A proxy or a firewall in between.
    for (const int status : {400, 403, 407, 408, 413}) {
        CHECK(kind({status, "<html>Blocked</html>"}) == Kind::NoAnswer);
    }
    CHECK(kind({429, ""}) == Kind::Limited);
    CHECK(kind(error(409, "FEEDBACK_ID_REUSED")) == Kind::IdReused);
    CHECK(kind(error(409, "SOMETHING_ELSE")) == Kind::Unavailable);
    CHECK(kind(error(422, "INVALID_EMAIL")) == Kind::BadEmail);
    CHECK(kind(error(422, "INVALID_FEEDBACK_MESSAGE")) == Kind::BadMessage);
    CHECK(kind(error(422, "INVALID_FEEDBACK_KIND")) == Kind::Unavailable);
}

TEST_CASE("feedback: a build that can't work sends nothing", "[feedback]") {
    Scripted server;
    CountingEntropy entropy;
    ApiConfig bad = config();
    bad.publishableKey = "agpk_test_x\r\nX-Evil: 1";
    CHECK(sendFeedback(server, entropy, bad, message("Hello")).kind == Kind::Unavailable);
    bad = config();
    bad.productId.clear();
    CHECK(sendFeedback(server, entropy, bad, message("Hello")).kind == Kind::Unavailable);
    CHECK(server.sent.empty());
}

TEST_CASE("feedback: text as the server stores it", "[feedback]") {
    CHECK(cleanFeedbackText("  one\r\ntwo\rthree\nfour\n\n") == "one\ntwo\nthree\nfour");
    CHECK(cleanFeedbackText("a\n\r\nb") == "a\n\nb");
    CHECK(cleanFeedbackText("a\tb") == "a\tb");
    CHECK(cleanFeedbackText(std::string("a\0b\x1B[31m\x7F", 9)) == "ab[31m");
    CHECK(cleanFeedbackText("a\xC2\x85"
                            "b") == "ab"); // a C1 control
    CHECK(cleanFeedbackText("a\xE2\x80\xAE"
                            "b\xE2\x81\xA6") == "ab"); // bidi controls
    CHECK(cleanFeedbackText("a\xE2\x80\xA8"
                            "b") == "a\nb"); // a line separator
    CHECK(cleanFeedbackText("a\xFF"
                            "b\xC3") == "a\xEF\xBF\xBD"
                                        "b\xEF\xBF\xBD");
    CHECK(cleanFeedbackText(" \t\r\n\xC2\xA0\xE3\x80\x80").empty());
    // Emoji with a joiner, Arabic, Japanese: whole.
    const std::string whole = "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x8E\xA4 "
                              "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 \xE9\x9F\xB3";
    CHECK(cleanFeedbackText(whole) == whole);
    CHECK(characterCount(whole) == 11);
    CHECK(characterCount("") == 0);
}

TEST_CASE("feedback: addresses worth a round trip", "[feedback]") {
    for (const char* good : {"a@b.co", "mira.k+news@mail.example.com", "a..b@x.org"}) {
        INFO(good);
        CHECK(looksLikeEmail(good));
    }
    for (const char* bad : {"", "mira", "mira@", "@example.com", "mira@example", "mira@.com",
                            "mira@example.com.", "a@b@c.de", "mira k@example.com",
                            "Mira <mira@example.com>", "a@x.com,b@x.com", "a@x.com\n"}) {
        INFO(bad);
        CHECK_FALSE(looksLikeEmail(bad));
    }
    // The server's rule, from the vectors both sides read.
    for (const auto& row : vectors::rows("emails.tsv", 2)) {
        INFO(row[0]);
        CHECK(looksLikeEmail(row[0]) == (row[1] == "ok"));
    }
    CHECK(looksLikeEmail(std::string(248, 'a') + "@b.com"));
    CHECK_FALSE(looksLikeEmail(std::string(249, 'a') + "@b.com"));
}

TEST_CASE("feedback: submission IDs", "[feedback]") {
    CountingEntropy entropy;
    const std::regex uuid("[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}");
    std::set<std::string> seen;
    for (int i = 0; i < 100; ++i) {
        const auto id = newSubmissionId(entropy);
        REQUIRE(id);
        CHECK(std::regex_match(*id, uuid));
        CHECK(seen.insert(*id).second);
    }
    entropy.fail = true;
    CHECK_FALSE(newSubmissionId(entropy));
}
