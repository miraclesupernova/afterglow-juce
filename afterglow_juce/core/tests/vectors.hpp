// Reading the shared vector files (../../vectors/*.tsv): tab-separated rows, '#' comments,
// and <TAB>, <LF>, <CR> standing for those bytes.
#pragma once

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace vectors {

inline std::string unescape(std::string s) {
    for (const auto& [from, to] : {std::pair<std::string, std::string>{"<TAB>", "\t"},
                                   {"<LF>", "\n"},
                                   {"<CR>", "\r"},
                                   {"<SOH>", "\x01"}}) {
        for (auto at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) {
            s.replace(at, from.size(), to);
        }
    }
    return s;
}

/// The rows of a vector file, each with exactly columns fields.
inline std::vector<std::vector<std::string>> rows(const std::string& file, std::size_t columns) {
    std::ifstream in(std::string(AFTERGLOW_VECTORS_DIR) + "/" + file);
    REQUIRE(in);
    std::vector<std::vector<std::string>> out;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> cols;
        std::stringstream ss(line);
        for (std::string col; std::getline(ss, col, '\t');) {
            cols.push_back(col);
        }
        // getline drops a trailing empty field: an empty last column.
        if (line.back() == '\t') {
            cols.emplace_back();
        }
        REQUIRE(cols.size() == columns);
        out.push_back(cols);
    }
    REQUIRE_FALSE(out.empty());
    return out;
}

} // namespace vectors
