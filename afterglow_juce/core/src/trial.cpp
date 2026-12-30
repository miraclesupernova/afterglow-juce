/// @file trial.cpp
#include "afterglow/trial.hpp"

#include "licensing_events.hpp"

#include <algorithm>

namespace afterglow {

std::int64_t heldTrialEnd(std::string_view denial, std::string_view trialToken,
                          const std::vector<PublicKey>& keys, std::int64_t nowUnixSeconds,
                          const Expect& want) noexcept {
    const auto denied = verifySigned(denial, keys, want);
    if (!denied || !detail::leavesTrial(*denied)) {
        return 0;
    }
    const auto trial = verifySigned(trialToken, keys, want);
    if (!trial || !detail::isValid(*trial) || !trial->trial) {
        return 0;
    }
    std::int64_t end = trial->trialUntil != 0 ? trial->trialUntil : trial->exp;
    if (denied->trialUntil != 0) {
        end = std::min(end, denied->trialUntil);
    }
    return nowUnixSeconds < end ? end : 0;
}

} // namespace afterglow
