// The licence folder: from the password database, never $HOME; IDs cannot escape it.
#include "afterglow/platform/paths.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <pwd.h>
#include <string>
#include <unistd.h>

using afterglow::platform::licenseDirectory;

TEST_CASE("the home folder is the password database's", "[paths]") {
    const auto home = afterglow::platform::realHome();
    REQUIRE(home);
    CHECK(*home == getpwuid(getuid())->pw_dir);
}

TEST_CASE("the licence folder ignores $HOME, as a sandbox sets it", "[paths]") {
    const std::string saved = std::getenv("HOME") != nullptr ? std::getenv("HOME") : "";
    ::setenv("HOME", "/private/var/sandbox/Containers/x/Data", 1);
    const auto dir =
        licenseDirectory("acc_01jdq8m5x3t0b6s8m4w2c9v7ra", "prd_01jdq8m5x3t0b6s8m4w2c9v7ra");
    ::setenv("HOME", saved.c_str(), 1);
    REQUIRE(dir);
    const std::string real = getpwuid(getuid())->pw_dir;
#if defined(__APPLE__)
    CHECK(*dir == real + "/Library/Application Support/Afterglow/acc_01jdq8m5x3t0b6s8m4w2c9v7ra/"
                         "prd_01jdq8m5x3t0b6s8m4w2c9v7ra");
#else
    CHECK(dir->rfind(real, 0) == 0);
#endif
}

TEST_CASE("the licence folder ignores $XDG_DATA_HOME, as Flatpak and Snap set it", "[paths]") {
    const char* was = std::getenv("XDG_DATA_HOME");
    const std::string saved = was != nullptr ? was : "";
    const auto before =
        licenseDirectory("acc_01jdq8m5x3t0b6s8m4w2c9v7ra", "prd_01jdq8m5x3t0b6s8m4w2c9v7ra");
    ::setenv("XDG_DATA_HOME", "/home/u/.var/app/com.bitwig.BitwigStudio/data", 1);
    const auto dir =
        licenseDirectory("acc_01jdq8m5x3t0b6s8m4w2c9v7ra", "prd_01jdq8m5x3t0b6s8m4w2c9v7ra");
    was != nullptr ? ::setenv("XDG_DATA_HOME", saved.c_str(), 1) : ::unsetenv("XDG_DATA_HOME");
    REQUIRE(dir);
    CHECK(dir == before);
#if !defined(__APPLE__)
    CHECK(*dir == std::string(getpwuid(getuid())->pw_dir) +
                      "/.local/share/Afterglow/acc_01jdq8m5x3t0b6s8m4w2c9v7ra/"
                      "prd_01jdq8m5x3t0b6s8m4w2c9v7ra");
#endif
}

TEST_CASE("only Afterglow IDs name a licence folder", "[paths]") {
    CHECK(licenseDirectory("acc_1", "prd_1"));
    for (const char* bad :
         {"", "acc_", "acc_../x", "acc_1/..", "ACC_1", "acc_A", "prd_1", "acc_1 "}) {
        INFO(bad);
        CHECK_FALSE(licenseDirectory(bad, "prd_1"));
    }
    for (const char* bad :
         {"", "prd_", "prd_../x", "prd_1/..", "PRD_1", "prd_A", "acc_1", "prd_1 "}) {
        INFO(bad);
        CHECK_FALSE(licenseDirectory("acc_1", bad));
    }
    CHECK(licenseDirectory("acc_" + std::string(60, 'a'), "prd_1"));
    CHECK_FALSE(licenseDirectory("acc_" + std::string(61, 'a'), "prd_1"));
}
