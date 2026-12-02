// The machine ID adapter, checked against the operating system's own tools.
#include "afterglow/fingerprint.hpp"
#include "afterglow/platform/machine_id.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <string>

namespace {
std::string run(const char* command) {
    std::string out;
    if (FILE* p = ::popen(command, "r")) {
        char buf[256];
        while (std::fgets(buf, sizeof buf, p) != nullptr) {
            out += buf;
        }
        ::pclose(p);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) {
        out.pop_back();
    }
    return out;
}
} // namespace

TEST_CASE("the machine ID is the platform's, and derives a device ID", "[machine]") {
    const afterglow::platform::PlatformFingerprint fp;
    const auto id = fp.machineId();
    REQUIRE(id);
#if defined(__APPLE__)
    CHECK(fp.platformName() == afterglow::platform::kMacOS);
    CHECK(*id ==
          run("ioreg -rd1 -c IOPlatformExpertDevice | awk -F'\"' '/IOPlatformUUID/ {print $4}'"));
#else
    CHECK(fp.platformName() == afterglow::platform::kLinux);
    CHECK(*id == run("cat /etc/machine-id 2>/dev/null || cat /var/lib/dbus/machine-id"));
#endif
    const auto device = afterglow::deviceId("acc_1", fp.platformName(), *id);
    REQUIRE(device);
    CHECK(device == afterglow::deviceId("acc_1", fp.platformName(), *fp.machineId()));
}
