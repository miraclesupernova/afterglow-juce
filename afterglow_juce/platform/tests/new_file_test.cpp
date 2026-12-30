// New files: made and renamed only where nothing is, a link to nothing included, and sized
// as on disk.
#include "afterglow/platform/new_file.hpp"
#include "temp_dir.hpp"
#if !defined(_WIN32)
#include "rename_new.hpp"
#endif

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using afterglow::platform::Claim;
using afterglow::platform::NewFile;
using afterglow::platform::regularFileSize;
using afterglow::platform::removeAbandoned;

namespace {

std::string slurp(const std::string& path) {
    std::ifstream in(fsPath(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void put(const std::string& path, const std::string& text) {
    std::ofstream(fsPath(path), std::ios::binary) << text;
}

/// A link at path to nothing, or false where the system won't make one (Windows, unelevated).
bool danglingLink(const std::string& path, const std::string& to) {
    std::error_code ec;
    std::filesystem::create_symlink(fsPath(to), fsPath(path), ec);
    return !ec;
}

} // namespace

TEST_CASE("new file: made, written and sized", "[newfile]") {
    TempDir dir;
    const std::string path = dir.path() + "/Meridian 1.4.0.pkg.part";
    NewFile f;
    REQUIRE(f.create(path) == Claim::Done);
    CHECK(f.write("hello ", 6));
    CHECK(f.write("world", 5));
    CHECK(f.close());
    CHECK_FALSE(f.close()); // once
    CHECK(slurp(path) == "hello world");
    CHECK(regularFileSize(path) == std::optional<std::uint64_t>(11));
}

TEST_CASE("new file: never one already there", "[newfile]") {
    TempDir dir;
    const std::string path = dir.path() + "/taken.part";
    put(path, "another writer's");
    NewFile f;
    CHECK(f.create(path) == Claim::Taken);
    CHECK_FALSE(f.write("x", 1));
    CHECK_FALSE(f.close());
    CHECK(slurp(path) == "another writer's");

    // Nor one this process made a moment ago: two writers never share a file.
    const std::string fresh = dir.path() + "/fresh.part";
    NewFile first, second;
    REQUIRE(first.create(fresh) == Claim::Done);
    CHECK(second.create(fresh) == Claim::Taken);

    std::filesystem::create_directory(fsPath(dir.path() + "/folder"));
    NewFile g;
    CHECK(g.create(dir.path() + "/folder") == Claim::Taken);
    NewFile h;
    CHECK(h.create(dir.path() + "/no such folder/x.part") == Claim::Failed);
}

TEST_CASE("new file: a link to nothing is there, and is never followed", "[newfile]") {
    TempDir dir;
    const std::string link = dir.path() + "/linked.part";
    const std::string target = dir.path() + "/target";
    if (!danglingLink(link, target)) {
        SKIP("this account can't make links");
    }
    NewFile f;
    CHECK(f.create(link) == Claim::Taken);
    CHECK_FALSE(std::filesystem::exists(fsPath(target))); // its target wasn't made
    CHECK(std::filesystem::is_symlink(fsPath(link)));
    CHECK_FALSE(regularFileSize(link).has_value()); // nor read through
}

TEST_CASE("new file: only a regular file has a size", "[newfile]") {
    TempDir dir;
    CHECK_FALSE(regularFileSize(dir.path()).has_value());
    CHECK_FALSE(regularFileSize(dir.path() + "/nothing").has_value());
    put(dir.path() + "/empty", "");
    CHECK(regularFileSize(dir.path() + "/empty") == std::optional<std::uint64_t>(0));
    const std::string target = dir.path() + "/real";
    put(target, "12345");
    if (danglingLink(dir.path() + "/link", target)) {
        CHECK_FALSE(regularFileSize(dir.path() + "/link").has_value());
    }
}

namespace {

using Rename = Claim (*)(const std::string&, const std::string&);

/// What every rename must do: take a free name, and refuse a file, a folder or a link to
/// nothing, leaving both sides as they were.
void renamesOnlyToAFreeName(Rename rename) {
    TempDir dir;
    const std::string part = dir.path() + "/Meridian.pkg.part";
    put(part, "checked");
    const std::string mine = dir.path() + "/Meridian.pkg";
    put(mine, "the customer's own");
    CHECK(rename(part, mine) == Claim::Taken);
    CHECK(slurp(mine) == "the customer's own");
    CHECK(slurp(part) == "checked");

    const std::string folder = dir.path() + "/Meridian (2).pkg";
    std::filesystem::create_directory(fsPath(folder));
    CHECK(rename(part, folder) == Claim::Taken);
    CHECK(std::filesystem::is_directory(fsPath(folder)));

    const std::string link = dir.path() + "/Meridian (3).pkg";
    if (danglingLink(link, dir.path() + "/nowhere")) {
        CHECK(rename(part, link) == Claim::Taken);
        CHECK(std::filesystem::is_symlink(fsPath(link)));
        CHECK_FALSE(std::filesystem::exists(fsPath(dir.path() + "/nowhere")));
    }

    const std::string free = dir.path() + "/Meridian (4).pkg";
    CHECK(rename(part, free) == Claim::Done);
    CHECK(slurp(free) == "checked");
    CHECK_FALSE(std::filesystem::exists(fsPath(part)));
    CHECK(rename(part, dir.path() + "/Meridian (5).pkg") == Claim::Failed); // nothing to move
}

} // namespace

TEST_CASE("new file: a rename never replaces what is there", "[newfile]") {
    renamesOnlyToAFreeName(afterglow::platform::renameNew);
}

#if !defined(_WIN32)
// The fallbacks for a file system without a no-replace rename, run here on any.
TEST_CASE("new file: the rename's fallbacks never replace what is there either", "[newfile]") {
    SECTION("a hard link") {
        renamesOnlyToAFreeName(afterglow::platform::detail::renameByLink);
    }
    SECTION("a look, then a rename") {
        renamesOnlyToAFreeName(afterglow::platform::detail::renameIfFree);
    }
}
#endif

TEST_CASE("new file: only one its process left behind is abandoned", "[newfile]") {
    TempDir dir;
    const auto old = [](const std::string& path) {
        std::filesystem::last_write_time(
            fsPath(path), std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));
    };
    const std::string left = dir.path() + "/left.part";
    put(left, "half");
    CHECK_FALSE(removeAbandoned(left, 600)); // written to a moment ago
    old(left);
    CHECK_FALSE(removeAbandoned(left, 7'200));
    CHECK(removeAbandoned(left, 600));
    CHECK_FALSE(std::filesystem::exists(fsPath(left)));
    CHECK_FALSE(removeAbandoned(left, 600)); // nothing there

    // Open in a NewFile, however long it has had no bytes.
    const std::string busy = dir.path() + "/busy.part";
    NewFile f;
    REQUIRE(f.create(busy) == Claim::Done);
    old(busy);
    CHECK_FALSE(removeAbandoned(busy, 600));
    CHECK(f.write("x", 1));
    CHECK(f.close());
    old(busy);
    CHECK(removeAbandoned(busy, 600));

    std::filesystem::create_directory(fsPath(dir.path() + "/folder"));
    old(dir.path() + "/folder");
    CHECK_FALSE(removeAbandoned(dir.path() + "/folder", 600));
    const std::string target = dir.path() + "/target";
    put(target, "the user's");
    old(target);
    if (danglingLink(dir.path() + "/link", target)) {
        CHECK_FALSE(removeAbandoned(dir.path() + "/link", 0));
        CHECK(slurp(target) == "the user's");
    }
}
