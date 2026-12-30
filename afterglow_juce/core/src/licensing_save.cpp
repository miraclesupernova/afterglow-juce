/// @file licensing_save.cpp
/// Writing the licence file. Several plugins of one seller, in several processes and of several
/// SDK versions, share it, and each may be between its own read and write. What holds for every
/// write, whatever the order they come in:
///
/// 1. The file says whose seat it is. Only a new seat replaces another one's file; every other
///    write is merged, under the lock, with a file that still holds this seat, and a file that is
///    gone stays gone. A file no SDK can read says nothing, so a licence in hand mends it; one of
///    a later Version is a newer SDK's and is left alone.
/// 2. The server's later word about the seat stays (detail::later()): a token replaces another
///    only if the server decided it later, valid or not, and even if it has run out since. A
///    denial lasts an hour as a token, and as the last word until the next. The clock's mark
///    belongs to the answer it started from: the greater of two marks of one answer, and the
///    later answer's own otherwise.
/// 3. What is about the seat and not in the answer survives the answer: a borrow's end only
///    grows, a seat given back in another format stays so until someone asks for it, and lines
///    this SDK doesn't know are written back.
/// 4. The latest offline request counts, whichever format wrote it: the file's, unless this
///    object made one that the file never got.
///
/// sync() (licensing_file.cpp) applies the same order to memory, so every format ends up with
/// what the file holds. A write that failed is owed (unsaved(), requestOwed_, removeOwed_).
#include "afterglow/licensing.hpp"
#include "licensing_events.hpp"

#include <algorithm>
#include <utility>

namespace afterglow {

LicenseCache Licensing::inHand() const {
    LicenseCache c{licenseId_, credential_, token_, highWater_, floating_, pendingRequest_};
    c.borrowedUntil = borrowedUntil_;
    c.released = released_;
    c.contentKeys = contentClaim_;
    c.clockBehind = savedClockBehind_;
    c.trialToken = trialToken_ == token_ ? std::string() : trialToken_;
    c.unknown = unknown_;
    return c;
}

bool Licensing::laterThanOurs(const std::string& token) const {
    const Expect want = storedExpect(licenseId_);
    const auto theirs = verifySigned(token, config_.keys, want);
    const auto ours = claims_ ? claims_ : verifySigned(token_, config_.keys, want);
    return theirs && (!ours || detail::later(*theirs, *ours));
}

std::optional<LicenseCache> Licensing::mergedWith(const StoredBlob& blob) const {
    if (blob.status != StoredBlob::Result::Found) {
        return std::nullopt; // another format deactivated this device, or it can't be told
    }
    LicenseCache next = inHand();
    const auto file = decodeLicenseCache(blob.blob);
    if (!file) {
        return newerLicenseCache(blob.blob) ? std::nullopt : std::optional(std::move(next));
    }
    if (file->licenseId != licenseId_ || file->credential != credential_) {
        return std::nullopt; // activated again elsewhere: its file wins
    }
    if (!released_) {
        // Since this object last read, and not as the customer asks for the seat here.
        const bool givenBack = file->released && !fileReleased_ && !seatAsked_;
        if (givenBack || laterThanOurs(file->token)) {
            next = *file; // sync() takes it up at the next tick
        } else if (file->token == token_) {
            next.highWater = std::max(next.highWater, file->highWater);
        }
        next.borrowedUntil = std::max(borrowedUntil_, file->borrowedUntil);
        if (next.contentKeys.empty()) {
            next.contentKeys = contentClaim_.empty() ? file->contentKeys : contentClaim_;
        }
    }
    next.unknown = file->unknown;
    next.offlineRequest = requestOwed_ ? pendingRequest_ : file->offlineRequest;
    return next;
}

bool Licensing::persist(Write kind) {
    if (!ports_.lock.acquire(lockWaitMs_)) {
        return false;
    }
    const StoredBlob now = ports_.storage.read();
    if (kind == Write::OwedSeat && !stillOwed(now)) { // written while this one had no lock
        ports_.lock.release();
        return false;
    }
    const auto next = kind == Write::Merge ? mergedWith(now) : std::optional(inHand());
    const auto bytes = next ? encodeLicenseCache(*next) : std::nullopt;
    const bool ok = bytes && ports_.storage.write(*bytes);
    ports_.lock.release();
    if (ok) {
        saveOwed_ = false;
        requestOwed_ = false;
        pendingRequest_ = next->offlineRequest;
        unknown_ = next->unknown;
        fileReleased_ = next->released;
        savedHighWater_ = next->highWater;
        foldStamp(); // the system stamped this write with its own clock
    }
    return ok;
}

bool Licensing::removeFile(const std::string& credential) {
    if (ports_.storage.read().status == StoredBlob::Result::Missing) {
        return true; // nothing to remove, nor a folder to lock where none can be kept
    }
    if (!ports_.lock.acquire(lockWaitMs_)) {
        return false;
    }
    const StoredBlob blob = ports_.storage.read();
    const auto file =
        blob.status == StoredBlob::Result::Found ? decodeLicenseCache(blob.blob) : std::nullopt;
    const bool ours = file && file->credential == credential;
    const bool gone = ours ? ports_.storage.remove() : blob.status != StoredBlob::Result::Failed;
    ports_.lock.release();
    return gone;
}

void Licensing::keepUnsaved() {
    const StoredBlob blob = ports_.storage.read();
    staleKnown_ = blob.status != StoredBlob::Result::Failed;
    staleFile_ = blob.status == StoredBlob::Result::Found ? blob.blob : std::string();
    if (const auto file = decodeLicenseCache(staleFile_); seatAsked_ && file) {
        fileReleased_ = file->released; // it crossed the seat just asked for, which is later
    }
}

bool Licensing::stillStale(const std::string& bytes) {
    if (!staleKnown_) {
        // The file couldn't be read when the write failed: this is the first sight of it, and
        // nothing says it is newer than the seat the server has just given.
        staleFile_ = bytes;
        staleKnown_ = true;
    }
    if (bytes == staleFile_) {
        return true;
    }
    // The seat in that file goes on: another format saves its checks, its borrow. That is no
    // activation, so it takes nothing from a newer seat, and a renewed one is merged with it. A
    // seat given back here is not: whoever wrote since may hold it again.
    const auto was = decodeLicenseCache(staleFile_);
    const auto is = decodeLicenseCache(bytes);
    return was && is && was->licenseId == is->licenseId && was->credential == is->credential &&
           (unsaved_ || (!released_ && was->released == is->released));
}

bool Licensing::stillOwed(const StoredBlob& blob) {
    if (blob.status != StoredBlob::Result::Found) {
        return blob.status == StoredBlob::Result::Missing;
    }
    const auto file = decodeLicenseCache(blob.blob);
    if (!file && newerLicenseCache(blob.blob)) { // a newer SDK's: its activation, unless it was
        return staleKnown_ && blob.blob == staleFile_; // there before ours
    }
    return !file || file->credential.empty() || stillStale(blob.blob);
}

} // namespace afterglow
