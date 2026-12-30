/// @file licensing_file.cpp
/// The licence in hand and the licence file: reading it at load, and taking up what other
/// formats wrote since. What may be written over what, and why, is in licensing_save.cpp.
#include "afterglow/clock_guard.hpp"
#include "afterglow/licensing.hpp"
#include "licensing_events.hpp"

#include <algorithm>
#include <utility>

namespace afterglow {

namespace {
bool usable(const std::optional<LicenseCache>& file) {
    return file && !file->licenseId.empty() && !file->credential.empty();
}
} // namespace

bool Licensing::holdsOurSeat(const std::optional<LicenseCache>& file) const noexcept {
    return usable(file) && file->licenseId == licenseId_ && file->credential == credential_;
}

Outcome Licensing::load(std::int64_t nowMs) {
    Outcome out;
    out.transition.next = snapshot_;
    if (!validConfig(config_)) {
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kBadConfig);
        apply(EventKind::LoadFailed, nowMs, out);
        return out;
    }
    if (!ensureClient()) {
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kNoDeviceId);
        loadOwed_ = true;
        apply(EventKind::LoadFailed, nowMs, out);
        return out;
    }
    const StoredBlob blob = ports_.storage.read();
    if (blob.status == StoredBlob::Result::Missing) {
        loadOwed_ = false;
        out.kind = Outcome::Kind::Ok;
        apply(EventKind::CacheEmpty, nowMs, out);
        return out;
    }
    const auto file =
        blob.status == StoredBlob::Result::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
    // There, but not to be read now (a scanner holds it, the host is out of file handles), or
    // spoilt, which another format that holds the licence mends: a tick reads it later.
    loadOwed_ =
        !file && !(blob.status == StoredBlob::Result::Found && newerLicenseCache(blob.blob));
    if (file && file->licenseId.empty() && !file->offlineRequest.empty()) {
        pendingRequest_ = file->offlineRequest; // asked for a licence file; holds none yet
        out.kind = Outcome::Kind::Ok;
        apply(EventKind::CacheEmpty, nowMs, out);
        return out;
    }
    if (!usable(file)) {
        out.kind = Outcome::Kind::Failed;
        out.code = std::string(outcome::kUnreadable);
        apply(EventKind::LoadFailed, nowMs, out);
        return out;
    }
    adopt(*file);
    foldStamp();
    keepPace(nowMs); // the monotonic reference starts here
    out.kind = Outcome::Kind::Ok;
    if (released_) {
        apply(EventKind::LeaseRenewFailed, nowMs, out); // a seat given back: none until lease()
        out.transition.showNotice = false;              // on purpose, not lost
        return out;
    }
    const std::int64_t now = serverNow();
    if (claims_ && playsUntil() != 0 &&
        checkClock(now, highWater_, detail::guardedIat(claims_)) == ClockCheck::RolledBack) {
        // Before any session can start on it. A licence that had ended or was denied by the
        // time the clock went back is not the clock's fault.
        clockRolledBack(wouldPlayUntil(playsUntil()), nowMs, out);
    } else if (claims_) {
        apply(eventInHand(false, false, nowMs), out);
        // Renewed while the plugin was closed? The first tick asks (the schedule's backoff
        // still holds offline); only the server's fresh answer lifts an expiry.
        // So for a seat: another format gave it back as it closed (releaseOnClose()), and
        // somebody else may take it while this one plays on the lease in the file.
        confirmNow_ = detail::mayBeRenewed(*claims_, now) ||
                      (snapshot_.state == LicenseState::FloatingLeased && !borrowed());
    } else if (!floating_ && loadIssuedAhead(nowMs, out)) {
        // settled by the token from the future
    } else if (!floating_) {
        // Past its exp (offline beyond the grace), or no longer signed by a key this build
        // trusts. The first tick asks the server.
        apply(EventKind::Expired, nowMs, out);
    }
    // A floating licence whose lease ended stays Loading: the first tick takes a lease, and
    // if it cannot, LeaseRenewFailed settles it.
    return out;
}

bool Licensing::loadAgain(std::int64_t nowMs, Outcome& out) {
    if (!ensureClient()) {
        return false; // asked again at the next tick: an ID can fail while a computer starts
    }
    if (const StoredBlob blob = ports_.storage.read();
        blob.status == StoredBlob::Result::Failed ||
        (blob.status == StoredBlob::Result::Found && !decodeLicenseCache(blob.blob))) {
        return false; // still not to be read: said once, at load()
    }
    // Nothing was read, so nothing was decided: Loading once more. A seat lost before stays lost
    // since then, or moving the file away and back would start a session's last hours again.
    const std::int64_t lostAt = snapshot_.leaseLostAtMs;
    snapshot_ = Snapshot{};
    snapshot_.leaseLostAtMs = lostAt;
    const Outcome loaded = load(nowMs);
    out.transition = loaded.transition;
    out.transition.changed = true;
    return true;
}

