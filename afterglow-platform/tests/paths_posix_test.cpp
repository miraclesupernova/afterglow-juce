// The licence folder on macOS and Linux: from the password database, never $HOME.
#include "afterglow/platform/paths.hpp"
#include "temp_dir.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <fstream>
#include <pwd.h>
#include <string>
#include <sys/stat.h>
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

TEST_CASE("the licence file and lock sit in the folder, with POSIX separators", "[paths]") {
    CHECK(afterglow::platform::licenseFile("/a/b") == "/a/b/license.agl");
    CHECK(afterglow::platform::lockFile("/a/b") == "/a/b/license.lock");
}

TEST_CASE("a licence folder is made private to the user", "[paths]") {
    const TempDir tmp;
    const std::string dir = tmp.path() + "/Afterglow/acc_1/prd_1";
    REQUIRE(afterglow::platform::makeLicenseDirectory(dir));
    struct stat st{};
    REQUIRE(::stat(dir.c_str(), &st) == 0);
    CHECK((st.st_mode & 0777) == 0700);
    CHECK(afterglow::platform::makeLicenseDirectory(dir)); // already there
    std::ofstream(tmp.path() + "/file") << "x";
    CHECK_FALSE(afterglow::platform::makeLicenseDirectory(tmp.path() + "/file/sub"));
}
