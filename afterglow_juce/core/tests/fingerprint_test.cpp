// Fingerprint spec v1 against the server's vectors (vectors/fingerprints.tsv, written by the
// server's tests).
#include "afterglow/fingerprint.hpp"
#include "vectors.hpp"

TEST_CASE("fingerprints.tsv: the SDK derives the server's device IDs", "[fingerprint]") {
    int derived = 0, refused = 0;
    for (const auto& r : vectors::rows("fingerprints.tsv", 4)) {
        const auto machine = vectors::unescape(r[2]);
        INFO("account " << r[0] << ", platform " << r[1] << ", machine ID [" << machine << "]");
        const auto got = afterglow::deviceId(r[0], r[1], machine);
        if (r[3] == "ERROR") {
            CHECK_FALSE(got);
            ++refused;
        } else {
            REQUIRE(got);
            CHECK(*got == r[3]);
            ++derived;
        }
    }
    CHECK(derived >= 8);
    CHECK(refused >= 15);
}

TEST_CASE("the platform constants are the names the vectors use", "[fingerprint]") {
    const auto mac = afterglow::deviceId("acc_1", afterglow::platform::kMacOS,
                                         "65F50900-2AA0-55E6-B075-826AA025D533");
    REQUIRE(mac);
    CHECK(afterglow::deviceId("acc_1", afterglow::platform::kWindows,
                              "65F50900-2AA0-55E6-B075-826AA025D533") != mac);
    CHECK(afterglow::deviceId("acc_1", afterglow::platform::kLinux,
                              "65F50900-2AA0-55E6-B075-826AA025D533") != mac);
}