void Licensing::takeClockBehind(const LicenseCache& file) noexcept {
    savedClockBehind_ =
        file.clockBehind <= kMaxSavedClockBehindSeconds ? file.clockBehind : std::int64_t{0};
    if (!skewMeasured_ && savedClockBehind_ > 0 &&
        serverNow() < file.highWater - kMaxClockSkewSeconds) {
        skew_ = -savedClockBehind_;
    }
}

Expect Licensing::storedExpect(const std::string& licenseId) const {
    return Expect{licenseId,           config_.productId,
                  config_.accountId,   std::string(keyMode(config_.publishableKey)),
                  client_->deviceId(), {}};
}

std::optional<Claims> Licensing::verifyStored(const std::string& token,
                                              const std::string& licenseId) const {
    if (token.empty()) {
        return std::nullopt; // a seat given back keeps no token
    }
    return verifyFor(token, config_.keys, serverNow(), storedExpect(licenseId));
}

std::optional<Claims> Licensing::storedWord(const std::string& token,
                                            const std::string& licenseId) const {
    if (auto live = verifyStored(token, licenseId)) {
        return live;
    }
    auto word = verifySigned(token, config_.keys, storedExpect(licenseId));
    return word && !detail::isValid(*word) ? std::move(word) : std::nullopt;
}

bool Licensing::loadIssuedAhead(std::int64_t nowMs, Outcome& out) {
    const auto ahead =
        token_.empty() ? std::nullopt
                       : issuedAhead(token_, config_.keys, serverNow(), storedExpect(licenseId_));
    if (!ahead) {
        return false;
    }
    if (detail::isValid(*ahead)) {
        // This clock is behind the server's. The first tick asks the server.
        clockRolledBack(wouldPlayUntil(ahead->exp), nowMs, out);
    } else {
        apply(detail::eventFor(*ahead, false, false, nowMs), out); // a denial is genuine
    }
    return true;
}

void Licensing::adopt(const LicenseCache& file) {
    unsaved_ = false; // another format's file is on disk: it wins
    saveOwed_ = false;
    licenseId_ = file.licenseId;
    credential_ = file.credential;
    floating_ = file.floating;
    released_ = file.released;
    borrowedUntil_ = file.borrowedUntil;
    droppedSeat_.clear();
    fileReleased_ = file.released;
    failures_ = 0;
    highWater_ = std::max(highWater_, file.highWater);
    if (!requestOwed_) {
        pendingRequest_ = file.offlineRequest;
    }
    unknown_ = file.unknown;
    takeClockBehind(file);
    // A floating denial that ran out ("no free seat", an hour ago) says nothing of now: the
    // first tick asks for a seat. Any other stands until the server says otherwise.
    trialToken_ = file.trialToken;
    hold(file.token,
         floating_ ? verifyStored(file.token, licenseId_) : storedWord(file.token, licenseId_));
    contentClaim_.clear();
    takeContent(file);
}

void Licensing::takeContent(const LicenseCache& file) {
    if (!file.contentKeys.empty()) {
        contentClaim_ = file.contentKeys;
    } else if (claims_ && !claims_->contentKeys.empty()) {
        contentClaim_ = claims_->contentKeys;
    }
}

std::vector<ContentKey> Licensing::contentKeys() const {
    if (contentClaim_.empty() || !client_ || !allowsNewSession(snapshot_)) {
        return {};
    }
    return unsealContentKeys(contentClaim_, credential_, licenseId_, config_.productId,
                             client_->deviceId());
}

void Licensing::fileGone(std::int64_t nowMs, Outcome& out) {
    if (licenseId_.empty()) {
        return;
    }
    const std::string seat = credential_;
    forget(); // another format deactivated this device
    droppedSeat_ = seat;
    apply(EventKind::Deactivated, nowMs, out);
}

bool Licensing::syncOwed(const std::string& bytes, const std::optional<LicenseCache>& file) {
    if (unsaved_ && (!usable(file) || stillStale(bytes))) {
        // The file is the one our new seat failed to replace: an older licence, or the same
        // one's earlier credential. The seat in hand is the server's latest word; dropping
        // it for the file would undo an activation the customer has just made.
        unsaved_ = !persist(Write::OwedSeat);
        return true;
    }
    if (saveOwed_) {
        // The same seat, as it was before it was taken again, borrowed or given back: written
        // now. A file another format has written since says what became of the seat instead.
        if (stillStale(bytes) && holdsOurSeat(file)) {
            persist(Write::Merge);
            return true;
        }
        saveOwed_ = false;
    }
    return false;
}

