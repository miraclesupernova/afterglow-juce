/// @file replace.hpp
/// How a Windows licence write puts its temporary file in the licence file's place, written
/// against single attempts of each system call so that its order, its budgets and its
/// recovery are tested on every system (tests/replace_test.cpp). Internal.
#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>

namespace afterglow::platform::detail {

/// One attempt at a rename: done, refused for a moment (a virus scanner or a reader in the
/// way, worth another try), or failed for good.
enum class Attempt { Done, Refused, Failed };

/// The system calls replaceTemporary() makes, one attempt per call. On Windows they are
/// file_storage_windows.cpp's; tests fake them.
class ReplaceSteps {
  public:
    virtual ~ReplaceSteps() = default;
    /// Renames the open temporary file over the licence file, with POSIX semantics.
    virtual Attempt renameOver() = 0;
    /// Closes the temporary file's handle; false if that fails.
    virtual bool closeTemporary() = 0;
    /// Renames the closed temporary file over the licence file by name, replacing it.
    virtual Attempt replace() = 0;
    /// Whether something holds the licence file's place: the licence file, or what a rename
    /// can never replace (a folder). False when it is gone, and also when its state is unknown
    /// (being deleted, held by a scanner): only then may the licence be gone.
    virtual bool placeTaken() = 0;
    /// Renames the closed temporary file to the licence file's name, replacing nothing.
    virtual Attempt moveIntoPlace() = 0;
    /// Renames the closed temporary file to its kept name, the only one adoptStranded() reads:
    /// given after every byte was written and flushed, so a crashed write's file never has it.
    virtual Attempt keepTemporary() = 0;
    /// Deletes the kept files older writes left for this place, now that this one is kept:
    /// adoption takes the newest anyway, so one per place is enough.
    virtual void discardOlderKept() = 0;
    /// Deletes the temporary file.
    virtual void deleteTemporary() = 0;
    /// The time, for the budgets below.
    virtual std::chrono::steady_clock::time_point now() = 0;
    /// Waits a moment before the next attempt.
    virtual void pause() = 0;
};

/// The whole write's budget: a write waited this long before for a reader holding the file.
constexpr std::chrono::milliseconds kWriteBudget{1000};

/// The POSIX rename's share of it: a refusal that outlasts this is not clearing, and the rest is
/// the fallback's.
constexpr std::chrono::milliseconds kRenameBudget{700};

/// The least the fallback gets, however long the POSIX rename took: its refusals last while a
/// reader holds the file, which outlasts a single attempt.
constexpr std::chrono::milliseconds kFallbackBudget{kWriteBudget - kRenameBudget};

/// How long the recovery tries to move the temporary file into an empty place.
constexpr std::chrono::milliseconds kRecoveryBudget{250};

/// Puts the temporary file in the licence file's place and returns whether its bytes are now
/// the licence. written says whether they were all written and flushed; if not, the temporary
/// file is deleted and nothing else is tried.
bool replaceTemporary(ReplaceSteps& steps, bool written);

/// The files a failed write kept beside the licence file (keepTemporary()'s), for
/// adoptStranded() and discardTemporaries(). On Windows they are replace_windows.cpp's; tests
/// fake them.
class StrandedSteps {
  public:
    virtual ~StrandedSteps() = default;
    /// How many kept files sit beside the licence file now, numbered newest first; each call
    /// looks again.
    virtual std::size_t temporaries() = 0;
    /// The i-th's contents, or nothing when it cannot be read now: a writer still has it open
    /// (a write under way), or a scanner holds it.
    virtual std::optional<std::string> readTemporary(std::size_t i) = 0;
    /// Whether the licence file is there: its attributes read, and it is not a folder.
    virtual bool licencePresent() = 0;
    /// Renames the i-th to the licence file's name, replacing nothing.
    virtual bool moveIntoPlace(std::size_t i) = 0;
    /// Deletes the i-th, unless something still has it open.
    virtual void removeTemporary(std::size_t i) = 0;
    /// The time, for discardTemporaries()' budget.
    virtual std::chrono::steady_clock::time_point now() = 0;
    /// Waits a moment before the next attempt.
    virtual void pause() = 0;
};

/// Gives a file that a failed write kept (replaceTemporary()'s recovery) the place it was
/// meant for: when the licence file is not there, the newest kept file is moved into its
/// place, if it decodes. One that does not, or that is older than the licence in place, is
/// deleted. Stops at the newest one it cannot read now, so an older licence never wins over a
/// newer one. Run it under the licence's lock. Returns whether one was adopted.
bool adoptStranded(StrandedSteps& steps);

/// Deletes every kept file, as removing the licence does, retrying one a scanner holds for
/// kRecoveryBudget. Returns false if one is left, which the next read would adopt: the removal
/// has then failed.
bool discardTemporaries(StrandedSteps& steps);

} // namespace afterglow::platform::detail
