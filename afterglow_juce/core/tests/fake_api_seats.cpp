// The fake API's floating seats: leases, borrows, and giving them back, as the server does
// (a borrow given back early counts until its end).
#include "fake_api.hpp"

#include <algorithm>
#include <string>

namespace afterglow::test {
namespace {

constexpr std::int64_t kBorrowMargin = 15 * 60; // the server's BorrowMargin

HttpResponse error(int status, const std::string& code) {
    return {status, R"({"error":{"type":"auth","code":")" + code + R"(","message":"no"}})"};
}

} // namespace

int FakeApi::leasesHeldByOthers(const std::string& licenseId, const std::string& device) const {
    int held = 0;
    if (const auto it = seats_.find(licenseId); it != seats_.end()) {
        for (const auto& [dev, seat] : it->second) {
            held += dev != device && seat.leaseUntil > clock_.nowUnixSeconds() ? 1 : 0;
        }
    }
    return held;
}

HttpResponse FakeApi::lease(const Request& r, bool borrow) {
    const auto it = std::find_if(licenses_.begin(), licenses_.end(),
                                 [&](const auto& l) { return l.id == r.licenseId; });
    if (it == licenses_.end()) {
        return answer(r, r.licenseId, "NOT_FOUND", nullptr, 0);
    }
    const FakeLicense& l = *it;
    auto& devices = seats_[l.id];
    const auto seat = devices.find(r.device);
    if (seat == devices.end() || seat->second.credential != r.credential) {
        return answer(r, l.id, "NOT_ACTIVATED", &l, 0);
    }
    if (l.code != "VALID") {
        return answer(r, l.id, l.code, &l, 0);
    }
    // As the server (seatLength): after the credential and a valid answer, so a caller without
    // the credential learns nothing of the policy, and before a seat is looked for.
    if (borrow && !l.borrowing) {
        return answer(r, l.id, "BORROWING_NOT_ALLOWED", &l, 0); // a signed refusal, no seat
    }
    if (leasesHeldByOthers(l.id, r.device) >= l.seats) {
        return answer(r, l.id, "NO_SEATS_AVAILABLE", &l, 0);
    }
    const std::int64_t now = clock_.nowUnixSeconds();
    const std::int64_t length = borrow ? (r.duration > 0 ? r.duration : kGrace) : l.leaseSeconds;
    if (seat->second.leaseUntil <= now) {
        seat->second.borrowUntil = 0; // a lapsed seat taken again is a new one
    }
    seat->second.leaseUntil = std::max(seat->second.leaseUntil, now + length);
    if (borrow) {
        seat->second.borrowUntil = std::max(seat->second.borrowUntil, now + length);
    }
    seat->second.returned = false;
    return answer(r, l.id, "VALID", &l, seat->second.leaseUntil);
}

HttpResponse FakeApi::release(const Request& r, bool deactivate) {
    auto& devices = seats_[r.licenseId];
    const auto seat = devices.find(r.device);
    if (seat == devices.end() || seat->second.credential != r.credential) {
        return error(401, "DEVICE_CREDENTIAL_INVALID");
    }
    // As the server: a borrow given back early stays counted
    // until its end, unless that end is within the margin; an ordinary lease frees at once. A
    // computer holding a borrow, given back or not, can't deactivate itself until then.
    Seat& s = seat->second;
    const std::int64_t now = clock_.nowUnixSeconds();
    const bool held = s.leaseUntil > now && (s.returned || s.borrowUntil - now > kBorrowMargin);
    if (deactivate) {
        if (held) {
            return error(409, "BORROWED_SEAT_HELD");
        }
        int& left = license(r.licenseId).deactivationsLeft;
        if (left == 0) { // as the server: the computer keeps its seat; the cap resets monthly
            return {409, R"({"error":{"type":"conflict","code":"DEACTIVATION_LIMIT",)"
                         R"("message":"no","meta":{"resets_at":"2026-12-01T00:00:00Z"}}})"};
        }
        left -= left > 0 ? 1 : 0;
        devices.erase(seat);
    } else if (held) {
        s.returned = true;
    } else {
        s.leaseUntil = 0;
    }
    return {204, {}};
}

} // namespace afterglow::test
