/// @file feedback.hpp
/// A message from inside the plugin to its seller, a bug or an idea: what is sent, and what the
/// server's answer means. No licence, device ID or computer name goes with it, so whoever can't
/// activate can write too.
///
/// Every message has an ID it keeps on each try: however often it is sent, the seller gets it
/// once. Other content needs another ID.
///
/// Call sendFeedback() from a background thread: it blocks. Nothing here logs what was typed.
#pragma once

#include "afterglow/api_client.hpp"
#include "afterglow/device_details.hpp"
#include "afterglow/ports.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace afterglow {

/// What the user says they are sending.
enum class FeedbackKind { Bug, Idea };

/// The most characters (code points) the server takes in a message, and in an address (bytes).
constexpr std::size_t kMaxFeedbackMessage = 4000;
constexpr std::size_t kMaxFeedbackEmail = 254;

/// One message, as sendFeedback() takes it.
struct Feedback {
    std::string submissionId; ///< From newSubmissionId().
    FeedbackKind kind = FeedbackKind::Bug;
    std::string message; ///< UTF-8, cleaned (cleanFeedbackText()).
    std::string email;   ///< Where to answer; empty for none.
    /// The plugin's version and format, the host and the OS. Its name is never sent.
    DeviceDetails from;
};

/// How sending one went.
struct FeedbackAnswer {
    enum class Kind {
        Received,    ///< The server has it.
        NoAnswer,    ///< No connection, a server error, or an answer that isn't the API's: retry.
        Limited,     ///< Too many messages from this network, or to this seller, for now.
        Unavailable, ///< The seller takes none, or the request can't work: a retry won't help.
        IdReused,    ///< Other content was sent under this ID: send it under a new one.
        BadEmail,    ///< The server refused the address.
        BadMessage,  ///< The server refused the message.
    };
    Kind kind = Kind::NoAnswer;
    int status = 0;        ///< The HTTP status; 0 when nothing came back.
    std::string errorCode; ///< The API's error code, if it sent one.
};

/// typed as it is sent, which is as the server would store it: line ends as "\n", tabs kept,
/// other control characters and the invisible ones that reorder text removed, no space around
/// it. Emoji and every script stay whole. Bytes that aren't UTF-8 become U+FFFD.
std::string cleanFeedbackText(std::string_view typed);

/// The characters (code points) in UTF-8 text.
std::size_t characterCount(std::string_view utf8) noexcept;

/// Whether text could be an email address. The server decides; this spares a round trip for a
/// typo.
bool looksLikeEmail(std::string_view text) noexcept;

/// A fresh submission ID: a random UUID. Nothing when entropy fails.
std::optional<std::string> newSubmissionId(Entropy& entropy);

/// POST /v1/client/feedback: sends f once with config's product and publishable key. The same f
/// may be sent again after NoAnswer.
FeedbackAnswer sendFeedback(Transport& transport, Entropy& entropy, const ApiConfig& config,
                            const Feedback& f);

} // namespace afterglow
