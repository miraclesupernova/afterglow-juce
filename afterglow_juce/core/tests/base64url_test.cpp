// Strict base64url: one encoding per byte string: no padding, zero trailing bits.
#include "base64url.hpp"

#include <catch2/catch_test_macros.hpp>

using afterglow::detail::base64Encode;
using afterglow::detail::base64urlDecode;

TEST_CASE("base64url decodes the RFC 4648 vectors without padding", "[base64url]") {
    CHECK(base64urlDecode("") == std::string());
    CHECK(base64urlDecode("Zg") == std::string("f"));
    CHECK(base64urlDecode("Zm8") == std::string("fo"));
    CHECK(base64urlDecode("Zm9v") == std::string("foo"));
    CHECK(base64urlDecode("Zm9vYg") == std::string("foob"));
    CHECK(base64urlDecode("Zm9vYmE") == std::string("fooba"));
    CHECK(base64urlDecode("Zm9vYmFy") == std::string("foobar"));
    CHECK(base64urlDecode("-_8") == std::string("\xfb\xff"));
}

TEST_CASE("base64url refuses every second spelling", "[base64url]") {
    CHECK_FALSE(base64urlDecode("Zg=="));  // padding
    CHECK_FALSE(base64urlDecode("Zh"));    // non-zero trailing bits
    CHECK_FALSE(base64urlDecode("Zm9"));   // fine length, Zm9 -> "fo" needs 9's low bits zero
    CHECK_FALSE(base64urlDecode("Z"));     // a length of 1 mod 4
    CHECK_FALSE(base64urlDecode("A"));     // the same, even with its six bits zero
    CHECK_FALSE(base64urlDecode("Zm9vA")); // the same, after whole groups
    CHECK_FALSE(base64urlDecode("+/8"));   // standard alphabet
    CHECK_FALSE(base64urlDecode("Zm 9v")); // whitespace
}

TEST_CASE("base64 encodes standard and padded, as RFC 4648 section 10's vectors", "[base64url]") {
    CHECK(base64Encode("") == "");
    CHECK(base64Encode("f") == "Zg==");
    CHECK(base64Encode("fo") == "Zm8=");
    CHECK(base64Encode("foo") == "Zm9v");
    CHECK(base64Encode("foob") == "Zm9vYg==");
    CHECK(base64Encode("fooba") == "Zm9vYmE=");
    CHECK(base64Encode("foobar") == "Zm9vYmFy");
    CHECK(base64Encode("\xfb\xff") == "+/8="); // the two characters base64url spells -_
    CHECK(base64Encode(std::string("\0\xef\xbb\xbf", 4)) == "AO+7vw=="); // a NUL and a BOM
}
