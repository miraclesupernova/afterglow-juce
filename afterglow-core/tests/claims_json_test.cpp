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
