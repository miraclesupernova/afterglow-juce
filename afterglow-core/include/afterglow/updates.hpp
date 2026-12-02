/// @file updates.hpp
/// The update check: whether a newer release of the product is offered to this
/// plugin, and whether its licence covers it. Informational: it changes no licence state,
/// and the plugin never downloads an installer itself; it opens the portal page, where the
/// customer signs in and downloads.
#pragma once

#include <optional>
#include <string>

namespace afterglow {

/// A release offered to the plugin.
struct UpdateOffer {
    std::string version; ///< "1.4.0".
    std::string notes;   ///< Plain text, as the merchant wrote it.
};

/// The server's answer to the update check.
struct UpdateCheck {
    enum class Kind {
        UpToDate,    ///< Nothing newer for this plugin.
        Available,   ///< update is newer, and the licence covers it.
        NotCovered,  ///< newest is newer, but the licence's updates ended before it.
        Refused,     ///< The licence is not usable here (code says why: NOT_ACTIVATED...).
        Unreachable, ///< No answer, or not one the plugin can read.
    };
    Kind kind = Kind::Unreachable;
    std::string code;                  ///< The server's code, e.g. "UPDATE_AVAILABLE".
    std::optional<UpdateOffer> update; ///< Available: the release to update to.
    std::optional<UpdateOffer> newest; ///< NotCovered (or with Available): an upgrade to offer.
    std::string downloadUrl;           ///< The portal page to open, when there is an offer.
};

} // namespace afterglow
