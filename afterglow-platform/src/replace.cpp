/// @file replace.cpp
/// The order of a Windows licence write's renames, and its recovery when they fail. Portable:
/// it only calls ReplaceSteps and StrandedSteps.
#include "replace.hpp"

#include "afterglow/license_cache.hpp"

#include <algorithm>

namespace afterglow::platform::detail {
namespace {

using Deadline = std::chrono::steady_clock::time_point;

/// Repeats attempt while it is refused, until deadline.
template <typename Step> bool retried(ReplaceSteps& steps, Step attempt, Deadline deadline) {
    for (;;) {
        const Attempt a = attempt();
        if (a == Attempt::Done) {
            return true;
        }
        if (a == Attempt::Failed || steps.now() >= deadline) {
            return false;
        }
        steps.pause();
    }
}

} // namespace

bool replaceTemporary(ReplaceSteps& steps, bool written) {
    const Deadline start = steps.now();
    if (written && retried(steps, [&] { return steps.renameOver(); }, start + kRenameBudget)) {
        steps.closeTemporary(); // the licence file's handle now, its bytes already on the disk
        return true;
    }
    const bool closed = steps.closeTemporary();
    if (!written) {
        steps.deleteTemporary();
        return false;
    }
    // The fallback's own budget, and the whole write's remainder where the POSIX rename failed
    // at once (a system or file system without POSIX semantics).
    const Deadline fallback = std::max(start + kWriteBudget, steps.now() + kFallbackBudget);
    if (closed && retried(steps, [&] { return steps.replace(); }, fallback)) {
        return true;
    }
    // A refused rename can take the old licence file away and leave the new one under its
    // temporary name (seen with Defender on): the temporary file is then the only copy, and
    // deleting it would lose the licence, which every format reads as a deactivation. So it is
    // deleted when the place is taken: by the licence file, or by what no rename replaces (a
    // folder), where the licence was never readable and keeping copies would only pile them
    // up. Otherwise (gone, or being deleted, or held) it is moved into the empty place, and
    // kept, for adoptStranded(), if even that fails.
    if (steps.placeTaken()) {
        steps.deleteTemporary();
        return false;
    }
    if (retried(steps, [&] { return steps.moveIntoPlace(); }, steps.now() + kRecoveryBudget)) {
        return true;
    }
    if (steps.placeTaken()) { // taken meanwhile, so the move failed for good
        steps.deleteTemporary();
        return false;
    }
    // Kept under the name adoption reads; if even that rename is refused, the file stays a
    // plain temporary one, which the next write deletes as a crashed write's.
    if (retried(steps, [&] { return steps.keepTemporary(); }, steps.now() + kRecoveryBudget)) {
        steps.discardOlderKept();
    }
    return false;
}

bool adoptStranded(StrandedSteps& steps) {
    const std::size_t n = steps.temporaries();
    if (n == 0) {
        return false;
    }
    bool present = steps.licencePresent();
    bool adopted = false;
    for (std::size_t i = 0; i < n; ++i) {
        if (!present) {
            const auto blob = steps.readTemporary(i);
            if (!blob) {
                return false; // held: nothing older may take the place before it
            }
            if (decodeLicenseCache(*blob)) {
                if (steps.moveIntoPlace(i)) {
                    present = adopted = true;
                }
                continue; // adopted, or kept for the next try
            }
        }
        steps.removeTemporary(i); // torn, or older than the licence in place
    }
    return adopted;
}

bool discardTemporaries(StrandedSteps& steps) {
    const auto deadline = steps.now() + kRecoveryBudget;
    for (;;) {
        const std::size_t n = steps.temporaries();
        for (std::size_t i = 0; i < n; ++i) {
            steps.removeTemporary(i);
        }
        if (steps.temporaries() == 0) {
            return true;
        }
        if (steps.now() >= deadline) {
            return false;
        }
        steps.pause();
    }
}

} // namespace afterglow::platform::detail
