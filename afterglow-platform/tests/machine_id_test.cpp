// The machine ID adapter, checked against the operating system's own tools.
#include "afterglow/fingerprint.hpp"
#include "afterglow/platform/machine_id.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cctype>
#include <cstdio>
#include <string>

#if defined(_WIN32)
#define popen _popen
#define pclose _pclose
#endif

namespace {
std::string run(const char* command) {
    std::string out;
    if (FILE* p = ::popen(command, "r")) {
        char buf[256];
        while (std::fgets(buf, static_cast<int>(sizeof buf), p) != nullptr) {
            out += buf;
        }
        ::pclose(p);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) {
        out.pop_back();
    }
    return out;
}

#if defined(_WIN32)
/// xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx in hex digits.
bool guidShaped(const std::string& s) {
    if (s.size() != 36) {
        return false;
    }
    for (std::size_t i = 0; i < s.size(); ++i) {
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? s[i] != '-' : std::isxdigit(static_cast<unsigned char>(s[i])) == 0) {
            return false;
        }
    }
    return true;
}
#endif
} // namespace

TEST_CASE("the machine ID is the platform's, and derives a device ID", "[machine]") {
    const afterglow::platform::PlatformFingerprint fp;
    const auto id = fp.machineId();
    REQUIRE(id);
#if defined(__APPLE__)
    CHECK(fp.platformName() == afterglow::platform::kMacOS);
    CHECK(*id ==
          run("ioreg -rd1 -c IOPlatformExpertDevice | awk -F'\"' '/IOPlatformUUID/ {print $4}'"));
#elif defined(_WIN32)
    CHECK(fp.platformName() == afterglow::platform::kWindows);
    CHECK(guidShaped(*id));
    // reg prints "    MachineGuid    REG_SZ    <value>"; /reg:64 reads the 64-bit view, as the
    // adapter does, whatever this test binary's bitness.
    const auto line = run("reg query HKLM\\SOFTWARE\\Microsoft\\Cryptography /v MachineGuid "
                          "/reg:64 | findstr MachineGuid");
    const auto at = line.find("REG_SZ");
    REQUIRE(at != std::string::npos);
    const auto value = line.substr(line.find_first_not_of(' ', at + 6));
    CHECK(*id == value);
#else
    CHECK(fp.platformName() == afterglow::platform::kLinux);
    CHECK(*id == run("cat /etc/machine-id 2>/dev/null || cat /var/lib/dbus/machine-id"));
#endif
    const auto device = afterglow::deviceId("acc_1", fp.platformName(), *id);
    REQUIRE(device);
    CHECK(device == afterglow::deviceId("acc_1", fp.platformName(), *fp.machineId()));
}
