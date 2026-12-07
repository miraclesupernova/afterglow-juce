// The claims reader: the vectors cover the server's refusals; these pin the edges of the
// JSON grammar the vectors do not reach.
#include "claims_json.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using afterglow::detail::parseClaims;

namespace {
const std::string kRequired =
    R"("iss":"afterglow","sub":"lic_1","prd":"prd_1","aud":"acc_1","mode":"live","dev":"agd1_1",)"
    R"("nonce":"n","valid":true,"code":"VALID","iat":1,"validated_at":1,"exp":2)";

std::string object(const std::string& extra = "") {
    return "{" + kRequired + extra + "}";
}
} // namespace

TEST_CASE("claims: the required set parses, with optional claims", "[claims]") {
    const auto c =
        parseClaims(object(R"(,"lease_until":5,"trial":true,"ent":"a b","max_major":3)"));
    REQUIRE(c);
    CHECK(c->sub == "lic_1");
    CHECK(c->valid);
    CHECK(c->exp == 2);
    CHECK(c->leaseUntil == 5);
    CHECK(c->trial);
    CHECK_FALSE(c->offline);
    CHECK(c->ent == "a b");
    CHECK(c->maxMajor == 3);
}

TEST_CASE("claims: a subscription's, paid through a date or owned", "[claims]") {
    const auto paid = parseClaims(object(R"(,"subscription":true,"paid_through":1800000000)"));
    REQUIRE(paid);
    CHECK(paid->subscription);
    CHECK(paid->paidThrough == 1800000000);
    CHECK_FALSE(paid->owned);
    const auto owned = parseClaims(object(R"(,"subscription":true,"owned":true)"));
    REQUIRE(owned);
    CHECK(owned->owned);
    CHECK(owned->paidThrough == 0);
    const auto plain = parseClaims(object());
    REQUIRE(plain);
    CHECK_FALSE(plain->subscription);
    const auto grace =
        parseClaims(object(R"(,"subscription":true,"paid_through":5,"grace_until":9)"));
    REQUIRE(grace);
    CHECK(grace->graceUntil == 9);
    CHECK_FALSE(parseClaims(object(R"(,"grace_until":"9")")));
    const auto trial = parseClaims(object(R"(,"trial":true,"trial_until":11)"));
    REQUIRE(trial);
    CHECK(trial->trialUntil == 11);
    CHECK(trial->owned == false); // its own field, not its neighbour's
    CHECK_FALSE(parseClaims(object(R"(,"trial_until":"11")")));
    CHECK_FALSE(parseClaims(object(R"(,"owned":"true")")));
    CHECK_FALSE(parseClaims(object(R"(,"paid_through":true)")));
}

TEST_CASE("claims: spaces between tokens are JSON, after the object they are not", "[claims]") {
    CHECK(parseClaims(" { " + kRequired + " } ").has_value() == false);
    CHECK(parseClaims(" {" + kRequired + "}"));
    CHECK(parseClaims(R"({ "iss" : "afterglow" , )" + kRequired.substr(18) + " }"));
}

TEST_CASE("claims: integers are plain and in range", "[claims]") {
    CHECK(parseClaims(object(R"(,"max_major":-0)")));
    CHECK(parseClaims(object(R"(,"lease_until":9223372036854775807)")));
    CHECK(parseClaims(object(R"(,"lease_until":-9223372036854775808)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":9223372036854775808)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":-9223372036854775809)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":1.0)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":1e3)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":01)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":-)")));
    CHECK_FALSE(parseClaims(object(R"(,"lease_until":"5")")));
}

TEST_CASE("claims: no nesting, no null, no stray commas", "[claims]") {
    CHECK_FALSE(parseClaims(object(R"(,"ent":{})")));
    CHECK_FALSE(parseClaims(object(R"(,"ent":["a"])")));
    CHECK_FALSE(parseClaims(object(R"(,"ent":null)")));
    CHECK_FALSE(parseClaims(object(",")));
    CHECK_FALSE(parseClaims("{," + kRequired + "}"));
    CHECK_FALSE(parseClaims("{}"));
    CHECK_FALSE(parseClaims(""));
    CHECK_FALSE(parseClaims("{" + kRequired));
    CHECK_FALSE(parseClaims(object(R"(,"trial":TRUE)")));
}

// Rule 4a: a later server's claims reach shipped plugins. One that only informs is ignored;
// one listed in crit must be understood, or the token is refused.
TEST_CASE("claims: an unknown claim is ignored, whatever its JSON value", "[claims]") {
    const auto c =
        parseClaims(object(R"(,"future":true,"f_num":-1.5e+3,"f_null":null,"f_arr":[1,"a",[],{}],)"
                           R"("f_obj":{"a":{"b":[true,false]},"a":0},"Trial":true,"DEV":"x")"));
    REQUIRE(c);
    CHECK_FALSE(c->trial); // a near-miss spelling is another claim, not trial
    CHECK(c->dev == "agd1_1");
    CHECK(parseClaims(object(R"(,"f":[[[[[[[[1]]]]]]]])")));
    CHECK_FALSE(parseClaims(object(R"(,"f":[[[[[[[[[1]]]]]]]]])"))); // nine deep
    CHECK_FALSE(parseClaims(object(R"(,"f":1,"f":1)")));             // repeated
    for (const char* bad : {"01", "1.", ".5", "-", "+1", "1e", "[1,]", "{\"a\"}", "{1:2}", "nul",
                            "[", "{\"a\":1,}"}) {
        INFO(bad);
        CHECK_FALSE(parseClaims(object(std::string(R"(,"f":)") + bad)));
    }
}

TEST_CASE("claims: crit names claims that must be understood", "[claims]") {
    const auto known = parseClaims(object(R"(,"crit":["trial","exp"],"trial":true,"f":1)"));
    REQUIRE(known);
    CHECK(known->trial);
    CHECK(parseClaims(R"({"crit":["valid"],)" + kRequired + "}")); // before what it names
    CHECK_FALSE(parseClaims(object(R"(,"crit":["future"],"future":true)")));
    CHECK_FALSE(parseClaims(object(R"(,"crit":["valid","future"],"future":true)")));
    for (const char* bad : {R"("valid")", "[]", "null", "[1]", R"(["valid","valid"])",
                            R"(["trial"])", R"(["crit"])", R"(["valid",])", "{}"}) {
        INFO(bad);
        CHECK_FALSE(parseClaims(object(std::string(R"(,"crit":)") + bad)));
    }
    CHECK_FALSE(parseClaims(object(R"(,"crit":["valid"],"crit":["valid"])")));
}
