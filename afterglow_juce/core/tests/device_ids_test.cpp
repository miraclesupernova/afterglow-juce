// The seller's own ID and the computer's name against the server's vectors
// (vectors/device_ids.tsv, written by the server's tests).
#include "afterglow/fingerprint.hpp"
#include "vectors.hpp"

TEST_CASE("device_ids.tsv: the SDK derives the server's seller and name IDs", "[fingerprint]") {
    int seller = 0, name = 0, refused = 0;
    for (const auto& r : vectors::rows("device_ids.tsv", 5)) {
        const auto input = vectors::unescape(r[3]);
        INFO(r[0] << ", account " << r[1] << ", platform " << r[2] << ", input [" << input << "]");
        REQUIRE((r[0] == "seller" || r[0] == "name"));
        const auto got = r[0] == "seller" ? afterglow::sellerDeviceId(r[1], r[2], input)
                                          : afterglow::nameDeviceId(r[1], r[2], input);
        if (r[4] == "ERROR") {
            CHECK_FALSE(got);
            ++refused;
        } else {
            REQUIRE(got);
            CHECK(*got == r[4]);
            ++(r[0] == "seller" ? seller : name);
        }
    }
    CHECK(seller >= 8);
    CHECK(name >= 5);
    CHECK(refused >= 15);
}
