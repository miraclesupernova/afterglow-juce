// A fresh temporary folder per test, removed afterwards; paths in UTF-8, as the SDK takes them.
#pragma once

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <random>
#include <string>
#include <system_error>
#include <vector>

/// A UTF-8 path as std::filesystem takes it (on Windows a plain std::string would be read in
/// the user's code page).
inline std::filesystem::path fsPath(const std::string& utf8) {
    return std::filesystem::u8path(utf8);
}

class TempDir {
  public:
    TempDir() {
        std::error_code ec;
        const auto base = std::filesystem::temp_directory_path(ec);
        REQUIRE_FALSE(ec);
        std::random_device random;
        for (int attempt = 0; attempt < 100 && path_.empty(); ++attempt) {
            const auto candidate = base / ("afterglow-test." + std::to_string(random()));
            if (std::filesystem::create_directory(candidate, ec)) {
                path_ = candidate.u8string();
            }
        }
        REQUIRE_FALSE(path_.empty());
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(fsPath(path_), ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    const std::string& path() const { return path_; }

    /// The names in the folder, sorted.
    std::vector<std::string> entries() const {
        std::vector<std::string> out;
        for (const auto& e : std::filesystem::directory_iterator(fsPath(path_))) {
            out.push_back(e.path().filename().u8string());
        }
        std::sort(out.begin(), out.end());
        return out;
    }

  private:
    std::string path_;
};
