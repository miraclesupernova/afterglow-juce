/// @file trial.hpp
/// The trial that plays on after the server says this device is not activated.
///
/// That answer (the seller removed the computer from the trial, say) leaves a trial in use
/// running to its own end, across launches and offline. The denial is then the token in hand and
/// can't vouch for the trial, and a denial alone proves nothing: the server signs one about any
/// trial for any device that asks. So the last valid token of the trial is kept beside it, here
/// and in the licence file (license_cache.hpp, Trial-Token), and the two are verified together.
#pragma once

#include "afterglow/token.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace afterglow {

/// When the trial ends that denial leaves running at nowUnixSeconds (Unix seconds, server time);
/// 0 when it leaves none. denial must be a signed answer that this device isn't activated (not
/// that the trial expired, was revoked or is unknown), trialToken a valid trial token, both about
/// want: this licence, product, account, mode and device. trialToken's exp doesn't count, only
/// the trial's own end (Claims::trialUntil), the earlier of the two tokens'.
std::int64_t heldTrialEnd(std::string_view denial, std::string_view trialToken,
                          const std::vector<PublicKey>& keys, std::int64_t nowUnixSeconds,
                          const Expect& want) noexcept;

} // namespace afterglow
