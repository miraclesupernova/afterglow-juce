// The Windows licence write's renames (src/replace.cpp), against a fake system so that they run
// on every system: the refusals Defender causes cannot be summoned on demand on Windows either.
#include "replace.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

using afterglow::platform::detail::Attempt;
using afterglow::platform::detail::ReplaceSteps;
using afterglow::platform::detail::replaceTemporary;

namespace {

/// A licence folder in memory: the licence file and the temporary file, and a clock that
/// moves only when the write pauses.
class FakeFolder final : public ReplaceSteps {
  public:
    bool licence = true;   // the licence file is there
    bool temporary = true; // the temporary file is there, holding the new licence
    bool newLicence = false;
    // The licence file's state is unknown (being deleted, held by a scanner) for this many more
    // looks; moves into its place are refused meanwhile.
    int heldFor = 0;
    // Each rename's answer to its n-th attempt (from 0); Done by default.
    std::function<Attempt(int)> renameOverAnswers = [](int) { return Attempt::Done; };
    std::function<Attempt(int)> replaceAnswers = [](int) { return Attempt::Done; };
    bool takesLicenceAway = false; // a refused POSIX rename removes the old licence file
    std::chrono::milliseconds firstRenameTakes{0}; // the first POSIX rename's own time
    int renameOverTries = 0;
    int replaceTries = 0;
    int moves = 0;
    int deletes = 0;
    bool folderInPlace = false; // a folder holds the place: nothing ever replaces it
    int folderAfterMoves = -1;  // a folder takes the empty place after this many moves
    bool olderKeptDiscarded = false;
    bool kept = false;    // renamed to the name adoption looks for
    int keepsRefused = 0; // the keeping rename is refused this many times first
    std::chrono::steady_clock::time_point clock{};

    Attempt renameOver() override {
        if (renameOverTries == 0) {
            clock += firstRenameTakes;
        }
        const Attempt a = renameOverAnswers(renameOverTries++);
        if (a == Attempt::Done) {
            putNewLicence();
        } else if (takesLicenceAway) {
            licence = false;
        }
        return a;
    }
    bool closeTemporary() override { return true; }
    Attempt replace() override {
        const Attempt a = replaceAnswers(replaceTries++);
        if (a == Attempt::Done) {
            putNewLicence();
        }
        return a;
    }
    bool placeTaken() override { return (licence || folderInPlace) && heldFor == 0; }
    Attempt moveIntoPlace() override {
        if (moves++ == folderAfterMoves) {
            folderInPlace = true;
        }
        if (folderInPlace) {
            return Attempt::Failed; // a folder is never replaced
        }
        if (heldFor > 0) {
            --heldFor;
            return Attempt::Refused; // as Windows answers while the old file is being deleted
        }
        if (licence) {
            return Attempt::Failed; // ERROR_ALREADY_EXISTS
        }
        putNewLicence();
        return Attempt::Done;
    }
    Attempt keepTemporary() override {
        if (keepsRefused > 0) {
            --keepsRefused;
            return Attempt::Refused;
        }
        kept = temporary;
        temporary = false;
        return Attempt::Done;
    }
    void discardOlderKept() override { olderKeptDiscarded = kept; }
    void deleteTemporary() override {
        ++deletes;
        temporary = false;
    }
    std::chrono::steady_clock::time_point now() override { return clock; }
    void pause() override { clock += std::chrono::milliseconds(1); }

  private:
    void putNewLicence() {
        licence = temporary;
        newLicence = temporary;
        temporary = false;
    }
};

Attempt alwaysRefused(int) {
    return Attempt::Refused;
}

Attempt alwaysFailed(int) {
    return Attempt::Failed;
}

} // namespace

TEST_CASE("replace: the rename puts the new licence in place", "[replace]") {
    FakeFolder folder;
    REQUIRE(replaceTemporary(folder, true));
    CHECK(folder.newLicence);
    CHECK(folder.replaceTries == 0);
}

TEST_CASE("replace: a write that failed deletes its temporary file and renames nothing",
          "[replace]") {
    FakeFolder folder;
    folder.licence = false; // even with no licence in place: its bytes are not whole
    CHECK_FALSE(replaceTemporary(folder, false));
    CHECK_FALSE(folder.kept);
    CHECK(folder.renameOverTries == 0);
    CHECK(folder.deletes == 1);
    CHECK_FALSE(folder.licence);
}

TEST_CASE("replace: a refused rename is retried, then the fallback takes over", "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = [](int n) { return n < 5 ? Attempt::Refused : Attempt::Done; };
    REQUIRE(replaceTemporary(folder, true));
    CHECK(folder.renameOverTries == 6);

    FakeFolder fat; // no POSIX semantics: the fallback at once
    fat.renameOverAnswers = [](int) { return Attempt::Failed; };
    REQUIRE(replaceTemporary(fat, true));
    CHECK(fat.renameOverTries == 1);
    CHECK(fat.replaceTries == 1);
}