void Licensing::sync(std::int64_t nowMs, Outcome& out) {
    const StoredBlob blob = ports_.storage.read();
    if (blob.status == StoredBlob::Result::Failed) {
        return; // keep what is in hand; a read that failed says nothing
    }
    if (blob.status == StoredBlob::Result::Missing) {
        if (unsaved_) {
            unsaved_ = !persist(Write::OwedSeat); // our new seat, still to be written
        } else {
            fileGone(nowMs, out);
        }
        return;
    }
    foldStamp(); // the stamp of whichever format wrote it last
    const auto file = decodeLicenseCache(blob.blob);
    if (syncOwed(blob.blob, file)) {
        return;
    }
    if (!file) {
        if (!licenseId_.empty() && !newerLicenseCache(blob.blob)) {
            persist(Write::Merge); // spoilt: mended with the licence in hand, or the next launch
                                   // has none
        }
        return;
    }
    if (!requestOwed_) {
        pendingRequest_ = file->offlineRequest;
    }
    if (!usable(file)) {
        fileGone(nowMs, out); // deactivated in another format, which then asked for a file
        return;
    }
    if (!removeOwed_.empty()) {
        if (file->credential == removeOwed_) {
            if (removeFile(removeOwed_)) {
                removeOwed_.clear();
            }
            return; // the seat this object gave back: never taken up again
        }
        removeOwed_.clear(); // another format has activated since
    }
    if (!droppedSeat_.empty() && file->credential == droppedSeat_) {
        // The very seat whose file had gone, so nobody gave it back (that ends a credential): the
        // folder was away for a moment. As at a launch, the file decides.
        droppedSeat_.clear();
        loadAgain(nowMs, out);
        return;
    }
    takeTheirs(*file, nowMs, out);
}

void Licensing::takeTheirs(const LicenseCache& file, std::int64_t nowMs, Outcome& out) {
    const bool sameSeat = holdsOurSeat(file);
    const auto held = claims_;
    if (sameSeat && file.released != released_) {
        adopt(file); // another format gave the seat back, or took one again
        if (released_) {
            apply(EventKind::LeaseRenewFailed, nowMs, out);
            out.transition.showNotice = false;
            return;
        }
    } else if (sameSeat && file.token == token_) {
        borrowedUntil_ = std::max(borrowedUntil_, file.borrowedUntil);
        return; // nothing new
    }
    if (sameSeat) {
        fileReleased_ = file.released;
        if (!skewMeasured_) {
            takeClockBehind(file);
        }
        // A borrow is the seat's, whichever format took it, even when its answer is no newer
        // than ours: closing must not give it back.
        borrowedUntil_ = std::max(borrowedUntil_, file.borrowedUntil);
        auto theirs = storedWord(file.token, licenseId_);
        if (!theirs || !laterThanOurs(file.token)) {
            highWater_ = std::max(highWater_, file.highWater);
            return;
        }
        highWater_ = file.highWater; // counted on from their answer, as ours was from ours
        pace_.reset();
        if (!file.trialToken.empty()) {
            trialToken_ = file.trialToken;
        }
        hold(file.token, std::move(theirs));
        takeContent(file);
        if (detail::isValid(*claims_)) {
            failures_ = 0;
        }
    } else {
        adopt(file); // another format activated: a new licence or a new credential
    }
    if (claims_) {
        // Resolves Loading, or brings a newer denial. An offline file another format imported
        // counts as an answer: this computer may never reach the server to ask for one.
        const bool imported = importedElsewhere(held);
        apply(eventInHand(false, imported, nowMs), out);
        clockBehind_ = clockBehind_ && !imported;
    }
    // Any other valid token in a file cannot lift a denial or a grace period, nor confirm a
    // seat this object has not asked about: ask the server now, and its fresh answer decides.
    // A newer denial is the server's latest word already.
    const bool grants = claims_ && detail::isValid(*claims_);
    confirmNow_ = !sameSeat || (grants && (confirmNow_ || !allowsNewSession(snapshot_) ||
                                           snapshot_.state == LicenseState::GracePeriod));
}

void Licensing::forget() {
    licenseId_.clear();
    credential_.clear();
    token_.clear();
    claims_.reset();
    trialToken_.clear();
    trialEnds_ = 0;
    contentClaim_.clear();
    unknown_.clear();
    floating_ = false;
    released_ = fileReleased_ = false;
    borrowedUntil_ = 0;
    confirmNow_ = false;
    clockBehind_ = false;
    unsaved_ = saveOwed_ = false;
    loadOwed_ = false; // nothing is held: a file that comes is another format's
    failures_ = 0;
}

} // namespace afterglow
