// The licence folder on Windows: the user's local app data folder, never the environment's.
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "child_windows.hpp"
#include "temp_dir.hpp"

#include <fstream>
#include <string>

using afterglow::platform::licenseDirectory;

namespace {

constexpr const char* kAccount = "acc_01jdq8m5x3t0b6s8m4w2c9v7ra";
constexpr const char* kProduct = "prd_01jdq8m5x3t0b6s8m4w2c9v7ra";

/// Home, licence folder and %LOCALAPPDATA%, one a line: what printPathsMain reports.
std::string paths(const std::string& home, const std::string& dir, const std::wstring& local) {
    return home + "\n" + dir + "\n" + narrow(local) + "\n";
}

/// What a child started with this environment block (null: ours) reports.
std::string pathsInChild(const std::wstring* environment) {
    const Child child = startSelf({widen(kPrintPathsFlag)}, environment);
    REQUIRE(child.process != nullptr);
    const std::string out = readToEnd(child.output);
    ::WaitForSingleObject(child.process, INFINITE);
    ::CloseHandle(child.process);
    ::CloseHandle(child.output);
    return out;
}

} // namespace

int printPathsMain() {
    const auto home = afterglow::platform::realHome();
    const auto dir = licenseDirectory(kAccount, kProduct);
    const std::string out =
        paths(home ? *home : "<none>", dir ? *dir : "<none>", getEnv(L"LOCALAPPDATA"));
    DWORD written = 0;
    ::WriteFile(::GetStdHandle(STD_OUTPUT_HANDLE), out.data(), static_cast<DWORD>(out.size()),
                &written, nullptr);
    return 0;
}

TEST_CASE("the home folder is the user's profile", "[paths]") {
    const auto home = afterglow::platform::realHome();
    REQUIRE(home);
    // In an ordinary session the environment agrees with the user's account.
    CHECK(*home == narrow(getEnv(L"USERPROFILE")));
}

TEST_CASE("the licence folder is in the local app data folder", "[paths]") {
    const auto dir = licenseDirectory(kAccount, kProduct);
    REQUIRE(dir);
    CHECK(*dir == narrow(getEnv(L"LOCALAPPDATA")) + "\\Afterglow\\" + kAccount + "\\" + kProduct);
    CHECK(dir->find('/') == std::string::npos);
}

// In a fresh process, so nothing cached by an earlier call can hide what the environment does.
TEST_CASE("the licence folder ignores the environment a host starts it with", "[paths]") {
    const auto home = afterglow::platform::realHome();
    const auto dir = licenseDirectory(kAccount, kProduct);
    REQUIRE(home);
    REQUIRE(dir);
    // A child with this environment reports as this process would.
    CHECK(pathsInChild(nullptr) == paths(*home, *dir, getEnv(L"LOCALAPPDATA")));
    const std::wstring env = environmentWith({{L"LOCALAPPDATA", L"C:\\Sandbox\\Local"},
                                              {L"APPDATA", L"C:\\Sandbox\\Roaming"},
                                              {L"USERPROFILE", L"C:\\Sandbox"},
                                              {L"HOMEDRIVE", L"D:"},
                                              {L"HOMEPATH", L"\\Sandbox"}});
    // Its own %LOCALAPPDATA% shows it got the sandbox's environment; its folders did not move.
    CHECK(pathsInChild(&env) == paths(*home, *dir, L"C:\\Sandbox\\Local"));
}

TEST_CASE("the licence file and lock sit in the folder, with Windows separators", "[paths]") {
    CHECK(afterglow::platform::licenseFile("C:\\a") == "C:\\a\\license.agl");
    CHECK(afterglow::platform::lockFile("C:\\a") == "C:\\a\\license.lock");
}

TEST_CASE("a licence folder under a name in any script works", "[paths]") {
    const TempDir tmp;
    // "Zoe" with a diaeresis and two kanji, in UTF-8: the ANSI calls could not name it.
    const std::string dir = tmp.path() + "\\Zo\xC3\xAB \xE6\x97\xA5\xE6\x9C\xAC\\acc_1\\prd_1";
    REQUIRE(afterglow::platform::makeLicenseDirectory(dir));
    CHECK(std::filesystem::is_directory(fsPath(dir)));
    CHECK(afterglow::platform::makeLicenseDirectory(dir)); // already there
    afterglow::platform::FileStorage storage(dir);
    REQUIRE(storage.write("licence"));
    CHECK(storage.read().blob == "licence");
    CHECK(std::filesystem::is_regular_file(fsPath(afterglow::platform::licenseFile(dir))));
    std::ofstream(fsPath(tmp.path() + "\\file")) << "x";
    CHECK_FALSE(afterglow::platform::makeLicenseDirectory(tmp.path() + "\\file\\sub"));
}