// The licence-losing case: the refused rename took the old file away and both renames gave up.
TEST_CASE("replace: when the renames took the licence away, the new one is moved into its place",
          "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = [](int) { return Attempt::Failed; };
    folder.takesLicenceAway = true;
    REQUIRE(replaceTemporary(folder, true));
    CHECK(folder.licence);
    CHECK(folder.newLicence);
    CHECK(folder.moves == 1);
    CHECK(folder.deletes == 0);
}

TEST_CASE("replace: a temporary file that cannot be moved into the place is kept", "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = alwaysRefused;
    folder.takesLicenceAway = true;
    folder.heldFor = 1'000; // the old file stays in delete-pending throughout
    folder.keepsRefused = 10;
    CHECK_FALSE(replaceTemporary(folder, true));
    CHECK(folder.moves > 200); // retried for its own budget
    // Kept under the name only a deliberate keep gives: a crashed write's file never has it.
    CHECK(folder.kept); // the only copy of the licence
    CHECK(folder.deletes == 0);
    // One kept copy per place: the newest wins, so failed writes never pile up.
    CHECK(folder.olderKeptDiscarded);
}

TEST_CASE("replace: with the old licence still there, a failed write deletes its temporary file",
          "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = alwaysRefused;
    CHECK_FALSE(replaceTemporary(folder, true));
    CHECK(folder.licence);
    CHECK_FALSE(folder.newLicence);
    CHECK(folder.moves == 0);
    CHECK(folder.deletes == 1);
}

// Defender refuses the POSIX rename for the whole budget, then a reader holds the file for a
// moment: the fallback has its own time to wait the reader out, not one attempt.
TEST_CASE("replace: a rename refused throughout leaves the fallback time of its own", "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = [](int n) { return n < 100 ? Attempt::Refused : Attempt::Done; };
    REQUIRE(replaceTemporary(folder, true));
    CHECK(folder.newLicence);
    CHECK(folder.replaceTries == 101);
}

TEST_CASE("replace: the whole write stays within its budget", "[replace]") {
    using afterglow::platform::detail::kWriteBudget;
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = alwaysRefused;
    CHECK_FALSE(replaceTemporary(folder, true));
    CHECK(folder.clock - std::chrono::steady_clock::time_point{} <=
          kWriteBudget + std::chrono::milliseconds(1));
    CHECK(folder.replaceTries > 200);

    FakeFolder fat; // no POSIX semantics: the fallback has the whole budget
    fat.renameOverAnswers = [](int) { return Attempt::Failed; };
    fat.replaceAnswers = alwaysRefused;
    CHECK_FALSE(replaceTemporary(fat, true));
    CHECK(fat.replaceTries > 900);
}

// The old licence file in delete-pending (or held by a scanner) reads as neither there nor gone:
// the temporary file may be the only copy, so it is kept and moved in once the place clears.
TEST_CASE("replace: a licence file being deleted keeps the temporary file and gets it",
          "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = alwaysRefused;
    folder.takesLicenceAway = true;
    folder.heldFor = 50;
    REQUIRE(replaceTemporary(folder, true));
    CHECK(folder.newLicence);
    CHECK(folder.deletes == 0);
    CHECK(folder.moves == 51);
}

// The first POSIX rename takes longer than its whole share (a stalled disk, a scanner): the
// fallback still has its floor, not what is left of the write's second.
TEST_CASE("replace: a slow first rename still leaves the fallback its floor", "[replace]") {
    FakeFolder folder;
    folder.firstRenameTakes = std::chrono::milliseconds(900);
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = [](int n) { return n < 200 ? Attempt::Refused : Attempt::Done; };
    REQUIRE(replaceTemporary(folder, true));
    CHECK(folder.renameOverTries == 1);
    CHECK(folder.replaceTries == 201);
}

// Something that is not a licence file (a folder) in the place is never replaced, and the
// licence is not gone: it was unreadable before the write and stays so. Keeping the new
// licence would only leave a file behind for every failed write; it is deleted.
TEST_CASE("replace: a folder in the place is never replaced, so nothing is kept", "[replace]") {
    FakeFolder folder;
    folder.licence = false;
    folder.folderInPlace = true;
    folder.renameOverAnswers = alwaysFailed;
    folder.replaceAnswers = alwaysFailed;
    CHECK_FALSE(replaceTemporary(folder, true));
    CHECK_FALSE(folder.kept);
    CHECK_FALSE(folder.temporary);
    CHECK(folder.deletes == 1);
}

// Only an empty place, or one whose state is unknown, means the licence may be gone. One that
// a folder takes during the recovery is occupied for good, as above.
TEST_CASE("replace: a place a folder takes during the recovery keeps nothing", "[replace]") {
    FakeFolder folder;
    folder.renameOverAnswers = alwaysRefused;
    folder.replaceAnswers = alwaysRefused;
    folder.takesLicenceAway = true;
    folder.heldFor = 3; // the old file is being deleted: moves refused, the place unknown
    folder.folderAfterMoves = 3;
    CHECK_FALSE(replaceTemporary(folder, true));
    CHECK_FALSE(folder.kept);
    CHECK(folder.deletes == 1);
}
