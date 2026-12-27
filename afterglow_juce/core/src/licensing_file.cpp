/// @file licensing_file.cpp
/// The licence in hand and the licence file: reading it at load, seeing other formats'
/// changes, and writing answers back under the lock.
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
    // There, but not to be read now (a scanner holds it, the host is out of file handles): a
    // tick reads it later. A file that was read and makes no sense stays as decided.
    loadOwed_ = blob.status == StoredBlob::Status::Failed;
    if (blob.status == StoredBlob::Status::Missing) {
        out.kind = Outcome::Kind::Ok;
        apply(EventKind::CacheEmpty, nowMs, out);
        return out;
    }
    const auto file =
        blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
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
    if (claims_ &&
        checkClock(now, highWater_, detail::guardedIat(claims_)) == ClockCheck::RolledBack) {
        // Before any session can start on it. A licence that had ended or was denied by the
        // time the clock went back is not the clock's fault.
        clockRolledBack(wouldPlay(*claims_), nowMs, out);
    } else if (claims_) {
        apply(detail::eventFor(*claims_, false, false, nowMs), out);
        // Renewed while the plugin was closed? The first tick asks (the schedule's backoff
        // still holds offline); only the server's fresh answer lifts an expiry.
        confirmNow_ = detail::mayBeRenewed(*claims_, now);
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
    if (ports_.storage.read().status == StoredBlob::Status::Failed) {
        return false; // still not to be read: said once, at load()
    }
    snapshot_ = Snapshot{}; // nothing was read, so nothing was decided: Loading once more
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

bool Licensing::removeFile(const std::string& credential) {
    if (ports_.storage.read().status == StoredBlob::Status::Missing) {
        return true; // nothing to remove, nor a folder to lock where none can be kept
    }
    if (!ports_.lock.acquire(lockWaitMs_)) {
        return false;
    }
    const StoredBlob blob = ports_.storage.read();
    const auto file =
        blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
    const bool ours = file && file->credential == credential;
    const bool gone = ours ? ports_.storage.remove() : blob.status != StoredBlob::Status::Failed;
    ports_.lock.release();
    return gone;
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

bool Licensing::loadIssuedAhead(std::int64_t nowMs, Outcome& out) {
    const auto ahead =
        token_.empty() ? std::nullopt
                       : issuedAhead(token_, config_.keys, serverNow(), storedExpect(licenseId_));
    if (!ahead) {
        return false;
    }
    if (detail::isValid(*ahead)) {
        // This clock is behind the server's. The first tick asks the server.
        clockRolledBack(wouldPlay(*ahead), nowMs, out);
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
    token_ = file.token;
    floating_ = file.floating;
    released_ = file.released;
    borrowedUntil_ = file.borrowedUntil;
    failures_ = 0;
    lastFailureAt_ = 0;
    highWater_ = std::max(highWater_, file.highWater);
    pendingRequest_ = file.offlineRequest;
    unknown_ = file.unknown;
    takeClockBehind(file);
    claims_ = verifyStored(token_, licenseId_);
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

void Licensing::keepUnsaved() {
    const StoredBlob blob = ports_.storage.read();
    staleKnown_ = blob.status != StoredBlob::Status::Failed;
    staleFile_ = blob.status == StoredBlob::Status::Found ? blob.blob : std::string();
}

bool Licensing::stillStale(const std::string& bytes) {
    if (!staleKnown_) {
        // The file couldn't be read when the write failed: this is the first sight of it, and
        // nothing says it is newer than the seat the server has just given.
        staleFile_ = bytes;
        staleKnown_ = true;
    }
    return bytes == staleFile_;
}

void Licensing::sync(std::int64_t nowMs, Outcome& out) {
    const StoredBlob blob = ports_.storage.read();
    if (blob.status == StoredBlob::Status::Failed) {
        return; // keep what is in hand; a read that failed says nothing
    }
    if (blob.status == StoredBlob::Status::Missing) {
        if (unsaved_) {
            unsaved_ = !persist(true); // our new seat, still to be written
        } else if (!licenseId_.empty()) {
            forget(); // another format deactivated this device
            apply(EventKind::Deactivated, nowMs, out);
        }
        return;
    }
    foldStamp(); // the stamp of whichever format wrote it last
    if (unsaved_ && stillStale(blob.blob)) {
        // The file is the one our new seat failed to replace: an older licence, or the same
        // one's earlier credential. The seat in hand is the server's latest word; dropping
        // it for the file would undo an activation the customer has just made.
        unsaved_ = !persist(true);
        return;
    }
    const auto file = decodeLicenseCache(blob.blob);
    if (saveOwed_) {
        // The same seat, as it was before it was taken again, borrowed or given back: written
        // now. A file another format has written since says what became of the seat instead.
        if (stillStale(blob.blob) && usable(file) && file->licenseId == licenseId_ &&
            file->credential == credential_) {
            persist(false);
            return;
        }
        saveOwed_ = false;
    }
    if (!usable(file)) {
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
    const bool sameSeat = file->licenseId == licenseId_ && file->credential == credential_;
    const auto held = claims_;
    if (sameSeat && file->released != released_) {
        adopt(*file); // another format gave the seat back, or took one again
        if (released_) {
            apply(EventKind::LeaseRenewFailed, nowMs, out);
            out.transition.showNotice = false;
            return;
        }
    } else if (sameSeat && file->token == token_) {
        borrowedUntil_ = std::max(borrowedUntil_, file->borrowedUntil);
        return; // nothing new
    }
    if (sameSeat) {
        // Another format's answer about this seat: taken only when it is newer than ours.
        highWater_ = std::max(highWater_, file->highWater);
        if (!skewMeasured_) {
            takeClockBehind(*file);
        }
        // A borrow is the seat's, whichever format took it, even when its answer is no newer
        // than ours: closing must not give it back.
        borrowedUntil_ = std::max(borrowedUntil_, file->borrowedUntil);
        auto theirs = verifyStored(file->token, licenseId_);
        if (!theirs || (claims_ && theirs->validatedAt <= claims_->validatedAt)) {
            return;
        }
        token_ = file->token;
        claims_ = std::move(theirs);
        takeContent(*file);
        if (detail::isValid(*claims_)) {
            failures_ = 0;
            lastFailureAt_ = 0;
        }
    } else {
        adopt(*file); // another format activated: a new licence or a new credential
    }
    if (claims_) {
        // Resolves Loading, or brings a newer denial. An offline file another format imported
        // counts as an answer: this computer may never reach the server to ask for one.
        const bool imported = importedElsewhere(held);
        apply(detail::eventFor(*claims_, false, imported, nowMs), out);
        clockBehind_ = clockBehind_ && !imported;
    }
    // Any other valid token in a file cannot lift a denial or a grace period, nor confirm a
    // seat this object has not asked about: ask the server now, and its fresh answer decides.
    // A newer denial is the server's latest word already.
    const bool grants = claims_ && detail::isValid(*claims_);
    confirmNow_ =
        !sameSeat ||
        (grants && (!allowsNewSession(snapshot_) || snapshot_.state == LicenseState::GracePeriod));
}

bool Licensing::persist(bool newSeat) {
    if (!ports_.lock.acquire(lockWaitMs_)) {
        return false;
    }
    bool ok = true;
    if (!newSeat) {
        // Only a file that still holds this seat is updated: another format may have
        // activated again (a new credential) or deactivated, and its file wins.
        const StoredBlob blob = ports_.storage.read();
        const auto file =
            blob.status == StoredBlob::Status::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
        ok = file && file->licenseId == licenseId_ && file->credential == credential_;
        if (ok && pendingRequest_.empty()) {
            pendingRequest_ = file->offlineRequest; // another format's request stays
        }
        if (ok) {
            unknown_ = file->unknown; // as a newer SDK last wrote them
        }
    }
    if (ok) {
        LicenseCache cache{licenseId_, credential_, token_,
                           highWater_, floating_,   newSeat ? std::string() : pendingRequest_};
        cache.borrowedUntil = borrowedUntil_;
        cache.released = released_;
        cache.contentKeys = contentClaim_;
        cache.clockBehind = savedClockBehind_;
        if (!newSeat) {
            cache.unknown = unknown_;
        }
        const auto bytes = encodeLicenseCache(cache);
        ok = bytes && ports_.storage.write(*bytes);
    }
    ports_.lock.release();
    if (ok) {
        saveOwed_ = false;
        savedHighWater_ = highWater_; // what the file now holds
        foldStamp();                  // the system stamped this write with its own clock
    }
    return ok;
}

void Licensing::forget() {
    licenseId_.clear();
    credential_.clear();
    token_.clear();
    claims_.reset();
    contentClaim_.clear();
    unknown_.clear();
    floating_ = false;
    released_ = false;
    borrowedUntil_ = 0;
    confirmNow_ = false;
    clockBehind_ = false;
    unsaved_ = saveOwed_ = false;
    loadOwed_ = false; // nothing is held: a file that comes is another format's
    failures_ = 0;
    lastFailureAt_ = 0;
}

} // namespace afterglow
