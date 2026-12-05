// The licence folder on every system: only Afterglow IDs name one, so they cannot escape it.
#include "afterglow/platform/paths.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using afterglow::platform::licenseDirectory;

TEST_CASE("only Afterglow IDs name a licence folder", "[paths]") {
    CHECK(licenseDirectory("acc_1", "prd_1"));
    for (const char* bad : {"", "acc_", "acc_../x", "acc_1/..", "acc_1\\..", "ACC_1", "acc_A",
                            "prd_1", "acc_1 ", "acc_1:x"}) {
        INFO(bad);
        CHECK_FALSE(licenseDirectory(bad, "prd_1"));
    }
    for (const char* bad : {"", "prd_", "prd_../x", "prd_1/..", "prd_1\\..", "PRD_1", "prd_A",
                            "acc_1", "prd_1 ", "prd_1:x"}) {
        INFO(bad);
        CHECK_FALSE(licenseDirectory("acc_1", bad));
    }
    CHECK(licenseDirectory("acc_" + std::string(60, 'a'), "prd_1"));
    CHECK_FALSE(licenseDirectory("acc_" + std::string(61, 'a'), "prd_1"));
}
