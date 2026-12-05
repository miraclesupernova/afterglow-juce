// The client API's JSON: what the reader accepts and refuses, and the quoter's round trip.
#include "json.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using afterglow::detail::jsonQuote;
using afterglow::detail::JsonValue;
using afterglow::detail::parseJson;

TEST_CASE("json: an API answer, with members the SDK does not know", "[json]") {
    const auto doc = parseJson(" {\"valid\":true,\"code\":\"VALID\",\"n\":-1.5e+3,"
                               "\"list\":[1,\"a\",null,{}],\"error\":{\"code\":\"X\"}} \n");
    REQUIRE(doc);
    CHECK(doc->type == JsonValue::Type::Object);
    CHECK(doc->member("valid")->boolean);
    CHECK(doc->stringMember("code") == std::string("VALID"));
    CHECK(doc->member("n")->text == "-1.5e+3");
    CHECK(doc->member("list")->items.size() == 4);
    CHECK(doc->member("error")->stringMember("code") == std::string("X"));
    CHECK_FALSE(doc->stringMember("valid")); // not a string
    CHECK_FALSE(doc->stringMember("absent"));
    CHECK(doc->member("absent") == nullptr);
    for (const char* ok : {"0", "-0", "1.0", "1E5", "1e-5", "[]", "\"\"", "null", "false"}) {
        INFO(ok);
        CHECK(parseJson(ok));
    }
}

TEST_CASE("json: escapes decode to UTF-8, surrogate pairs included", "[json]") {
    const auto doc = parseJson(R"("q\" b\\ s\/ \b\f\n\r\t \u00e9 \u20AC \ud83c\udfb9")");
    REQUIRE(doc);
    CHECK(doc->text == "q\" b\\ s/ \b\f\n\r\t \xc3\xa9 \xe2\x82\xac \xf0\x9f\x8e\xb9");
    CHECK(parseJson("\"na\xc3\xafve\"")->text == "na\xc3\xafve"); // raw UTF-8 passes
}

TEST_CASE("json: what two readers could disagree on is refused", "[json]") {
    for (const char* bad : {
             "",
             " ",
             "{",
             "{\"a\":1,\"a\":2}",
             "{\"a\":1} x",
             "{\"a\":1}{}",
             "[1,]",
             "{,}",
             "{\"a\"}",
             "{\"a\":}",
             "{a:1}",
             "'a'",
             "\"a",
             "\"a\nb\"",
             "\"\\x\"",
             "\"\\u12\"",
             "\"\\u12G4\"",
             "\"\\ud83c\"",
             "\"\\udfb9\"",
             "\"\\ud83c\\u0041\"",
             "\"\\ud83cx\"",
             "01",
             "1.",
             ".5",
             "-",
             "+1",
             "1e",
             "1e+",
             "tr",
             "nul",
             "True",
             "[1 2]",
         }) {
        INFO(bad);
        CHECK_FALSE(parseJson(bad));
    }
    std::string deep;
    for (int i = 0; i <= afterglow::detail::kMaxJsonDepth; ++i) {
        deep = "[" + deep + "]";
    }
    CHECK(parseJson(deep)); // kMaxJsonDepth levels below the top
    CHECK_FALSE(parseJson("[" + deep + "]"));
}

TEST_CASE("json: the quoter escapes what JSON needs and nothing else", "[json]") {
    CHECK(jsonQuote("ab-CD_12") == "\"ab-CD_12\"");
    // Outside CHECK: MSVC's traditional preprocessor cannot stringize a raw string holding a
    // backslash (C2017), and CHECK stringizes its argument.
    const std::string quoted = R"("a\"b\\c")";
    const std::string controls = R"("\u0001\u000a\u001f\u007f")";
    CHECK(jsonQuote("a\"b\\c") == quoted);
    CHECK(jsonQuote(std::string("\x01\n\x1f\x7f", 4)) == controls);
    for (const std::string& s :
         {std::string("serial \"quoted\" \\ back"), std::string("\t\r\n"),
          std::string("na\xc3\xafve \xf0\x9f\x8e\xb9"), std::string("nul\0in", 6)}) {
        const auto back = parseJson(jsonQuote(s));
        REQUIRE(back);
        CHECK(back->text == s);
    }
}
