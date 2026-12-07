// Serial parsing tests. The table cases are read from vectors/serials.tsv, which the
// server's tests generate, so both implementations are checked against the same data.
#include "afterglow/serial.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <string>
#include <vector>

using afterglow::parseSerial;
using afterglow::SerialError;
using afterglow::SerialFormat;

namespace {

struct Vector {
    std::string input;
    std::string expected; // canonical form, or "ERROR"
};

std::string unescape(std::string s) {
    const auto replaceAll = [&s](const std::string& from, const std::string& to) {
        for (auto pos = s.find(from); pos != std::string::npos;
             pos = s.find(from, pos + to.size())) {
            s.replace(pos, from.size(), to);
        }
    };
    replaceAll("<NBSP>", "\xC2\xA0");
    replaceAll("<TAB>", "\t");
    replaceAll("<CR>", "\r");
    replaceAll("<LF>", "\n");
    replaceAll("<VT>", "\v");
    replaceAll("<FF>", "\f");
    return s;
}

std::vector<Vector> loadVectors() {
    std::ifstream file(AFTERGLOW_VECTORS_DIR "/serials.tsv");
    REQUIRE(file.is_open());
    std::vector<Vector> out;
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const auto tab = line.rfind('\t');
        REQUIRE(tab != std::string::npos);
        out.push_back({unescape(line.substr(0, tab)), line.substr(tab + 1)});
    }
    return out;
}

} // namespace

TEST_CASE("check symbol matches the fixed vectors", "[serial]") {
    struct Row {
        const char* payload;
        char check;
    };
    const Row rows[] = {
        {"0000000000000000000", '0'}, {"1000000000000000000", '6'}, {"ZZZZZZZZZZZZZZZZZZZ", 'T'},
        {"ABCDEFGHJKMNPQRSTVW", 'R'}, {"7K3M9P2QX4RT8VW1HJ6", 'W'},
    };
    for (const auto& row : rows) {
        CAPTURE(row.payload);
        CHECK(afterglow::serialCheckSymbol(row.payload) == row.check);
    }
    CHECK(afterglow::serialCheckSymbol("SHORT") == '\0');
    CHECK(afterglow::serialCheckSymbol("UUUUUUUUUUUUUUUUUUU") == '\0');
}

TEST_CASE("parseSerial agrees with the server on every shared vector", "[serial][vectors]") {
    const auto vectors = loadVectors();
    REQUIRE(vectors.size() >= 10);
    for (const auto& v : vectors) {
        CAPTURE(v.input);
        const auto parsed = parseSerial(v.input);
        if (v.expected == "ERROR") {
            CHECK_FALSE(parsed.ok());
            CHECK(parsed.canonical.empty());
        } else {
            CHECK(parsed.ok());
            CHECK(parsed.canonical == v.expected);
        }
    }
}

TEST_CASE("every single typo and neighbour swap is caught", "[serial]") {
    const std::string valid = "7K3M9P2QX4RT8VW1HJ6W";
    const std::string alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    for (std::size_t i = 0; i < valid.size(); ++i) {
        for (const char c : alphabet) {
            if (c == valid[i]) {
                continue;
            }
            std::string typo = valid;
            typo[i] = c;
            CHECK(parseSerial("AGW-" + typo).error == SerialError::CheckMismatch);
        }
        if (i + 1 < valid.size() && valid[i] != valid[i + 1]) {
            std::string swapped = valid;
            std::swap(swapped[i], swapped[i + 1]);
            CHECK(parseSerial("AGW-" + swapped).error == SerialError::CheckMismatch);
        }
    }
}

TEST_CASE("error kinds are specific", "[serial]") {
    CHECK(parseSerial("   ").error == SerialError::Empty);
    CHECK(parseSerial("AGW-7K3M9-P2QX4-RT8VW-1HJ6").error == SerialError::BadLength);
    CHECK(parseSerial("AGW-7K3M9-P2QX4-RT8VW-1HJ6U").error == SerialError::BadCharacter);
    CHECK(parseSerial("AGW-7K3M9-P2QX4-RT8VW-1HJ6T").error == SerialError::CheckMismatch);
}

TEST_CASE("legacy serials are opaque and only trimmed", "[serial]") {
    const auto parsed = parseSerial("  ABCD-1234-legacy-key  ");
    CHECK(parsed.ok());
    CHECK(parsed.format == SerialFormat::Legacy);
    CHECK(parsed.canonical == std::string("ABCD-1234-legacy-key"));
}
